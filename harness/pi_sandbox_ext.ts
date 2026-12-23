import { spawn } from "node:child_process";
import crypto from "node:crypto";
import fs from "node:fs";
import path from "node:path";
import type { ExtensionAPI } from "@earendil-works/pi-coding-agent";
import {
	type BashOperations,
	createBashTool,
	createEditTool,
	createReadTool,
	createWriteTool,
	type EditOperations,
	type ReadOperations,
	type WriteOperations,
} from "@earendil-works/pi-coding-agent";
import { Type } from "typebox";

const SECRET_ENV_RE = /(?:_API_KEY|_TOKEN|_SECRET|^API_KEY|^TOKEN|^SECRET)$/i;
const DOCKER_WORKDIR = "/workspace";

function loadConfig() {
	const rawWs = process.env.CONSTEVAL_WORKSPACE?.trim();
	if (!rawWs) {
		throw new Error("CONSTEVAL_WORKSPACE env var is required for pi_sandbox_ext.ts");
	}
	const workspace = fs.realpathSync(path.resolve(rawWs));
	const dockerContainer = process.env.CONSTEVAL_DOCKER_CONTAINER?.trim() || null;
	const macosSandbox = process.env.CONSTEVAL_MACOS_SANDBOX === "1";
	const rawTimeout = Number.parseFloat(process.env.CONSTEVAL_CMD_TIMEOUT ?? "30");
	const cmdTimeout = Number.isFinite(rawTimeout) && rawTimeout > 0 ? rawTimeout : 30;
	const task = process.env.CONSTEVAL_TASK?.trim() || null;
	const runPy = process.env.CONSTEVAL_RUN_PY?.trim() || null;
	const publicLog = process.env.CONSTEVAL_PUBLIC_LOG?.trim() || null;
	const marchNative = process.env.CONSTEVAL_MARCH_NATIVE === "1";
	const rawEvalTo = Number.parseFloat(process.env.CONSTEVAL_EVAL_TIMEOUT ?? "30");
	const evalTimeout = Number.isFinite(rawEvalTo) && rawEvalTo > 0 ? rawEvalTo : 30;
	return { workspace, dockerContainer, macosSandbox, cmdTimeout, task, runPy, publicLog, marchNative, evalTimeout };
}

function isInside(target: string, root: string): boolean {
	return target === root || target.startsWith(root + path.sep);
}

function mapWorkspacePath(inputPath: string, workspace: string): string {
	const normalized = path.posix.normalize(inputPath);
	if (inputPath === DOCKER_WORKDIR || normalized === DOCKER_WORKDIR) {
		return workspace;
	}
	if (inputPath.startsWith(`${DOCKER_WORKDIR}/`)) {
		const rel = inputPath.slice(DOCKER_WORKDIR.length + 1);
		return path.resolve(workspace, rel);
	}
	if (path.isAbsolute(inputPath)) {
		return path.resolve(inputPath);
	}
	return path.resolve(workspace, inputPath);
}

function resolveWithSymlinkGuard(candidate: string, depth = 0): string {
	if (depth > 16) {
		throw new Error(`Too many symlink levels resolving: ${candidate}`);
	}
	const abs = path.resolve(candidate);
	try {
		return fs.realpathSync(abs);
	} catch {
		// Path does not fully exist (or is a dangling symlink). Walk up to detect symlinks.
	}
	const parts: string[] = [];
	let cur = abs;
	while (true) {
		let stat: fs.Stats | null = null;
		try {
			stat = fs.lstatSync(cur);
		} catch {
			stat = null;
		}
		if (stat) {
			if (stat.isSymbolicLink()) {
				const linkTarget = fs.readlinkSync(cur);
				const resolvedTarget = path.resolve(path.dirname(cur), linkTarget);
				const rebuilt = parts.length ? path.join(resolvedTarget, ...parts.reverse()) : resolvedTarget;
				return resolveWithSymlinkGuard(rebuilt, depth + 1);
			}
			const realBase = fs.realpathSync(cur);
			return parts.length ? path.join(realBase, ...parts.reverse()) : realBase;
		}
		const parent = path.dirname(cur);
		if (parent === cur) {
			return abs;
		}
		parts.push(path.basename(cur));
		cur = parent;
	}
}

function assertInWorkspace(inputPath: string, workspace: string): string {
	const mapped = mapWorkspacePath(inputPath, workspace);
	const resolved = resolveWithSymlinkGuard(mapped);
	if (!isInside(resolved, workspace)) {
		throw new Error(`Access outside workspace denied: ${inputPath}`);
	}
	return resolved;
}

function scrubbedEnv(): NodeJS.ProcessEnv {
	const clean: NodeJS.ProcessEnv = {};
	for (const [key, val] of Object.entries(process.env)) {
		if (val === undefined) continue;
		if (SECRET_ENV_RE.test(key)) continue;
		clean[key] = val;
	}
	clean.TMPDIR = "/tmp";
	return clean;
}

function escapeSbpl(p: string): string {
	return p.replace(/\\/g, "\\\\").replace(/"/g, '\\"');
}

function buildMacosSandboxProfile(workspace: string): string {
	const ws = escapeSbpl(workspace);
	return [
		"(version 1)",
		"(allow default)",
		"(deny network*)",
		"(deny file-write*)",
		`(allow file-write* (subpath "${ws}"))`,
		'(allow file-write* (subpath "/tmp"))',
		'(allow file-write* (subpath "/private/tmp"))',
		'(allow file-write* (literal "/dev/null"))',
		'(allow file-write* (literal "/dev/tty"))',
	].join(" ");
}

function killProcessTree(child: ReturnType<typeof spawn>) {
	const pid = child.pid;
	if (pid) {
		try {
			process.kill(-pid, "SIGKILL");
		} catch {
			try {
				child.kill("SIGKILL");
			} catch {
				// Process already exited.
			}
		}
	}
}

function createSandboxedReadOps(workspace: string): ReadOperations {
	return {
		readFile: async (p) => fs.promises.readFile(assertInWorkspace(p, workspace)),
		access: async (p) => fs.promises.access(assertInWorkspace(p, workspace), fs.constants.R_OK),
		detectImageMimeType: async () => null,
	};
}

function createSandboxedWriteOps(workspace: string): WriteOperations {
	return {
		writeFile: async (p, content) => {
			await fs.promises.writeFile(assertInWorkspace(p, workspace), content);
		},
		mkdir: async (dir) => {
			await fs.promises.mkdir(assertInWorkspace(dir, workspace), { recursive: true });
		},
	};
}

function createSandboxedEditOps(workspace: string): EditOperations {
	const r = createSandboxedReadOps(workspace);
	const w = createSandboxedWriteOps(workspace);
	return { readFile: r.readFile, access: r.access, writeFile: w.writeFile };
}

function createSandboxedBashOps(
	cfg: ReturnType<typeof loadConfig>,
): BashOperations {
	const profile = cfg.macosSandbox ? buildMacosSandboxProfile(cfg.workspace) : null;
	return {
		exec: (command, _cwd, { onData, signal, timeout }) =>
			new Promise((resolve, reject) => {
				const requested = typeof timeout === "number" && timeout > 0 ? timeout : cfg.cmdTimeout;
				const effTimeout = Math.min(requested, cfg.cmdTimeout);
				let child: ReturnType<typeof spawn>;

				if (cfg.dockerContainer) {
					const innerTimeout = Math.max(1, Math.ceil(effTimeout));
					child = spawn(
						"docker",
						[
							"exec",
							"-i",
							"-w",
							DOCKER_WORKDIR,
							cfg.dockerContainer,
							"timeout",
							"-k",
							"1",
							`${innerTimeout}s`,
							"bash",
							"-lc",
							command,
						],
						{ stdio: ["ignore", "pipe", "pipe"], detached: true },
					);
				} else if (profile && process.platform === "darwin") {
					child = spawn("/usr/bin/sandbox-exec", ["-p", profile, "bash", "-lc", command], {
						cwd: cfg.workspace,
						env: scrubbedEnv(),
						stdio: ["ignore", "pipe", "pipe"],
						detached: true,
					});
				} else {
					child = spawn("bash", ["-lc", command], {
						cwd: cfg.workspace,
						env: scrubbedEnv(),
						stdio: ["ignore", "pipe", "pipe"],
						detached: true,
					});
				}

				let settled = false;
				let timedOut = false;
				let destroyTimer: ReturnType<typeof setTimeout> | undefined;

				const forceTerminate = () => {
					killProcessTree(child);
					if (!destroyTimer) {
						destroyTimer = setTimeout(() => {
							child.stdout?.destroy();
							child.stderr?.destroy();
						}, 500);
						destroyTimer.unref?.();
					}
				};

				const timer = setTimeout(() => {
					timedOut = true;
					forceTerminate();
				}, effTimeout * 1000);

				const onAbort = () => forceTerminate();
				signal?.addEventListener("abort", onAbort, { once: true });

				const cleanup = () => {
					clearTimeout(timer);
					if (destroyTimer) clearTimeout(destroyTimer);
					signal?.removeEventListener("abort", onAbort);
				};

				child.stdout?.on("data", onData);
				child.stderr?.on("data", onData);

				child.on("error", (err) => {
					if (settled) return;
					settled = true;
					cleanup();
					reject(err);
				});

				child.on("close", (code) => {
					if (settled) return;
					settled = true;
					cleanup();
					if (signal?.aborted) reject(new Error("aborted"));
					else if (timedOut || code === 124) reject(new Error(`timeout:${effTimeout}`));
					else resolve({ exitCode: code });
				});
			}),
	};
}

function runPublicEvalOnHost(
	cfg: ReturnType<typeof loadConfig>,
	candPath: string,
): Promise<{ raw: string; data: Record<string, any> }> {
	return new Promise((resolve, reject) => {
		if (!cfg.task || !cfg.runPy) {
			reject(new Error("submit_eval is not configured (missing CONSTEVAL_TASK or CONSTEVAL_RUN_PY)"));
			return;
		}
		const args = [
			cfg.runPy,
			"--split", "public",
			"--task", cfg.task,
			"--cand", candPath,
			"--timeout", String(cfg.evalTimeout),
		];
		if (cfg.marchNative) args.push("--march-native");
		const child = spawn("python3", args, { stdio: ["ignore", "pipe", "pipe"] });
		const out: Buffer[] = [];
		const err: Buffer[] = [];
		child.stdout?.on("data", (d) => out.push(d));
		child.stderr?.on("data", (d) => err.push(d));
		child.on("error", reject);
		child.on("close", () => {
			const raw = Buffer.concat(out).toString("utf-8").trim();
			try {
				resolve({ raw, data: JSON.parse(raw) });
			} catch {
				const errText = Buffer.concat(err).toString("utf-8").trim().slice(-600);
				reject(new Error(`Public evaluator returned invalid JSON: ${errText || raw.slice(-600)}`));
			}
		});
	});
}

function formatSanitizedVerdict(subId: number, d: Record<string, any>): string {
	const status = String(d.status ?? "ERROR");
	const evalSec = typeof d.eval_wall_sec === "number" ? d.eval_wall_sec.toFixed(2) : "?";
	if (status === "PASS") {
		const sp = typeof d.speedup === "number" ? d.speedup.toFixed(3) : "?";
		const refMs = typeof d.ref_ms === "number" ? d.ref_ms.toFixed(3) : "?";
		const candMs = typeof d.cand_ms === "number" ? d.cand_ms.toFixed(3) : "?";
		return `Public Submission #${subId}: PASS | public_speedup=${sp}x (ref=${refMs}ms, cand=${candMs}ms, eval_time=${evalSec}s)`;
	}
	if (status === "COMPILE_FAIL" || status === "STATIC_FAIL") {
		const msg = String(d.details ?? "").trim().slice(-800);
		return `Public Submission #${subId}: ${status} (eval_time=${evalSec}s)\n${msg}`;
	}
	const summaryMap: Record<string, string> = {
		VERIFY_FAIL: "Wrong answer on public test suite (hidden/private suite runs after completion).",
		SANITIZER_FAIL: "ASan/UBSan sanitizer violation detected on public test suite.",
		BENCH_CHECKSUM_FAIL: "Checksum or validity mismatch on public benchmark.",
		TIMEOUT: "Public verification or benchmark timed out.",
	};
	const msg = summaryMap[status] ?? "Public evaluation failed.";
	return `Public Submission #${subId}: ${status} (eval_time=${evalSec}s)\n${msg}`;
}

export default function (pi: ExtensionAPI) {
	const cfg = loadConfig();
	const localCwd = process.cwd();
	const displayCwd = cfg.dockerContainer ? DOCKER_WORKDIR : cfg.workspace;
	let submissionCount = 0;

	const readTool = createReadTool(cfg.workspace, { operations: createSandboxedReadOps(cfg.workspace) });
	const writeTool = createWriteTool(cfg.workspace, { operations: createSandboxedWriteOps(cfg.workspace) });
	const editTool = createEditTool(cfg.workspace, { operations: createSandboxedEditOps(cfg.workspace) });
	const bashTool = createBashTool(cfg.workspace, { operations: createSandboxedBashOps(cfg) });

	pi.registerTool(readTool);
	pi.registerTool(writeTool);
	pi.registerTool(editTool);
	pi.registerTool(bashTool);

	if (cfg.task && cfg.runPy) {
		pi.registerTool({
			name: "submit_eval",
			label: "submit_eval (public judge)",
			description:
				"Submit current cand.cpp to the external black-box Public evaluator (static check + ASan/UBSan verify + -O3 benchmark). Returns verdict and public speedup only; does not expose tests.",
			parameters: Type.Object({
				note: Type.Optional(Type.String({ description: "Short note describing this optimization attempt" })),
			}),
			async execute(_toolCallId, params) {
				const candPath = path.join(cfg.workspace, "cand.cpp");
				if (!fs.existsSync(candPath)) {
					return {
						content: [{ type: "text", text: "Error: cand.cpp not found in workspace." }],
						details: { error: true },
						isError: true,
					};
				}
				const bytes = await fs.promises.readFile(candPath);
				const sha256 = crypto.createHash("sha256").update(bytes).digest("hex");
				const { data } = await runPublicEvalOnHost(cfg, candPath);
				submissionCount += 1;
				const record = {
					submission_id: submissionCount,
					timestamp: new Date().toISOString(),
					sha256,
					note: params?.note ?? "",
					public_eval: data,
				};
				if (cfg.publicLog) {
					await fs.promises.mkdir(path.dirname(cfg.publicLog), { recursive: true });
					await fs.promises.appendFile(cfg.publicLog, JSON.stringify(record) + "\n", "utf-8");
				}
				const text = formatSanitizedVerdict(submissionCount, data);
				return {
					content: [{ type: "text", text }],
					details: { submission_id: submissionCount, status: data.status, speedup: data.speedup ?? null },
				};
			},
		});
	}

	// Second line of defense: enforce workspace jail on file tools.
	pi.on("tool_call", async (event) => {
		if (event.toolName === "read" || event.toolName === "write" || event.toolName === "edit") {
			const rawPath = (event.input as { path?: unknown })?.path;
			if (typeof rawPath !== "string" || rawPath.length === 0) {
				return { block: true, reason: `Missing path argument for ${event.toolName}` };
			}
			try {
				assertInWorkspace(rawPath, cfg.workspace);
			} catch (err) {
				return { block: true, reason: err instanceof Error ? err.message : String(err) };
			}
		}
		return undefined;
	});

	pi.on("before_agent_start", async (event) => {
		const modified = event.systemPrompt.replace(
			`Current working directory: ${localCwd}`,
			`Current working directory: ${displayCwd}`,
		);
		return { systemPrompt: modified };
	});
}

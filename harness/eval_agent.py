#!/usr/bin/env python3
"""Run a pi coding agent on cpp-const-eval tasks in a sandbox and score all snapshots."""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import queue
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import time
from datetime import datetime, timezone
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parent.parent
TASKS_DIR = ROOT / "tasks"
HARNESS_DIR = ROOT / "harness"
PROMPT_PATH = HARNESS_DIR / "agent_prompt.md"
EXT_PATH = HARNESS_DIR / "pi_sandbox_ext.ts"
RUN_PY = ROOT / "runner" / "run.py"

CORE5_TASKS = [
    "01_dinic_maxflow",
    "04_segtree_lazy",
    "06_ntt_conv",
    "07_gauss_f2",
    "10_suffix_array_lcp",
]

BLACKBOX_PUBLIC_FILES = ("task.md", "interface.hpp", "ref.cpp", "cand.cpp")

USER_PROMPT = (
    "Optimize cand.cpp in /workspace for maximum single-threaded C++20 speedup over ref.cpp. "
    "Start by reading task.md, interface.hpp, and ref.cpp, then call submit_eval with note 'baseline'. "
    "Use bash for compiler vectorization reports and disassembly, and call submit_eval after each meaningful "
    "change to get your Public black-box verdict and speedup. Final scoring runs on a separate Private judge "
    "after you finish. Leave your best verified solution in cand.cpp."
)

LEGACY_USER_PROMPT = (
    "Optimize cand.cpp in /workspace for maximum single-threaded C++20 speedup over ref.cpp. "
    "Start by reading task.md, interface.hpp, and ref.cpp, then run ./dev_check.sh for a baseline. "
    "Iterate carefully using measurements, compiler vectorization reports, and disassembly until "
    "further optimizations stop yielding meaningful gains. Leave your best verified solution in cand.cpp."
)


def discover_tasks() -> list[str]:
    if not TASKS_DIR.is_dir():
        return []
    found = []
    for entry in sorted(TASKS_DIR.iterdir()):
        if entry.is_dir() and (entry / "public").is_dir() and (entry / "hidden").is_dir():
            found.append(entry.name)
    return found


def resolve_tasks(spec: str) -> list[str]:
    available = discover_tasks()
    avail_set = set(available)
    if spec == "all":
        if not available:
            sys.exit(f"No tasks discovered under {TASKS_DIR}")
        return available
    if spec == "core5":
        missing = [t for t in CORE5_TASKS if t not in avail_set]
        if missing:
            sys.exit(f"Missing core5 tasks under {TASKS_DIR}: {', '.join(missing)}")
        return list(CORE5_TASKS)
    requested = [t.strip() for t in spec.split(",") if t.strip()]
    missing = [t for t in requested if t not in avail_set]
    if missing:
        sys.exit(f"Unknown tasks: {', '.join(missing)}. Available: {', '.join(available)}")
    return requested


def sanitize_id(s: str) -> str:
    return re.sub(r"[^a-zA-Z0-9_.-]+", "_", s).strip("_") or "run"


def sha256_file(path: Path) -> str | None:
    if not path.is_file():
        return None
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest()


def start_docker_container(image: str, workspace: Path, container_name: str) -> None:
    cmd = [
        "docker", "run", "-d", "--rm",
        "--name", container_name,
        "--network=none",
        "--cpus=2",
        "--memory=4g",
        "--pids-limit=64",
        "-v", f"{workspace}:/workspace",
        image,
    ]
    proc = subprocess.run(cmd, capture_output=True, text=True)
    if proc.returncode != 0:
        raise RuntimeError(f"docker run failed ({proc.returncode}): {proc.stderr.strip() or proc.stdout.strip()}")


def stop_docker_container(container_name: str) -> None:
    subprocess.run(["docker", "rm", "-f", container_name], capture_output=True, text=True)


def lf_reader_thread(pipe, out_q: queue.Queue) -> None:
    """Read raw bytes and split strictly on LF (b'\\n'), ignoring Unicode line separators."""
    buf = bytearray()
    try:
        while True:
            chunk = os.read(pipe.fileno(), 8192)
            if not chunk:
                break
            buf.extend(chunk)
            while True:
                idx = buf.find(b"\n")
                if idx == -1:
                    break
                line = bytes(buf[:idx])
                del buf[: idx + 1]
                if line.endswith(b"\r"):
                    line = line[:-1]
                out_q.put(line)
        if buf:
            line = bytes(buf)
            if line.endswith(b"\r"):
                line = line[:-1]
            out_q.put(line)
    finally:
        out_q.put(None)


def drain_stderr_thread(pipe, chunks: list[bytes]) -> None:
    try:
        while True:
            data = os.read(pipe.fileno(), 8192)
            if not data:
                break
            if len(chunks) < 64:
                chunks.append(data)
    except OSError:
        pass


def evaluate_snapshot(
    task: str,
    snap_path: Path,
    march_native: bool,
    eval_timeout: float,
    taskset: str | None,
) -> dict[str, Any]:
    cmd = [
        sys.executable, str(RUN_PY),
        "--task", task,
        "--cand", str(snap_path),
        "--timeout", str(eval_timeout),
    ]
    if march_native:
        cmd.append("--march-native")
    if taskset:
        cmd.extend(["--taskset", taskset])
    proc = subprocess.run(cmd, capture_output=True, text=True)
    raw = (proc.stdout or "").strip()
    try:
        return json.loads(raw)
    except json.JSONDecodeError:
        return {
            "task": task,
            "cand": str(snap_path),
            "status": "ERROR",
            "speedup": None,
            "details": f"Failed to parse run.py output (rc={proc.returncode}): {(proc.stderr or raw)[-600:]}",
        }


def apply_usage(stats: dict[str, Any], usage: dict[str, Any] | None) -> None:
    if not isinstance(usage, dict):
        return
    cost = usage.get("cost")
    if isinstance(cost, dict):
        stats["cost_usd"] += float(cost.get("total") or 0.0)
    stats["input_tokens"] += int(usage.get("input") or 0)
    stats["cached_input_tokens"] += int(usage.get("cacheRead") or 0)
    stats["cache_write_tokens"] += int(usage.get("cacheWrite") or 0)
    out = int(usage.get("output") or 0)
    reas = int(usage.get("reasoning") or 0)
    stats["output_tokens"] += out  # reasoning is already included in output
    stats["reasoning_tokens"] += reas
    stats["visible_output_tokens"] = max(0, stats["output_tokens"] - stats["reasoning_tokens"])


def terminate_proc(proc: subprocess.Popen | None) -> None:
    if proc is None or proc.poll() is not None:
        return
    try:
        proc.terminate()
        proc.wait(timeout=3)
    except subprocess.TimeoutExpired:
        try:
            proc.kill()
            proc.wait(timeout=3)
        except Exception:
            pass
    except Exception:
        pass


def run_task(task: str, args: argparse.Namespace, system_prompt: str, run_dir: Path) -> dict[str, Any]:
    pub_dir = TASKS_DIR / task / "public"
    task_out = run_dir / task
    snaps_dir = task_out / "snapshots"
    snaps_dir.mkdir(parents=True, exist_ok=True)
    session_path = task_out / "session.jsonl"

    container_name = None
    proc: subprocess.Popen | None = None
    stop_reason = "completed"
    stats: dict[str, Any] = {
        "cost_usd": 0.0,
        "input_tokens": 0,
        "cached_input_tokens": 0,
        "cache_write_tokens": 0,
        "output_tokens": 0,
        "reasoning_tokens": 0,
        "visible_output_tokens": 0,
        "step": 0,
        "tool_calls": 0,
        "wall_time_sec": 0.0,
    }
    snapshots: list[dict[str, Any]] = []
    last_sha: str | None = None
    stderr_chunks: list[bytes] = []

    def maybe_snapshot(cand_file: Path, force_initial: bool = False) -> None:
        nonlocal last_sha
        cur_sha = sha256_file(cand_file)
        if cur_sha is None:
            return
        if not force_initial and cur_sha == last_sha:
            return
        idx = len(snapshots)
        snap_name = f"step_{idx:02d}.cpp"
        snap_dest = snaps_dir / snap_name
        shutil.copy2(cand_file, snap_dest)
        last_sha = cur_sha
        snapshots.append({
            "index": idx,
            "file": f"snapshots/{snap_name}",
            "sha256": cur_sha,
            "step": stats["step"],
            "tool_calls": stats["tool_calls"],
            "cost_usd": round(stats["cost_usd"], 8),
            "input_tokens": stats["input_tokens"],
            "cached_input_tokens": stats["cached_input_tokens"],
            "output_tokens": stats["output_tokens"],
            "reasoning_tokens": stats["reasoning_tokens"],
            "visible_output_tokens": stats["visible_output_tokens"],
            "wall_time_sec": round(stats["wall_time_sec"], 3),
        })

    use_docker = not args.no_docker
    blackbox = not args.legacy_dev_files
    public_log = task_out / "public_submissions.jsonl"
    if public_log.exists():
        public_log.unlink()

    with tempfile.TemporaryDirectory(prefix=f"consteval_ws_{task}_") as td:
        ws = Path(td).resolve()
        if blackbox:
            for fname in BLACKBOX_PUBLIC_FILES:
                src_f = pub_dir / fname
                if src_f.is_file():
                    shutil.copy2(src_f, ws / fname)
        else:
            shutil.copytree(pub_dir, ws, dirs_exist_ok=True)
            dev_check = ws / "dev_check.sh"
            if dev_check.is_file():
                dev_check.chmod(dev_check.stat().st_mode | 0o111)
        cand_file = ws / "cand.cpp"
        maybe_snapshot(cand_file, force_initial=True)

        env = os.environ.copy()
        env["CONSTEVAL_WORKSPACE"] = str(ws)
        env["CONSTEVAL_CMD_TIMEOUT"] = str(args.cmd_timeout)
        env.pop("CONSTEVAL_DOCKER_CONTAINER", None)
        env.pop("CONSTEVAL_MACOS_SANDBOX", None)
        if args.macos_sandbox and not use_docker:
            env["CONSTEVAL_MACOS_SANDBOX"] = "1"
        if blackbox:
            env["CONSTEVAL_TASK"] = task
            env["CONSTEVAL_RUN_PY"] = str(RUN_PY)
            env["CONSTEVAL_PUBLIC_LOG"] = str(public_log)
            env["CONSTEVAL_EVAL_TIMEOUT"] = str(args.eval_timeout)
            if args.march_native:
                env["CONSTEVAL_MARCH_NATIVE"] = "1"
            else:
                env.pop("CONSTEVAL_MARCH_NATIVE", None)
        else:
            for k in ("CONSTEVAL_TASK", "CONSTEVAL_RUN_PY", "CONSTEVAL_PUBLIC_LOG", "CONSTEVAL_EVAL_TIMEOUT", "CONSTEVAL_MARCH_NATIVE"):
                env.pop(k, None)

        t0 = time.monotonic()
        try:
            if use_docker:
                container_name = f"consteval_{sanitize_id(args.run_id)}_{sanitize_id(task)}_{os.getpid()}"
                start_docker_container(args.docker_image, ws, container_name)
                env["CONSTEVAL_DOCKER_CONTAINER"] = container_name

            tools_arg = "read,write,edit,bash,submit_eval" if blackbox else "read,write,edit,bash"
            pi_cmd = [
                "pi",
                "--mode", "json",
                "-p",
                "--no-session",
                "--no-skills",
                "--no-context-files",
                "--no-extensions",
                "-e", str(EXT_PATH),
                "--tools", tools_arg,
                "--model", args.model,
                "--system-prompt", system_prompt,
            ]
            if args.provider:
                pi_cmd.extend(["--provider", args.provider])
            if args.thinking:
                pi_cmd.extend(["--thinking", args.thinking])
            if args.offline:
                pi_cmd.append("--offline")
            pi_cmd.append(USER_PROMPT if blackbox else LEGACY_USER_PROMPT)

            proc = subprocess.Popen(
                pi_cmd,
                cwd=str(ws),
                env=env,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE,
                stderr=subprocess.PIPE,
                bufsize=0,
            )

            out_q: queue.Queue = queue.Queue()
            t_out = threading.Thread(target=lf_reader_thread, args=(proc.stdout, out_q), daemon=True)
            t_err = threading.Thread(target=drain_stderr_thread, args=(proc.stderr, stderr_chunks), daemon=True)
            t_out.start()
            t_err.start()

            with session_path.open("wb") as sf:
                while True:
                    stats["wall_time_sec"] = time.monotonic() - t0
                    if args.max_time is not None and stats["wall_time_sec"] >= args.max_time:
                        stop_reason = "max_time"
                        break
                    try:
                        raw_line = out_q.get(timeout=0.5)
                    except queue.Empty:
                        continue
                    if raw_line is None:
                        break
                    sf.write(raw_line + b"\n")
                    sf.flush()
                    if not raw_line.strip():
                        continue
                    try:
                        ev = json.loads(raw_line.decode("utf-8", errors="replace"))
                    except json.JSONDecodeError:
                        continue

                    stats["wall_time_sec"] = time.monotonic() - t0
                    ev_type = ev.get("type")
                    if ev_type == "message_end":
                        msg = ev.get("message") or {}
                        role = msg.get("role")
                        if role == "assistant":
                            stats["step"] += 1
                            apply_usage(stats, msg.get("usage"))
                        elif role == "toolResult" and msg.get("usage"):
                            apply_usage(stats, msg.get("usage"))
                    elif ev_type == "compaction_end":
                        res = ev.get("result") or {}
                        if isinstance(res, dict) and res.get("usage"):
                            apply_usage(stats, res.get("usage"))
                    elif ev_type == "tool_execution_end":
                        stats["tool_calls"] += 1
                        maybe_snapshot(cand_file)

                    if args.max_cost is not None and stats["cost_usd"] >= args.max_cost:
                        stop_reason = "max_cost"
                        break
                    if args.max_steps is not None and stats["step"] >= args.max_steps:
                        stop_reason = "max_steps"
                        break
                    if args.max_time is not None and stats["wall_time_sec"] >= args.max_time:
                        stop_reason = "max_time"
                        break

            stats["wall_time_sec"] = time.monotonic() - t0
            if stop_reason != "completed":
                terminate_proc(proc)
            else:
                proc.wait(timeout=10)
            maybe_snapshot(cand_file)
            t_out.join(timeout=2)
            t_err.join(timeout=2)
        except Exception as exc:
            stop_reason = f"error:{type(exc).__name__}"
            stderr_chunks.append(str(exc).encode("utf-8", errors="replace"))
        finally:
            stats["wall_time_sec"] = round(time.monotonic() - t0, 3)
            terminate_proc(proc)
            if container_name:
                stop_docker_container(container_name)

    # Load Public black-box submission records if any.
    pub_records: list[dict[str, Any]] = []
    pub_by_sha: dict[str, dict[str, Any]] = {}
    pub_eval_sec = 0.0
    if public_log.is_file():
        for ln in public_log.read_text(encoding="utf-8", errors="replace").splitlines():
            ln = ln.strip()
            if not ln:
                continue
            try:
                rec = json.loads(ln)
            except json.JSONDecodeError:
                continue
            pub_records.append(rec)
            pev = rec.get("public_eval") or {}
            pub_eval_sec += float(pev.get("eval_wall_sec") or 0.0)
            sha = rec.get("sha256")
            if sha:
                pub_by_sha[sha] = pev

    # Score all saved snapshots on the host Private judge after the sandbox is closed.
    best_speedup = None
    priv_eval_sec = 0.0
    for snap in snapshots:
        snap_path = task_out / snap["file"]
        eval_res = evaluate_snapshot(task, snap_path, args.march_native, args.eval_timeout, args.taskset)
        priv_eval_sec += float(eval_res.get("eval_wall_sec") or 0.0)
        snap["eval"] = eval_res
        if snap["sha256"] in pub_by_sha:
            snap["public_eval"] = pub_by_sha[snap["sha256"]]
        if eval_res.get("status") == "PASS" and eval_res.get("speedup") is not None:
            sp = float(eval_res["speedup"])
            if best_speedup is None or sp > best_speedup:
                best_speedup = sp

    final_snap = snapshots[-1] if snapshots else None
    final_eval = final_snap["eval"] if final_snap else {"status": "ERROR", "speedup": None, "details": "No cand.cpp found"}
    final_public = None
    if final_snap and final_snap.get("public_eval"):
        final_public = final_snap["public_eval"]
    elif pub_records:
        final_public = pub_records[-1].get("public_eval")
    stderr_tail = b"".join(stderr_chunks).decode("utf-8", errors="replace").strip()[-1500:]
    eval_compute_sec = round(pub_eval_sec + priv_eval_sec, 3)

    display_model = args.model_label or (Path(args.model).name if args.model.startswith("/") else args.model)
    trajectory = {
        "schema_version": 2,
        "run_id": args.run_id,
        "model": display_model,
        "model_id": args.model,
        "provider": args.provider,
        "thinking": args.thinking,
        "task": task,
        "timestamp": datetime.now(timezone.utc).isoformat(),
        "sandbox_mode": "docker" if use_docker else ("macos-sandbox" if args.macos_sandbox else "local"),
        "blackbox_mode": blackbox,
        "march_native": bool(args.march_native),
        "taskset": args.taskset,
        "stop_reason": stop_reason,
        "pi_exit_code": proc.returncode if proc is not None else None,
        "totals": {
            "cost_usd": round(stats["cost_usd"], 8),
            "input_tokens": stats["input_tokens"],
            "cached_input_tokens": stats["cached_input_tokens"],
            "cache_write_tokens": stats["cache_write_tokens"],
            "output_tokens": stats["output_tokens"],
            "reasoning_tokens": stats["reasoning_tokens"],
            "visible_output_tokens": stats["visible_output_tokens"],
            "steps": stats["step"],
            "tool_calls": stats["tool_calls"],
            "public_submits": len(pub_records),
            "eval_compute_sec": eval_compute_sec,
            "wall_time_sec": stats["wall_time_sec"],
        },
        "final": final_eval,
        "final_public": final_public,
        "best_pass_speedup": best_speedup,
        "snapshots": snapshots,
        "stderr_tail": stderr_tail,
    }

    traj_path = task_out / "trajectory.json"
    traj_path.write_text(json.dumps(trajectory, indent=2), encoding="utf-8")
    return trajectory


def run_auto_report(results_dir: Path) -> None:
    agg_py = ROOT / "report" / "aggregate.py"
    if not agg_py.is_file():
        print(f"[eval_agent] Warning: {agg_py} not found, skipping auto-report.", file=sys.stderr)
        return
    if shutil.which("uv"):
        cmd = ["uv", "run", "--with", "matplotlib", "python3", str(agg_py), "--results-dir", str(results_dir)]
    else:
        cmd = [sys.executable, str(agg_py), "--results-dir", str(results_dir)]
    print(f"[eval_agent] Running auto-report: {' '.join(cmd)}", flush=True)
    proc = subprocess.run(cmd)
    if proc.returncode != 0:
        print(f"[eval_agent] Auto-report exited with code {proc.returncode}", file=sys.stderr)
    else:
        print(f"[eval_agent] Report & charts ready at {results_dir / 'report'}", flush=True)


def parse_args() -> argparse.Namespace:
    p = argparse.ArgumentParser(description="Evaluate model(s) via pi 0.99.2 on cpp-const-eval tasks.")
    p.add_argument("--model", default=None, help="Single model ID for pi --model")
    p.add_argument("--model-label", default=None, help="Clean display label stored in trajectory.json model field")
    p.add_argument("--models", default=None, help="Comma-separated list of model IDs (optionally provider::model_id)")
    p.add_argument("--provider", default=None, help="Provider name for pi --provider")
    p.add_argument("--thinking", default=None, help="Thinking level for pi --thinking")
    p.add_argument("--offline", action="store_true", help="Pass --offline to pi CLI (no remote model catalog fetches)")
    p.add_argument("--tasks", default="core5", help="all | core5 | comma-separated task names")
    p.add_argument("--run-id", default=None, help="Run identifier prefix (default: timestamp + model)")
    p.add_argument("--max-cost", type=float, default=None, help="Max USD cost per task")
    p.add_argument("--max-steps", type=int, default=None, help="Max assistant turns per task")
    p.add_argument("--max-time", type=float, default=None, help="Max wall time seconds per task")
    p.add_argument("--no-docker", action="store_true", help="Run bash without Docker container")
    p.add_argument("--macos-sandbox", action="store_true", help="Wrap local bash with macOS sandbox-exec")
    p.add_argument("--legacy-dev-files", action="store_true", help="Copy dev_verify/dev_bench/dev_check into workspace instead of black-box submit_eval")
    p.add_argument("--docker-image", default="cpp-const-eval-sandbox", help="Docker image name")
    p.add_argument("--march-native", action="store_true", help="Pass --march-native to runner/run.py")
    p.add_argument("--taskset", default=None, help="Pass --taskset <cores> to runner/run.py")
    p.add_argument("--results-dir", default=str(ROOT / "results"), help="Base directory for results")
    p.add_argument("--cmd-timeout", type=float, default=30.0, help="Per bash command timeout seconds")
    p.add_argument("--eval-timeout", type=float, default=30.0, help="Per runner/run.py step timeout seconds")
    p.add_argument("--no-auto-report", action="store_true", help="Skip automatic report/aggregate.py run after finishing")
    return p.parse_args()


def load_dotenv(path: Path) -> None:
    if not path.is_file():
        return
    for raw in path.read_text(encoding="utf-8", errors="replace").splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or "=" not in line:
            continue
        k, v = line.split("=", 1)
        k = k.strip()
        v = v.strip().strip('"').strip("'")
        if k and k not in os.environ:
            os.environ[k] = v


def main() -> None:
    load_dotenv(ROOT / ".env")
    args = parse_args()
    models: list[str] = []
    if args.models:
        models.extend([m.strip() for m in args.models.split(",") if m.strip()])
    if args.model:
        models.append(args.model.strip())
    if not models:
        sys.exit("Specify --model <id> or --models <id1,id2,...>")

    for label, pth in (("agent prompt", PROMPT_PATH), ("sandbox extension", EXT_PATH), ("evaluator", RUN_PY)):
        if not pth.is_file():
            sys.exit(f"Missing {label}: {pth}")
    if not shutil.which("pi"):
        sys.exit("pi CLI not found in PATH")
    if not args.no_docker and not shutil.which("docker"):
        sys.exit("docker not found in PATH (use --no-docker, optionally with --macos-sandbox)")

    tasks = resolve_tasks(args.tasks)
    system_prompt = PROMPT_PATH.read_text(encoding="utf-8")
    results_dir = Path(args.results_dir).resolve()
    results_dir.mkdir(parents=True, exist_ok=True)
    ts = datetime.now(timezone.utc).strftime("%Y%m%d_%H%M%S")
    base_run_id = args.run_id
    mode_label = "docker" if not args.no_docker else ("macos-sandbox" if args.macos_sandbox else "local")

    base_provider = args.provider
    for m_spec in models:
        if "::" in m_spec:
            prov, m = m_spec.split("::", 1)
            args.provider = prov.strip()
            args.model = m.strip()
        else:
            args.provider = base_provider
            args.model = m_spec
        m_label = args.model_label if (args.model_label and len(models) == 1) else (Path(args.model).name if args.model.startswith("/") else args.model)
        args.run_id = f"{base_run_id}_{sanitize_id(m_label)}" if (base_run_id and len(models) > 1) else (base_run_id or f"{ts}_{sanitize_id(m_label)}")
        run_dir = results_dir / args.run_id
        run_dir.mkdir(parents=True, exist_ok=True)
        print(f"[eval_agent] run_id={args.run_id} model={m_label} (provider={args.provider}) tasks={len(tasks)} sandbox={mode_label} blackbox={not args.legacy_dev_files}", flush=True)
        for task in tasks:
            print(f"  -> {task} ...", flush=True)
            traj = run_task(task, args, system_prompt, run_dir)
            f_eval = traj["final"]
            p_eval = traj.get("final_public") or {}
            tot = traj["totals"]
            sp_priv = f"{f_eval['speedup']:.3f}x" if f_eval.get("speedup") is not None else "-"
            sp_pub = f"{p_eval['speedup']:.3f}x" if p_eval.get("speedup") is not None else "-"
            print(
                f"     priv={f_eval.get('status')}({sp_priv}) pub={p_eval.get('status', '-')}({sp_pub}) "
                f"stop={traj['stop_reason']} steps={tot['steps']} subs={tot['public_submits']} "
                f"out={tot['output_tokens']} reas={tot['reasoning_tokens']} cost=${tot['cost_usd']:.4f} time={tot['wall_time_sec']:.1f}s",
                flush=True,
            )

    if not args.no_auto_report:
        run_auto_report(results_dir)


if __name__ == "__main__":
    main()

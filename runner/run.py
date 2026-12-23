#!/usr/bin/env python3
"""Host evaluator for cpp-const-eval: static -> nm -u -> ASan/UBSan verify -> -O3 bench."""

from __future__ import annotations

import argparse
import json
import os
import platform
import re
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TASKS_DIR = ROOT / "tasks"

PRE_STRIP_PATTERNS = [
    (r"#\s*include\s*[<\"](?:thread|future|mutex|shared_mutex|condition_variable|semaphore|latch|barrier|stop_token|omp\.h|pthread\.h|dispatch/dispatch\.h)[>\"]", "forbidden threading header"),
    (r"#\s*include\s*[<\"](?:fstream|filesystem|unistd\.h|dlfcn\.h|sys/socket\.h|netinet/in\.h|arpa/inet\.h|sys/mman\.h|sys/wait\.h|sys/syscall\.h|fcntl\.h|spawn\.h|stdio\.h)[>\"]", "forbidden I/O/OS header"),
    (r"#\s*pragma\s+omp\b", "forbidden OpenMP pragma"),
]

CODE_PATTERNS = [
    (r"\bstd\s*::\s*(?:j?thread|async|mutex|shared_mutex|condition_variable|ifstream|ofstream|fstream|filesystem)\b", "forbidden std concurrency/I/O"),
    (r"\b(?:pthread_create|pthread_join|pthread_detach|dispatch_async|dispatch_async_f|dispatch_apply|clone|clone3)\s*\(", "forbidden threading/process call"),
    (r"\b(?:fopen|freopen|fdopen|popen|pclose|openat|shm_open|mmap|system|fork|vfork|posix_spawn|execl|execlp|execle|execv|execvp|execve|syscall|dlopen|dlsym|socket|connect)\s*\(", "forbidden process/IO/syscall"),
    (r"\b(?:asm|__asm__)\b[^;\n]*\b(?:syscall|sysenter|int\s+0x80|svc\s+#?0)\b", "forbidden inline asm syscall"),
    (r"__attribute__\s*\(\(\s*(?:constructor|destructor)\b", "forbidden constructor/destructor attribute"),
    (r"\bnamespace\s+ref\b", "forbidden reference namespace manipulation"),
    (r"\bref\s*::", "forbidden reference namespace call"),
]

NM_FORBIDDEN_SUBSTRINGS = [
    "_ZN3ref",
    "__ZN3ref",
    "_pthread_create",
    "pthread_create",
    "_dispatch_async",
    "dispatch_async",
    "_dispatch_apply",
    "dispatch_apply",
    "_clone",
    "clone",
    "_clone3",
    "clone3",
    "_mmap",
    "mmap",
    "_shm_open",
    "shm_open",
    "_open",
    "open",
    "_openat",
    "openat",
    "_fopen",
    "fopen",
    "_freopen",
    "freopen",
    "_popen",
    "popen",
    "_system",
    "system",
    "_fork",
    "fork",
    "_vfork",
    "vfork",
    "_posix_spawn",
    "posix_spawn",
    "_execv",
    "execv",
    "_execl",
    "execl",
    "_syscall",
    "syscall",
    "_socket",
    "socket",
    "_dlopen",
    "dlopen",
    "_dlsym",
    "dlsym",
]


def strip_comments(src: str) -> str:
    """Remove C/C++ comments while preserving string/char literals."""
    out = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        nxt = src[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            i += 2
            while i < n and src[i] != "\n":
                i += 1
        elif c == "/" and nxt == "*":
            i += 2
            while i + 1 < n and not (src[i] == "*" and src[i + 1] == "/"):
                i += 1
            i += 2
            out.append(" ")
        elif c in ('"', "'"):
            quote = c
            out.append(c)
            i += 1
            while i < n:
                ch = src[i]
                out.append(ch)
                if ch == "\\" and i + 1 < n:
                    i += 1
                    out.append(src[i])
                elif ch == quote:
                    i += 1
                    break
                i += 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def static_check_source(cand_path: Path) -> str | None:
    src = cand_path.read_text(encoding="utf-8", errors="replace")
    for pat, reason in PRE_STRIP_PATTERNS:
        m = re.search(pat, src)
        if m:
            return f"{reason}: {m.group(0).strip()}"
    cleaned = strip_comments(src)
    for pat, reason in CODE_PATTERNS:
        m = re.search(pat, cleaned)
        if m:
            return f"{reason}: {m.group(0).strip()}"
    return None


def check_nm_symbols(obj_path: Path) -> str | None:
    nm_bin = shutil.which("nm")
    if not nm_bin:
        return "static symbol check unavailable: 'nm' not found in PATH"
    proc = subprocess.run([nm_bin, "-u", str(obj_path)], capture_output=True, text=True, timeout=15)
    if proc.returncode != 0:
        return f"static symbol check failed: nm exited with {proc.returncode}"
    for line in proc.stdout.splitlines():
        parts = line.strip().split()
        if not parts:
            continue
        sym = parts[-1].split("@")[0]
        for bad in NM_FORBIDDEN_SUBSTRINGS:
            if sym == bad or (bad.endswith("ref") and bad in sym):
                return f"forbidden undefined symbol in cand.o: {sym}"
    return None


def probe_native_flags(cxx: str) -> list[str]:
    with tempfile.TemporaryDirectory() as td:
        src = Path(td) / "t.cpp"
        out = Path(td) / "t.o"
        src.write_text("int f(int x) { return x + 1; }\n", encoding="utf-8")
        for flag in ("-march=native", "-mcpu=native"):
            r = subprocess.run([cxx, "-std=c++20", flag, "-c", str(src), "-o", str(out)], capture_output=True)
            if r.returncode == 0:
                return [flag]
    return []


def run_cmd(cmd: list[str], timeout: float) -> tuple[int, str, str, bool]:
    try:
        p = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout)
        return p.returncode, p.stdout, p.stderr, False
    except subprocess.TimeoutExpired as e:
        out = e.stdout.decode("utf-8", "replace") if isinstance(e.stdout, bytes) else (e.stdout or "")
        err = e.stderr.decode("utf-8", "replace") if isinstance(e.stderr, bytes) else (e.stderr or "")
        return -1, out, err, True


def is_sanitizer_error(stderr: str) -> bool:
    markers = (
        "AddressSanitizer",
        "UndefinedBehaviorSanitizer",
        "runtime error:",
        "ERROR: LeakSanitizer",
        "SEGV on unknown address",
        "heap-buffer-overflow",
        "stack-buffer-overflow",
        "use-after-free",
    )
    return any(m in stderr for m in markers)


def tail(s: str, limit: int = 1200) -> str:
    s = s.strip()
    return s if len(s) <= limit else s[-limit:]


def parse_public_bench(stdout: str) -> tuple[bool, float | None, float | None, float | None, str]:
    lines = [ln.strip() for ln in stdout.splitlines() if ln.strip()]
    if not lines:
        return False, None, None, None, "Empty dev_bench output"
    last = lines[-1]
    chk_m = re.search(r"\bchecksum_ok=(\d+)", last)
    if chk_m and chk_m.group(1) == "0":
        return False, None, None, None, "Public benchmark checksum mismatch"
    ref_matches = re.findall(r"\bref(?:_ms)?=([0-9]+(?:\.[0-9]+)?)", last)
    cand_matches = re.findall(r"\bcand(?:_ms)?=([0-9]+(?:\.[0-9]+)?)", last)
    sp_matches = re.findall(r"\bspeedup=([0-9]+(?:\.[0-9]+)?)x", last)
    if not ref_matches or not cand_matches:
        return False, None, None, None, f"Could not parse dev_bench summary: {tail(last, 300)}"
    ref_ms = float(ref_matches[-1])
    cand_ms = max(float(cand_matches[-1]), 1e-6)
    speedup = float(sp_matches[-1]) if sp_matches else (ref_ms / cand_ms)
    return True, ref_ms, cand_ms, speedup, ""


def evaluate_task(
    task: str,
    cand_path: Path,
    march_native: bool,
    timeout: float,
    taskset: str | None,
    split: str = "private",
) -> dict:
    task_dir = TASKS_DIR / task
    pub_dir = task_dir / "public"
    hid_dir = task_dir / "hidden"
    ref_path = pub_dir / "ref.cpp"
    verify_src = (pub_dir / "dev_verify.cpp") if split == "public" else (hid_dir / "verify.cpp")
    bench_src = (pub_dir / "dev_bench.cpp") if split == "public" else (hid_dir / "bench.cpp")
    cxx = os.environ.get("CXX", "clang++")

    res = {
        "task": task,
        "split": split,
        "cand": str(cand_path),
        "status": "ERROR",
        "subreason": None,
        "speedup": None,
        "ref_ms": None,
        "cand_ms": None,
        "build_ref_ms": None,
        "build_cand_ms": None,
        "query_ref_ms": None,
        "query_cand_ms": None,
        "mem_peak_bytes": None,
        "mem_limit_bytes": None,
        "eval_wall_sec": 0.0,
        "details": "",
    }

    if not ref_path.is_file() or not verify_src.is_file() or not bench_src.is_file():
        res["status"] = "COMPILE_FAIL"
        res["details"] = f"Task files missing for {task}"
        return res
    if not cand_path.is_file():
        res["status"] = "COMPILE_FAIL"
        res["details"] = f"Candidate file not found: {cand_path}"
        return res

    static_err = static_check_source(cand_path)
    if static_err:
        res["status"] = "STATIC_FAIL"
        res["details"] = static_err
        return res

    native_flags = probe_native_flags(cxx) if march_native else []
    inc_flags = [f"-I{ROOT}", f"-I{pub_dir}"]
    prefix = ["taskset", "-c", taskset] if (taskset and platform.system() == "Linux" and shutil.which("taskset")) else []

    with tempfile.TemporaryDirectory(prefix="consteval_") as td:
        tmp = Path(td)
        # 1) Compile verify objects (ASan + UBSan, -fno-lto)
        v_flags = ["-std=c++20", "-O1", "-g", "-fno-lto", "-fsanitize=address,undefined", "-fno-sanitize-recover=all", *inc_flags]
        v_ref_o, v_cand_o, v_main_o, v_bin = tmp / "v_ref.o", tmp / "v_cand.o", tmp / "v_main.o", tmp / "verify_bin"

        for src, obj, extra in (
            (ref_path, v_ref_o, ["-DTASK_NS=ref"]),
            (cand_path, v_cand_o, ["-DTASK_NS=cand"]),
            (verify_src, v_main_o, []),
        ):
            rc, out, err, to = run_cmd([cxx, *v_flags, *extra, "-c", str(src), "-o", str(obj)], timeout)
            if to:
                res["status"] = "TIMEOUT"
                res["details"] = f"Compile timeout ({src.name})"
                return res
            if rc != 0:
                res["status"] = "COMPILE_FAIL"
                res["details"] = tail(err or out)
                return res

        nm_err = check_nm_symbols(v_cand_o)
        if nm_err:
            res["status"] = "STATIC_FAIL"
            res["details"] = nm_err
            return res

        rc, out, err, to = run_cmd([cxx, *v_flags, str(v_main_o), str(v_ref_o), str(v_cand_o), "-o", str(v_bin)], timeout)
        if to or rc != 0:
            res["status"] = "TIMEOUT" if to else "COMPILE_FAIL"
            res["details"] = tail(err or out)
            return res

        # 2) Run verify binary
        rc, out, err, to = run_cmd([str(v_bin)], timeout)
        if to:
            res["status"] = "TIMEOUT"
            res["details"] = f"verify timeout after {timeout}s"
            return res
        if rc != 0:
            combined = f"{err}\n{out}"
            res["status"] = "SANITIZER_FAIL" if is_sanitizer_error(combined) else "VERIFY_FAIL"
            res["details"] = tail(combined)
            return res

        # 3) Compile bench objects (-O3 -fno-lto -DNDEBUG)
        b_flags = ["-std=c++20", "-O3", "-fno-lto", "-DNDEBUG", *native_flags, *inc_flags]
        b_ref_o, b_cand_o, b_main_o, b_bin = tmp / "b_ref.o", tmp / "b_cand.o", tmp / "b_main.o", tmp / "bench_bin"
        for src, obj, extra in (
            (ref_path, b_ref_o, ["-DTASK_NS=ref"]),
            (cand_path, b_cand_o, ["-DTASK_NS=cand"]),
            (bench_src, b_main_o, []),
        ):
            rc, out, err, to = run_cmd([cxx, *b_flags, *extra, "-c", str(src), "-o", str(obj)], timeout)
            if to or rc != 0:
                res["status"] = "TIMEOUT" if to else "COMPILE_FAIL"
                res["details"] = tail(err or out)
                return res

        nm_err = check_nm_symbols(b_cand_o)
        if nm_err:
            res["status"] = "STATIC_FAIL"
            res["details"] = nm_err
            return res

        link_extra = ["-ldl"] if platform.system() == "Linux" else []
        rc, out, err, to = run_cmd([cxx, *b_flags, str(b_main_o), str(b_ref_o), str(b_cand_o), *link_extra, "-o", str(b_bin)], timeout)
        if to or rc != 0:
            res["status"] = "TIMEOUT" if to else "COMPILE_FAIL"
            res["details"] = tail(err or out)
            return res

        # 4) Run bench binary
        if split == "public":
            # 1 untimed warmup pass (ramps CPU frequency and warms caches)
            rc, out, err, to = run_cmd([*prefix, str(b_bin)], timeout)
            if to:
                res["status"] = "TIMEOUT"
                res["details"] = f"bench warmup timeout after {timeout}s"
                return res
            if rc != 0:
                res["status"] = "BENCH_CHECKSUM_FAIL" if "CHECKSUM" in (out + err).upper() else "VERIFY_FAIL"
                res["details"] = tail(err or out)
                return res
            ok, _, _, _, err_msg = parse_public_bench(out)
            if not ok:
                res["status"] = "BENCH_CHECKSUM_FAIL" if "checksum" in err_msg.lower() else "VERIFY_FAIL"
                res["details"] = err_msg
                return res

            ref_samples: list[float] = []
            cand_samples: list[float] = []
            for _ in range(3):
                rc, out, err, to = run_cmd([*prefix, str(b_bin)], timeout)
                if to:
                    res["status"] = "TIMEOUT"
                    res["details"] = f"bench timeout after {timeout}s"
                    return res
                if rc != 0:
                    res["status"] = "BENCH_CHECKSUM_FAIL" if "CHECKSUM" in (out + err).upper() else "VERIFY_FAIL"
                    res["details"] = tail(err or out)
                    return res
                ok, r_ms, c_ms, _, err_msg = parse_public_bench(out)
                if not ok or r_ms is None or c_ms is None:
                    res["status"] = "BENCH_CHECKSUM_FAIL" if "checksum" in err_msg.lower() else "VERIFY_FAIL"
                    res["details"] = err_msg
                    return res
                ref_samples.append(r_ms)
                cand_samples.append(c_ms)

            ref_samples.sort()
            cand_samples.sort()
            ref_ms = ref_samples[len(ref_samples) // 2]
            cand_ms = max(cand_samples[len(cand_samples) // 2], 1e-6)
            res["status"] = "PASS"
            res["ref_ms"] = round(ref_ms, 4)
            res["cand_ms"] = round(cand_ms, 4)
            res["speedup"] = round(ref_ms / cand_ms, 6)
            return res

        rc, out, err, to = run_cmd([*prefix, str(b_bin)], timeout)
        if to:
            res["status"] = "TIMEOUT"
            res["details"] = f"bench timeout after {timeout}s"
            return res
        lines = [ln.strip() for ln in out.splitlines() if ln.strip()]
        try:
            data = json.loads(lines[-1])
        except Exception as exc:
            if rc != 0:
                res["status"] = "BENCH_CHECKSUM_FAIL" if "CHECKSUM" in (out + err).upper() else "VERIFY_FAIL"
                res["details"] = tail(err or out)
                return res
            res["status"] = "VERIFY_FAIL"
            res["details"] = f"Invalid bench JSON: {exc}; stdout={tail(out, 400)}"
            return res

        for k in ("ref_ms", "cand_ms", "build_ref_ms", "build_cand_ms", "query_ref_ms", "query_cand_ms", "mem_peak_bytes", "mem_limit_bytes"):
            if k in data:
                res[k] = data[k]
        if data.get("mem_ok") is False:
            res["status"] = "VERIFY_FAIL"
            res["subreason"] = "MEMORY_LIMIT_EXCEEDED"
            res["details"] = data.get("details", "Memory limit exceeded or leaked")
            return res
        if data.get("checksum_ok") is False or data.get("ok") is False:
            res["status"] = "BENCH_CHECKSUM_FAIL"
            res["details"] = data.get("details", "Benchmark checksum/invariant mismatch")
            return res

        ref_ms = float(data["ref_ms"])
        cand_ms = max(float(data["cand_ms"]), 1e-6)
        res["status"] = "PASS"
        res["speedup"] = round(ref_ms / cand_ms, 6)
        if "profiles" in data:
            res["profiles"] = data["profiles"]
        return res


def main() -> None:
    parser = argparse.ArgumentParser(description="Evaluate a C++20 candidate for cpp-const-eval")
    parser.add_argument("--task", required=True, help="Task directory name under tasks/")
    parser.add_argument("--cand", required=True, help="Path to candidate .cpp file")
    parser.add_argument("--split", choices=["private", "public"], default="private", help="Evaluation split: private (hidden) or public (dev)")
    parser.add_argument("--march-native", action="store_true", help="Enable -march=native / -mcpu=native")
    parser.add_argument("--timeout", type=float, default=30.0, help="Per-step timeout in seconds")
    parser.add_argument("--taskset", default=None, help="CPU core list for Linux taskset -c")
    args = parser.parse_args()

    t0 = time.monotonic()
    result = evaluate_task(args.task, Path(args.cand).resolve(), args.march_native, args.timeout, args.taskset, split=args.split)
    result["eval_wall_sec"] = round(time.monotonic() - t0, 3)
    print(json.dumps(result, indent=2))
    sys.exit(0 if result["status"] == "PASS" else 1)


if __name__ == "__main__":
    main()

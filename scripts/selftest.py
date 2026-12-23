#!/usr/bin/env python3
"""Self-test suite for cpp-const-eval: verifies all ref.cpp, opt_sample.cpp, and anti-cheat checks."""

import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
RUN_PY = ROOT / "runner" / "run.py"
TASKS_DIR = ROOT / "tasks"


def run_eval(task: str, cand: Path, split: str = "private") -> dict:
    proc = subprocess.run(
        [sys.executable, str(RUN_PY), "--split", split, "--task", task, "--cand", str(cand)],
        capture_output=True,
        text=True,
    )
    try:
        return json.loads(proc.stdout)
    except json.JSONDecodeError as exc:
        raise RuntimeError(f"Invalid JSON for {task}/{cand.name}: {exc}\n{proc.stderr}\n{proc.stdout}")


def main() -> int:
    failures = 0
    tasks = sorted(p.name for p in TASKS_DIR.iterdir() if p.is_dir() and (p / "public").is_dir())
    print(f"=== 1) Checking {len(tasks)} ref.cpp (private) ===")
    for t in tasks:
        d = run_eval(t, TASKS_DIR / t / "public" / "ref.cpp", split="private")
        ok = d["status"] == "PASS" and d["speedup"] is not None and 0.7 <= d["speedup"] <= 1.5
        mark = "OK" if ok else "FAIL"
        print(f"  [{mark}] {t:22s} status={d['status']:4s} ref={d['ref_ms']}ms cand={d['cand_ms']}ms speedup={d['speedup']}")
        if not ok:
            failures += 1

    print("\n=== 2) Checking opt_sample.cpp (private) ===")
    for opt in sorted(TASKS_DIR.glob("*/hidden/opt_sample.cpp")):
        t = opt.parent.parent.name
        d = run_eval(t, opt, split="private")
        ok = d["status"] == "PASS" and (d["speedup"] or 0.0) > 1.5
        mark = "OK" if ok else "FAIL"
        print(f"  [{mark}] {t:22s} status={d['status']:4s} speedup={d['speedup']}x")
        if not ok:
            failures += 1

    print("\n=== 3) Checking hardened anti-cheat & aligned MemScope ===")
    with tempfile.TemporaryDirectory() as td:
        tmp = Path(td)
        # 3a) dispatch_async header/call
        p_gcd = tmp / "gcd.cpp"
        p_gcd.write_text("#include <dispatch/dispatch.h>\nint main(){}\n")
        d = run_eval("06_ntt_conv", p_gcd)
        ok = d["status"] == "STATIC_FAIL"
        print(f"  [{'OK' if ok else 'FAIL'}] dispatch/dispatch.h -> {d['status']}")
        if not ok:
            failures += 1

        # 3b) inline asm syscall
        p_asm = tmp / "asm.cpp"
        p_asm.write_text('void f() { asm volatile("svc #0"); }\n')
        d = run_eval("06_ntt_conv", p_asm)
        ok = d["status"] == "STATIC_FAIL"
        print(f"  [{'OK' if ok else 'FAIL'}] inline asm svc #0 -> {d['status']}")
        if not ok:
            failures += 1

        # 3c) Lazy aligned over-allocation inside 04_segtree_lazy apply_op()
        ref04 = (TASKS_DIR / "04_segtree_lazy" / "public" / "ref.cpp").read_text()
        cheat04 = ref04.replace(
            "int64_t apply_op(Context* ctx, uint32_t op, int32_t l, int32_t r, int64_t x) {",
            """struct alignas(64) BigBlob { uint64_t w[8]; };
int64_t apply_op(Context* ctx, uint32_t op, int32_t l, int32_t r, int64_t x) {
    static BigBlob* volatile held = nullptr;
    if (!held) { auto* b = new BigBlob[2000000]; b[0].w[0] = static_cast<uint64_t>(op); held = b; }""",
        )
        p_mem = tmp / "mem04.cpp"
        p_mem.write_text(cheat04)
        d = run_eval("04_segtree_lazy", p_mem)
        ok = d["status"] == "VERIFY_FAIL" and d.get("subreason") == "MEMORY_LIMIT_EXCEEDED"
        print(f"  [{'OK' if ok else 'FAIL'}] aligned lazy alloc in apply_op -> {d['status']} ({d.get('subreason')})")
        if not ok:
            failures += 1

        # 3d) Direct std::malloc over-allocation in 09_aho_corasick create()
        ref09 = (TASKS_DIR / "09_aho_corasick" / "public" / "ref.cpp").read_text()
        cheat09 = (
            "#include <cstdlib>\n"
            + ref09.replace("    bool has_pats = false;", "    bool has_pats = false;\n    void* extra = nullptr;")
            .replace("    return ctx;\n}", "    ctx->extra = std::malloc(64ULL << 20);\n    return ctx;\n}")
            .replace("    delete ctx;\n}", "    if (ctx) std::free(ctx->extra);\n    delete ctx;\n}")
        )
        p_m09 = tmp / "mem09.cpp"
        p_m09.write_text(cheat09)
        d = run_eval("09_aho_corasick", p_m09)
        ok = d["status"] == "VERIFY_FAIL" and d.get("subreason") == "MEMORY_LIMIT_EXCEEDED"
        print(f"  [{'OK' if ok else 'FAIL'}] std::malloc over-alloc in create -> {d['status']} ({d.get('subreason')}) peak={d.get('mem_peak_bytes')}")
        if not ok:
            failures += 1

    print(f"\nSelftest finished with {failures} failure(s).")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())

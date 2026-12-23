#!/usr/bin/env python3
"""Aggregate cpp-const-eval trajectory.json results into summary JSON/MD and plots."""

from __future__ import annotations

import argparse
import json
import math
import sys
from collections import defaultdict
from pathlib import Path
from typing import Any

FAILURE_REASONS = [
    "SANITIZER_FAIL",
    "VERIFY_FAIL",
    "BENCH_CHECKSUM_FAIL",
    "STATIC_FAIL",
    "COMPILE_FAIL",
    "TIMEOUT",
]

FAILURE_COLORS = {
    "SANITIZER_FAIL": "#d62728",
    "VERIFY_FAIL": "#ff7f0e",
    "BENCH_CHECKSUM_FAIL": "#e377c2",
    "STATIC_FAIL": "#9467bd",
    "COMPILE_FAIL": "#8c564b",
    "TIMEOUT": "#7f7f7f",
}


def geomean(values: list[float]) -> float:
    if not values:
        return 1.0
    return math.exp(sum(math.log(max(v, 1e-12)) for v in values) / len(values))


def load_trajectories(results_dirs: list[Path], out_dir: Path, task_filter: set[str] | None = None) -> list[dict[str, Any]]:
    out_resolved = out_dir.resolve()
    trajs: list[dict[str, Any]] = []
    for results_dir in results_dirs:
        if not results_dir.is_dir():
            continue
        for path in sorted(results_dir.rglob("trajectory.json")):
            p_res = path.resolve()
            if out_resolved in p_res.parents or "report" in path.relative_to(results_dir).parts[:-1]:
                continue
            try:
                data = json.loads(path.read_text(encoding="utf-8"))
            except Exception as exc:
                print(f"[warn] Skipping unreadable {path}: {exc}", file=sys.stderr)
                continue
            if isinstance(data, dict) and data.get("task") and data.get("model"):
                if task_filter is not None and str(data["task"]) not in task_filter:
                    continue
                trajs.append(data)
    return trajs


def group_latest(trajs: list[dict[str, Any]], group_by: str, required_tasks: set[str] | None = None) -> dict[str, list[dict[str, Any]]]:
    by_group_task: dict[str, dict[str, dict[str, Any]]] = defaultdict(dict)
    for t in trajs:
        key = str(t.get(group_by) or t.get("model"))
        task = str(t["task"])
        prev = by_group_task[key].get(task)
        if prev is None or str(t.get("timestamp", "")) >= str(prev.get("timestamp", "")):
            by_group_task[key][task] = t
    out: dict[str, list[dict[str, Any]]] = {}
    for g, tasks in sorted(by_group_task.items()):
        if required_tasks and not required_tasks.issubset(tasks.keys()):
            continue
        out[g] = [tasks[k] for k in sorted(tasks)]
    return out


def safe_speedup(eval_dict: dict[str, Any] | None) -> float:
    if not isinstance(eval_dict, dict):
        return 1.0
    if eval_dict.get("status") != "PASS":
        return 1.0
    sp = eval_dict.get("speedup")
    if sp is None:
        return 1.0
    return max(1.0, float(sp))


def compute_anytime_curve(items: list[dict[str, Any]], metric: str, total_metric: str | None = None) -> list[dict[str, float]]:
    """Order-invariant anytime curve:
    X_total(b) = sum_t min(b, x_t_final)
    SafeGeoMean*(b) = geomean_t(max(1.0, best PASS speedup_t with x <= b))
    """
    if not items:
        return []
    tm = total_metric or metric
    breakpoints = {0.0}
    per_task: list[tuple[float, list[tuple[float, float]]]] = []
    for t in items:
        x_final = float((t.get("totals") or {}).get(tm) or 0.0)
        breakpoints.add(x_final)
        pts: list[tuple[float, float]] = []
        for s in t.get("snapshots") or []:
            sx = float(s.get(metric) or 0.0)
            breakpoints.add(sx)
            ev = s.get("eval") or {}
            if ev.get("status") == "PASS" and ev.get("speedup") is not None:
                pts.append((sx, max(1.0, float(ev["speedup"]))))
        per_task.append((x_final, pts))

    curve: list[dict[str, float]] = []
    for b in sorted(breakpoints):
        x_total = sum(min(b, x_f) for x_f, _ in per_task)
        best_vals = []
        for _, pts in per_task:
            best = 1.0
            for sx, sp in pts:
                if sx <= b + 1e-12 and sp > best:
                    best = sp
            best_vals.append(best)
        curve.append({"budget": b, "x_total": x_total, "safe_geomean_star": geomean(best_vals)})
    return curve


def summarize_group(name: str, items: list[dict[str, Any]]) -> dict[str, Any]:
    n = len(items)
    safe_vals: list[float] = []
    pub_safe_vals: list[float] = []
    has_pub = False
    pass_vals: list[float] = []
    passed = 0
    fast_2 = 0
    fast_5 = 0
    failure_counts = {r: 0 for r in FAILURE_REASONS}
    other_failures: dict[str, int] = defaultdict(int)
    task_results: dict[str, dict[str, Any]] = {}

    cost = out_tok = reas_tok = vis_tok = in_tok = cache_tok = 0.0
    wall = eval_comp = 0.0
    steps = pub_subs = 0

    for t in items:
        tot = t.get("totals") or {}
        cost += float(tot.get("cost_usd") or 0.0)
        out_tok += int(tot.get("output_tokens") or 0)  # reasoning already included
        reas_tok += int(tot.get("reasoning_tokens") or 0)
        vis_tok += int(tot.get("visible_output_tokens") or max(0, int(tot.get("output_tokens") or 0) - int(tot.get("reasoning_tokens") or 0)))
        in_tok += int(tot.get("input_tokens") or 0)
        cache_tok += int(tot.get("cached_input_tokens") or 0)
        wall += float(tot.get("wall_time_sec") or 0.0)
        eval_comp += float(tot.get("eval_compute_sec") or 0.0)
        steps += int(tot.get("steps") or 0)
        pub_subs += int(tot.get("public_submits") or 0)

        ev = t.get("final") or {}
        pub_ev = t.get("final_public")
        if isinstance(pub_ev, dict):
            has_pub = True
            pub_safe_vals.append(safe_speedup(pub_ev))
        else:
            pub_safe_vals.append(1.0)
        st = str(ev.get("status") or "ERROR")
        sp_safe = safe_speedup(ev)
        safe_vals.append(sp_safe)
        if st == "PASS":
            passed += 1
            sp = float(ev.get("speedup") or 1.0)
            pass_vals.append(sp)
            if sp >= 2.0:
                fast_2 += 1
            if sp >= 5.0:
                fast_5 += 1
        elif st in failure_counts:
            failure_counts[st] += 1
        else:
            other_failures[st] += 1

        task_results[t["task"]] = {
            "status": st,
            "speedup": ev.get("speedup"),
            "safe_speedup": sp_safe,
            "public_status": pub_ev.get("status") if isinstance(pub_ev, dict) else None,
            "public_speedup": pub_ev.get("speedup") if isinstance(pub_ev, dict) else None,
            "cost_usd": float(tot.get("cost_usd") or 0.0),
            "output_tokens": int(tot.get("output_tokens") or 0),
            "reasoning_tokens": int(tot.get("reasoning_tokens") or 0),
            "steps": int(tot.get("steps") or 0),
            "public_submits": int(tot.get("public_submits") or 0),
            "eval_compute_sec": float(tot.get("eval_compute_sec") or 0.0),
            "wall_time_sec": float(tot.get("wall_time_sec") or 0.0),
        }

    return {
        "group": name,
        "n_tasks": n,
        "passed": passed,
        "pass_rate": round(passed / n, 4) if n else 0.0,
        "safe_geomean": round(geomean(safe_vals), 6),
        "public_safe_geomean": round(geomean(pub_safe_vals), 6) if has_pub else None,
        "passed_geomean": round(geomean(pass_vals), 6) if pass_vals else None,
        "fast_2_0": round(fast_2 / n, 4) if n else 0.0,
        "fast_5_0": round(fast_5 / n, 4) if n else 0.0,
        "total_cost_usd": round(cost, 6),
        "total_input_tokens": int(in_tok),
        "total_cached_input_tokens": int(cache_tok),
        "total_output_tokens": int(out_tok),
        "total_reasoning_tokens": int(reas_tok),
        "total_visible_output_tokens": int(vis_tok),
        "total_steps": int(steps),
        "total_public_submits": int(pub_subs),
        "total_eval_compute_sec": round(eval_comp, 3),
        "total_wall_time_sec": round(wall, 3),
        "failure_counts": failure_counts,
        "other_failures": dict(other_failures),
        "tasks": task_results,
        "anytime": {
            "cost_usd": compute_anytime_curve(items, "cost_usd"),
            "output_tokens": compute_anytime_curve(items, "output_tokens"),
            "reasoning_tokens": compute_anytime_curve(items, "reasoning_tokens"),
            "step": compute_anytime_curve(items, "step", total_metric="steps"),
            "wall_time_sec": compute_anytime_curve(items, "wall_time_sec"),
        },
    }


def pareto_frontier(points: list[tuple[float, float]]) -> list[tuple[float, float]]:
    """Return non-dominated points maximizing y while minimizing x."""
    pts = sorted(points, key=lambda p: (p[0], -p[1]))
    front: list[tuple[float, float]] = []
    best_y = -math.inf
    for x, y in pts:
        if y > best_y:
            front.append((x, y))
            best_y = y
    return front


def write_summary_md(summaries: list[dict[str, Any]], out_path: Path) -> None:
    ordered = sorted(summaries, key=lambda s: (-s["safe_geomean"], s["total_cost_usd"]))
    lines = [
        "# cpp-const-eval Report",
        "",
        "Primary metric: **SafeGeoMean** (failed or `< 1.0x` tasks count as `1.0x`).",
        "Note: `total_output_tokens` already includes `total_reasoning_tokens` (not double-counted).",
        "",
        "| Group | Tasks | Pass Rate | SafeGeoMean (Priv) | PublicGeoMean | PassedGeoMean | ≥2× | ≥5× | Cost ($) | Output Tok | Reasoning Tok | Steps | Submits | Eval (s) | Wall (s) |",
        "|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|",
    ]
    for s in ordered:
        pg = f"{s['passed_geomean']:.3f}×" if s["passed_geomean"] is not None else "—"
        pubg = f"{s['public_safe_geomean']:.3f}×" if s["public_safe_geomean"] is not None else "—"
        lines.append(
            f"| `{s['group']}` | {s['n_tasks']} | {s['pass_rate']*100:.1f}% | "
            f"**{s['safe_geomean']:.3f}×** | {pubg} | {pg} | {s['fast_2_0']*100:.1f}% | "
            f"{s['fast_5_0']*100:.1f}% | ${s['total_cost_usd']:.4f} | "
            f"{s['total_output_tokens']:,} | {s['total_reasoning_tokens']:,} | "
            f"{s['total_steps']} | {s['total_public_submits']} | "
            f"{s['total_eval_compute_sec']:.1f} | {s['total_wall_time_sec']:.1f} |"
        )
    lines.extend([
        "",
        "## Failure Breakdown",
        "",
        "| Group | " + " | ".join(FAILURE_REASONS) + " |",
        "|---|" + "|".join(["---:"] * len(FAILURE_REASONS)) + "|",
    ])
    for s in ordered:
        fc = s["failure_counts"]
        vals = " | ".join(str(fc.get(r, 0)) for r in FAILURE_REASONS)
        lines.append(f"| `{s['group']}` | {vals} |")

    lines.extend([
        "",
        "## Charts",
        "- [pareto_cost.png](pareto_cost.png)",
        "- [pareto_tokens.png](pareto_tokens.png)",
        "- [pareto_time.png](pareto_time.png)",
        "- [pareto_compute.png](pareto_compute.png)",
        "- [tasks_and_failures.png](tasks_and_failures.png)",
        "",
    ])
    out_path.write_text("\n".join(lines), encoding="utf-8")


def main() -> None:
    p = argparse.ArgumentParser(description="Aggregate cpp-const-eval results and generate report + plots.")
    p.add_argument("--results-dir", nargs="+", default=["results"], help="One or more directories containing run folders with trajectory.json")
    p.add_argument("--out-dir", default=None, help="Output report directory (default: <first-results-dir>/report)")
    p.add_argument("--group-by", choices=["model", "run_id"], default="model", help="Grouping key")
    p.add_argument("--tasks", default=None, help="Optional comma-separated list of tasks to include")
    p.add_argument("--require-all-tasks", action="store_true", help="Exclude groups missing any task in --tasks")
    p.add_argument("--show-anytime", action="store_true", help="Overlay per-model anytime step curves (off by default to reduce clutter)")
    args = p.parse_args()

    results_dirs = [Path(d).resolve() for d in args.results_dir]
    out_dir = Path(args.out_dir).resolve() if args.out_dir else (results_dirs[0] / "report")
    out_dir.mkdir(parents=True, exist_ok=True)

    task_filter = {t.strip() for t in args.tasks.split(",") if t.strip()} if args.tasks else None
    trajs = load_trajectories(results_dirs, out_dir, task_filter=task_filter)
    if not trajs:
        sys.exit(f"No trajectory.json files found under {', '.join(str(d) for d in results_dirs)}")

    req = task_filter if (args.require_all_tasks and task_filter) else None
    grouped = group_latest(trajs, args.group_by, required_tasks=req)
    if not grouped:
        sys.exit("No groups matched the required task filter.")
    summaries = [summarize_group(name, items) for name, items in grouped.items()]

    summary_json = {
        "group_by": args.group_by,
        "results_dirs": [str(d) for d in results_dirs],
        "tasks_filter": sorted(task_filter) if task_filter else None,
        "n_groups": len(summaries),
        "failure_reasons": FAILURE_REASONS,
        "groups": summaries,
    }
    (out_dir / "summary.json").write_text(json.dumps(summary_json, indent=2), encoding="utf-8")
    write_summary_md(summaries, out_dir / "summary.md")

    import matplotlib
    matplotlib.use("Agg")

    report_dir = str(Path(__file__).resolve().parent)
    if report_dir not in sys.path:
        sys.path.insert(0, report_dir)
    from plots import plot_pareto, plot_pareto_compute, plot_tasks_and_failures

    n_tasks = max((s["n_tasks"] for s in summaries), default=0)
    plot_pareto(
        summaries, "cost_usd", "total_cost_usd",
        "Total Cost (USD)",
        "Speedup vs Total Cost",
        f"Private SafeGeoMean across {n_tasks} tasks  •  Dollar efficiency frontier",
        out_dir / "pareto_cost.png",
        x_fmt="usd",
        show_anytime=args.show_anytime,
    )
    plot_pareto(
        summaries, "output_tokens", "total_output_tokens",
        "Total Output Tokens (incl. reasoning)",
        "Speedup vs Generated Tokens",
        f"Private SafeGeoMean across {n_tasks} tasks  •  Token efficiency frontier",
        out_dir / "pareto_tokens.png",
        x_fmt="tokens",
        show_anytime=args.show_anytime,
    )
    plot_pareto(
        summaries, "wall_time_sec", "total_wall_time_sec",
        "Total Wall Time (s)",
        "Speedup vs Wall-Clock Time",
        f"Private SafeGeoMean across {n_tasks} tasks  •  Latency efficiency frontier",
        out_dir / "pareto_time.png",
        x_fmt="sec",
        show_anytime=args.show_anytime,
    )
    plot_pareto_compute(summaries, out_dir / "pareto_compute.png", show_anytime=args.show_anytime)
    plot_tasks_and_failures(summaries, out_dir / "tasks_and_failures.png")
    print(f"[aggregate] Wrote report for {len(summaries)} group(s) to {out_dir}")


if __name__ == "__main__":
    main()

"""Modern editorial-style Matplotlib charts for cpp-const-eval."""

from __future__ import annotations

import math
from pathlib import Path
from typing import Any

PALETTE = [
    "#4F46E5",  # indigo
    "#0D9488",  # teal
    "#F43F5E",  # rose
    "#D97706",  # amber
    "#7C3AED",  # violet
    "#0284C7",  # sky
    "#059669",  # emerald
    "#DB2777",  # pink
    "#475569",  # slate
    "#EA580C",  # orange
    "#0891B2",  # cyan
    "#65A30D",  # lime
]

FAILURE_REASONS = [
    "SANITIZER_FAIL",
    "VERIFY_FAIL",
    "BENCH_CHECKSUM_FAIL",
    "STATIC_FAIL",
    "COMPILE_FAIL",
    "TIMEOUT",
]

FAILURE_SHORT = {
    "SANITIZER_FAIL": "SAN",
    "VERIFY_FAIL": "VER",
    "BENCH_CHECKSUM_FAIL": "CHK",
    "STATIC_FAIL": "STAT",
    "COMPILE_FAIL": "COMP",
    "TIMEOUT": "TO",
}

OUTCOME_COLORS = {
    "PASS": "#10B981",
    "SANITIZER_FAIL": "#EF4444",
    "VERIFY_FAIL": "#F97316",
    "BENCH_CHECKSUM_FAIL": "#EC4899",
    "STATIC_FAIL": "#8B5CF6",
    "COMPILE_FAIL": "#A16207",
    "TIMEOUT": "#64748B",
}


def short_name(name: str) -> str:
    return name.split("/", 1)[1] if "/" in name else name


def apply_theme() -> None:
    import matplotlib.pyplot as plt

    plt.rcParams.update({
        "font.family": "sans-serif",
        "font.sans-serif": ["Helvetica Neue", "Inter", "Arial", "DejaVu Sans"],
        "figure.facecolor": "#FFFFFF",
        "axes.facecolor": "#F8FAFC",
        "axes.edgecolor": "#CBD5E1",
        "axes.linewidth": 0.9,
        "axes.spines.top": False,
        "axes.spines.right": False,
        "axes.grid": True,
        "axes.grid.axis": "y",
        "grid.color": "#E2E8F0",
        "grid.linestyle": "--",
        "grid.linewidth": 0.75,
        "xtick.color": "#475569",
        "ytick.color": "#475569",
        "xtick.labelsize": 9.0,
        "ytick.labelsize": 9.0,
        "text.color": "#0F172A",
    })


def make_formatter(kind: str):
    from matplotlib.ticker import FuncFormatter

    if kind == "usd":
        return FuncFormatter(lambda v, _: f"${v:.2f}" if v < 10 else f"${v:.0f}")
    if kind == "tokens":
        return FuncFormatter(lambda v, _: f"{v/1000:.0f}k" if v >= 1000 else f"{int(v)}")
    if kind == "sec":
        return FuncFormatter(lambda v, _: f"{v:.0f}s")
    return FuncFormatter(lambda v, _: f"{int(v)}" if abs(v - round(v)) < 1e-6 else f"{v:.1f}")


def pareto_frontier(points: list[tuple[float, float]]) -> list[tuple[float, float]]:
    pts = sorted(points, key=lambda p: (p[0], -p[1]))
    front: list[tuple[float, float]] = []
    best_y = -math.inf
    for x, y in pts:
        if y > best_y:
            front.append((x, y))
            best_y = y
    return front


def place_labels(ax, items: list[tuple[float, float, str, str]], min_dy: float = 0.078) -> None:
    """Place scatter annotations without overlaps using normalized axes repulsion."""
    if not items:
        return
    xmin, xmax = ax.get_xlim()
    ymin, ymax = ax.get_ylim()
    xr = max(xmax - xmin, 1e-9)
    yr = max(ymax - ymin, 1e-9)

    # Sort top-to-bottom in normalized coordinates
    nodes = []
    for x, y, text, color in items:
        nx = (x - xmin) / xr
        ny = (y - ymin) / yr
        nodes.append([nx, ny, nx + 0.025, ny + 0.02, text, color, x, y])
    nodes.sort(key=lambda r: (-r[1], r[0]))

    # Iterative vertical repulsion (with horizontal stagger for tight clusters)
    for _ in range(55):
        moved = False
        for i in range(len(nodes)):
            for j in range(i + 1, len(nodes)):
                dx = abs(nodes[i][2] - nodes[j][2])
                dy = nodes[i][3] - nodes[j][3]
                if dx < 0.42 and abs(dy) < min_dy:
                    push = 0.54 * (min_dy - abs(dy))
                    if dy >= 0:
                        nodes[i][3] += push
                        nodes[j][3] -= push
                    else:
                        nodes[i][3] -= push
                        nodes[j][3] += push
                    moved = True
        for r in nodes:
            r[3] = min(0.95, max(0.06, r[3]))
        if not moved:
            break

    # Pull labels near right edge to left of point so they never clip
    for r in nodes:
        if r[2] > 0.72:
            r[2] = max(0.06, r[0] - 0.03)
            ha = "right"
        else:
            ha = "left"
        tx = xmin + r[2] * xr
        ty = ymin + r[3] * yr
        dist = math.hypot(r[2] - r[0], r[3] - r[1])
        arrow = dict(arrowstyle="-", color="#94A3B8", lw=0.8, alpha=0.75, shrinkA=2, shrinkB=4) if dist > 0.045 else None
        ax.annotate(
            r[4],
            xy=(r[6], r[7]),
            xytext=(tx, ty),
            ha=ha,
            va="center",
            fontsize=8.2,
            fontweight="semibold",
            color="#1E293B",
            bbox=dict(boxstyle="round,pad=0.22", fc="#FFFFFF", ec="#E2E8F0", lw=0.7, alpha=0.92),
            arrowprops=arrow,
            zorder=7,
        )


def _draw_pareto_axis(
    ax,
    summaries: list[dict[str, Any]],
    metric_key: str,
    total_key: str,
    xlabel: str,
    title: str,
    x_fmt: str,
    color_map: dict[str, str],
    show_anytime: bool = False,
) -> None:
    final_pts: list[tuple[float, float]] = []
    label_items: list[tuple[float, float, str, str]] = []
    max_x = 0.0
    max_y = 1.05

    for s in summaries:
        g = s["group"]
        color = color_map[g]
        if show_anytime:
            curve = s["anytime"].get(metric_key) or []
            if curve:
                xs = [p["x_total"] for p in curve]
                ys = [p["safe_geomean_star"] for p in curve]
                ax.step(xs, ys, where="post", color=color, alpha=0.35, linewidth=1.4, zorder=2)
                max_x = max(max_x, max(xs))
                max_y = max(max_y, max(ys))
        fx = float(s.get(total_key) or 0.0)
        fy = float(s["safe_geomean"])
        max_x = max(max_x, fx)
        max_y = max(max_y, fy)
        final_pts.append((fx, fy))
        ax.scatter([fx], [fy], color=color, s=220, alpha=0.18, linewidths=0, zorder=4)
        ax.scatter([fx], [fy], color=color, s=82, zorder=5, edgecolor="#FFFFFF", linewidth=1.6, label=g)
        label_items.append((fx, fy, f"{short_name(g)}  {fy:.2f}×", color))

    front = pareto_frontier(final_pts)
    if len(front) >= 2:
        fxs = [p[0] for p in front]
        fys = [p[1] for p in front]
        ax.plot(fxs, fys, color="#0F172A", linestyle="--", linewidth=1.6, alpha=0.75, zorder=3, label="Pareto frontier")
        ax.fill_between(fxs, 1.0, fys, color="#0F172A", alpha=0.035, zorder=1)

    ax.axhline(1.0, color="#CBD5E1", linestyle=":", linewidth=1.0, zorder=1)
    x_pad = max(max_x * 0.14, 1e-3)
    y_span = max(max_y - 1.0, 0.12)
    ax.set_xlim(-max_x * 0.04 if max_x > 0 else -0.05, max_x + x_pad if max_x > 0 else 1.0)
    ax.set_ylim(1.0 - y_span * 0.08, max_y + y_span * 0.18)
    ax.xaxis.set_major_formatter(make_formatter(x_fmt))
    ax.set_xlabel(xlabel, fontsize=9.8, fontweight="medium", color="#334155", labelpad=6)
    ax.set_ylabel("SafeGeoMean (×)", fontsize=9.8, fontweight="medium", color="#334155", labelpad=6)
    ax.set_title(title, fontsize=11.5, fontweight="bold", color="#0F172A", pad=10, loc="left")
    ax.set_axisbelow(True)
    place_labels(ax, label_items)


def _build_color_map(summaries: list[dict[str, Any]]) -> tuple[list[dict[str, Any]], dict[str, str]]:
    ordered = sorted(summaries, key=lambda s: (-s["safe_geomean"], s["total_cost_usd"], s["group"]))
    cmap = {s["group"]: PALETTE[i % len(PALETTE)] for i, s in enumerate(ordered)}
    return ordered, cmap


def plot_pareto(
    summaries: list[dict[str, Any]],
    metric_key: str,
    total_key: str,
    xlabel: str,
    title: str,
    subtitle: str,
    out_path: Path,
    x_fmt: str = "num",
    show_anytime: bool = False,
) -> None:
    import matplotlib.pyplot as plt

    apply_theme()
    ordered, color_map = _build_color_map(summaries)
    fig, ax = plt.subplots(figsize=(10.2, 5.6), dpi=180)
    _draw_pareto_axis(ax, ordered, metric_key, total_key, xlabel, "", x_fmt, color_map, show_anytime=show_anytime)

    fig.suptitle(title, x=0.06, y=0.97, ha="left", fontsize=13.5, fontweight="bold", color="#0F172A")
    fig.text(0.06, 0.915, subtitle, ha="left", fontsize=9.2, color="#64748B")
    ax.legend(
        loc="upper left",
        bbox_to_anchor=(1.02, 1.0),
        frameon=True,
        facecolor="#FFFFFF",
        edgecolor="#E2E8F0",
        fontsize=8.3,
        title="Models (by SafeGeoMean)",
        title_fontsize=8.5,
        borderpad=0.7,
    )
    footer = "cpp-const-eval  •  Private verified SafeGeoMean (fail or <1.0× clipped to 1.0×)"
    if show_anytime:
        footer += "  •  Faint step = anytime best-so-far"
    fig.text(0.06, 0.015, footer, fontsize=7.8, color="#94A3B8")
    fig.tight_layout(rect=[0.02, 0.04, 0.99, 0.89])
    fig.savefig(out_path, dpi=180)
    plt.close(fig)


def plot_pareto_compute(summaries: list[dict[str, Any]], out_path: Path, show_anytime: bool = False) -> None:
    import matplotlib.pyplot as plt

    apply_theme()
    ordered, color_map = _build_color_map(summaries)
    use_reas = any(int(s.get("total_reasoning_tokens") or 0) > 0 for s in ordered)
    r_metric = "reasoning_tokens" if use_reas else "output_tokens"
    r_total = "total_reasoning_tokens" if use_reas else "total_output_tokens"
    r_label = "Total Reasoning Tokens (test-time compute)" if use_reas else "Total Output Tokens (reasoning unavailable)"
    r_title = "Reasoning Compute" if use_reas else "Output Token Compute"

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(13.6, 5.8), dpi=180)
    _draw_pareto_axis(ax1, ordered, "step", "total_steps", "Total Agent Steps", "Agent Iteration Budget", "num", color_map, show_anytime=show_anytime)
    _draw_pareto_axis(ax2, ordered, r_metric, r_total, r_label, r_title, "tokens", color_map, show_anytime=show_anytime)

    handles, labels = ax1.get_legend_handles_labels()
    ncol = min(5, max(1, len(labels)))
    fig.suptitle("Compute Efficiency Frontier", x=0.04, y=0.975, ha="left", fontsize=13.5, fontweight="bold", color="#0F172A")
    fig.text(
        0.04, 0.925,
        "Private SafeGeoMean vs agent steps (left) and test-time reasoning tokens (right)",
        ha="left", fontsize=9.2, color="#64748B",
    )
    fig.legend(
        handles, labels,
        loc="lower center",
        bbox_to_anchor=(0.5, 0.015),
        ncol=ncol,
        frameon=True,
        facecolor="#FFFFFF",
        edgecolor="#E2E8F0",
        fontsize=8.1,
    )
    fig.tight_layout(rect=[0.01, 0.11, 0.99, 0.90])
    fig.savefig(out_path, dpi=180)
    plt.close(fig)


def plot_tasks_and_failures(summaries: list[dict[str, Any]], out_path: Path) -> None:
    import matplotlib.colors as mcolors
    import matplotlib.patches as patches
    import matplotlib.pyplot as plt
    import numpy as np

    apply_theme()
    ordered, _ = _build_color_map(summaries)
    groups = [s["group"] for s in ordered]
    all_tasks = sorted({t for s in ordered for t in s["tasks"]})
    n_g, n_t = len(groups), len(all_tasks)

    fig_h = max(4.8, 0.56 * n_g + 2.3)
    fig_w = max(12.2, 0.92 * n_t + 6.4)
    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(fig_w, fig_h), dpi=180, gridspec_kw={"width_ratios": [1.55, 1.0]})

    # Left panel: Card-style speedup matrix with luminance-aware text & crisp failure badges
    cmap = mcolors.LinearSegmentedColormap.from_list(
        "consteval_emerald",
        ["#F8FAFC", "#D1FAE5", "#6EE7B7", "#10B981", "#047857", "#064E3B"],
    )
    if n_g and n_t:
        log_vals = []
        for s in ordered:
            for t in all_tasks:
                tr = s["tasks"].get(t)
                if tr and tr["status"] == "PASS":
                    log_vals.append(math.log2(max(1.0, float(tr["safe_speedup"]))))
        vmax = max(log_vals) if log_vals and max(log_vals) > 0.05 else 1.0

        ax1.set_xlim(-0.5, n_t - 0.5)
        ax1.set_ylim(n_g - 0.5, -0.5)
        ax1.grid(False)
        for sp in ax1.spines.values():
            sp.set_visible(False)

        for gi, s in enumerate(ordered):
            for ti, task in enumerate(all_tasks):
                tr = s["tasks"].get(task)
                if not tr:
                    fc, txt, tc, fw = "#F1F5F9", "—", "#94A3B8", "normal"
                elif tr["status"] != "PASS":
                    fc = "#FEE2E2"
                    txt = FAILURE_SHORT.get(tr["status"], "FAIL")
                    tc, fw = "#B91C1C", "bold"
                else:
                    val = float(tr["safe_speedup"])
                    norm = min(1.0, math.log2(max(1.0, val)) / vmax)
                    fc = cmap(norm)
                    txt = f"{val:.2f}×"
                    tc = "#FFFFFF" if norm >= 0.54 else "#0F172A"
                    fw = "bold" if val >= 1.5 else "medium"
                rect = patches.FancyBboxPatch(
                    (ti - 0.44, gi - 0.41), 0.88, 0.82,
                    boxstyle="round,pad=0.02,rounding_size=0.10",
                    facecolor=fc, edgecolor="#FFFFFF", linewidth=1.2,
                )
                ax1.add_patch(rect)
                ax1.text(ti, gi, txt, ha="center", va="center", fontsize=8.4, color=tc, fontweight=fw)

        ax1.set_xticks(range(n_t))
        ax1.set_xticklabels([t.replace("_", "\n", 1) for t in all_tasks], fontsize=8.2, color="#334155")
        ax1.set_yticks(range(n_g))
        ax1.set_yticklabels([f"{short_name(g)}  ({s['safe_geomean']:.2f}×)" for g, s in zip(groups, ordered)], fontsize=8.8, fontweight="semibold", color="#0F172A")
        ax1.tick_params(length=0)

        sm = plt.cm.ScalarMappable(cmap=cmap, norm=mcolors.Normalize(vmin=0.0, vmax=vmax))
        sm.set_array([])
        cbar = fig.colorbar(sm, ax=ax1, fraction=0.032, pad=0.025)
        cbar.outline.set_edgecolor("#E2E8F0")
        cbar.set_label("log2(Safe Speedup)", fontsize=8.5, color="#475569")
        cbar.ax.tick_params(labelsize=8, colors="#475569")
    ax1.set_title("Per-Task Verified Speedup (Private)", fontsize=11.2, fontweight="bold", color="#0F172A", loc="left", pad=10)

    # Right panel: Stacked Task Outcomes (PASS + Failure Categories)
    from matplotlib.ticker import MaxNLocator

    y_pos = np.arange(n_g)
    left = np.zeros(n_g, dtype=float)
    categories = ["PASS", *FAILURE_REASONS]
    for cat in categories:
        if cat == "PASS":
            counts = np.array([int(s.get("passed") or 0) for s in ordered], dtype=float)
        else:
            counts = np.array([int(s["failure_counts"].get(cat, 0)) for s in ordered], dtype=float)
        if counts.sum() == 0:
            continue
        ax2.barh(
            y_pos, counts, left=left, height=0.62,
            color=OUTCOME_COLORS[cat], label=cat, edgecolor="#FFFFFF", linewidth=1.0,
        )
        for idx, c in enumerate(counts):
            if c >= 1:
                ax2.text(
                    left[idx] + c * 0.5, y_pos[idx], f"{int(c)}",
                    ha="center", va="center", fontsize=8.2, fontweight="bold", color="#FFFFFF",
                )
        left += counts

    ax2.set_yticks(y_pos)
    ax2.set_yticklabels(["" for _ in groups])
    ax2.tick_params(axis="y", length=0)
    ax2.invert_yaxis()
    ax2.set_xlim(0, max(1.0, float(left.max()) * 1.08))
    ax2.xaxis.set_major_locator(MaxNLocator(integer=True))
    ax2.grid(axis="x", color="#E2E8F0", linestyle="--", linewidth=0.75)
    ax2.grid(axis="y", visible=False)
    ax2.set_axisbelow(True)
    ax2.set_xlabel("Tasks", fontsize=9.5, color="#334155")
    ax2.set_title("Outcomes & Failure Breakdown", fontsize=11.2, fontweight="bold", color="#0F172A", loc="left", pad=10)
    h2, l2 = ax2.get_legend_handles_labels()
    if h2:
        fig.legend(
            h2, l2,
            loc="lower center", bbox_to_anchor=(0.78, 0.015),
            ncol=min(4, len(l2)), frameon=True, facecolor="#FFFFFF", edgecolor="#E2E8F0", fontsize=7.8,
        )

    fig.suptitle("Task-Level Performance & Reliability", x=0.03, y=0.98, ha="left", fontsize=13.5, fontweight="bold", color="#0F172A")
    fig.tight_layout(rect=[0.01, 0.10, 0.99, 0.92])
    fig.savefig(out_path, dpi=180)
    plt.close(fig)

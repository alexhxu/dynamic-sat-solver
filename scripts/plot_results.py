#!/usr/bin/env python3
"""Report figures from the ghc33 sweep and the sharing comparison.

Speedup and idle use a 1-second minimum runtime for the dynamic modes, matching
the activity-versus-flip and sharing runs. The steal figures vary that parameter.
Points are the published median trial. Whiskers, where drawn, are the minimum
and maximum of the three trials. Portfolio timeouts are omitted.
"""

import csv
from pathlib import Path

import matplotlib.pyplot as plt

ROOT = Path(__file__).resolve().parents[1]
SWEEP = ROOT / "results" / "sweep.csv"
MEDIAN = ROOT / "results" / "sweep_median.csv"
LEARN = ROOT / "results" / "learn.tsv"
OUT = ROOT / "docs" / "figures"

UNSAT = ["countbitsrotate016", "schup-l2s-abp4-1-k31"]
SAT = ["q_query_3_L60_coli.sat", "UTI-15-5p1"]
WORKERS = [1, 2, 4, 8]
STEAL_WORKERS = [2, 4, 8]
RUNTIMES = [0.0, 1.0, 5.0]

# Okabe-Ito, distinguishable in print and for the two common color-vision deficiencies.
SERIES = [
    ("static", "na", None, "Static", "#000000", "o"),
    ("dynamic", "activity", 1.0, "Dynamic, activity", "#0072B2", "s"),
    ("dynamic", "flip", 1.0, "Dynamic, flip", "#E69F00", "^"),
    ("portfolio", "na", None, "Portfolio", "#009E73", "D"),
]
HEURISTICS = [
    ("activity", "Activity"),
    ("flip", "Flip count"),
]
WORKER_STYLE = {
    2: ("#0072B2", "o"),
    4: ("#E69F00", "s"),
    8: ("#009E73", "^"),
}


def num(text):
    text = (text or "").strip()
    if text == "" or text == "na":
        return None
    return float(text)


def read_rows(path):
    with path.open(newline="") as handle:
        return list(csv.DictReader(handle, delimiter="\t"))


def trial_key(row):
    runtime = num(row["min_runtime"])
    return (
        row["instance"],
        row["mode"],
        row["heuristic"],
        int(row["workers"]),
        runtime,
    )


def group_trials(rows):
    grouped = {}
    for row in rows:
        if row["result"] == "TIMEOUT":
            wall = None
        else:
            wall = num(row["wall_seconds"])
        grouped.setdefault(trial_key(row), []).append((wall, row))
    return grouped


def median_trial(trials):
    finished = [(wall, row) for wall, row in trials if wall is not None]
    if not finished:
        return None
    finished.sort(key=lambda item: item[0])
    return finished[len(finished) // 2]


def load_medians(path):
    found = {}
    for row in read_rows(path):
        found[trial_key(row)] = row
    return found


def check_medians(trials, published):
    mismatches = []
    for key, group in trials.items():
        chosen = median_trial(group)
        row = published.get(key)
        if row is None:
            mismatches.append(f"missing published median for {key}")
            continue
        if chosen is None:
            if row["result"] != "TIMEOUT":
                mismatches.append(f"{key}: trials timed out but median says {row['result']}")
            continue
        published_wall = num(row["wall_seconds"])
        if published_wall is None or abs(chosen[0] - published_wall) > 1e-4:
            mismatches.append(f"{key}: recomputed {chosen[0]} published {published_wall}")
    if mismatches:
        raise SystemExit("median check failed:\n" + "\n".join(mismatches))


def sequential_wall(published, instance):
    row = published[(instance, "sequential", "na", 1, None)]
    return float(row["wall_seconds"])


def series_value(published, instance, mode, heuristic, workers, runtime, field):
    row = published.get((instance, mode, heuristic, workers, runtime))
    if row is None or row["result"] == "TIMEOUT":
        return None
    return float(row[field])


def trial_values(trials, instance, mode, heuristic, workers, runtime, field):
    group = trials.get((instance, mode, heuristic, workers, runtime), [])
    values = []
    for wall, row in group:
        if wall is None:
            continue
        if field == "wall_seconds":
            values.append(wall)
        else:
            values.append(float(row[field]))
    return values


def style():
    plt.rcParams.update(
        {
            "font.size": 9,
            "axes.labelsize": 9,
            "axes.titlesize": 9,
            "legend.fontsize": 8,
            "xtick.labelsize": 8,
            "ytick.labelsize": 8,
            "axes.linewidth": 0.6,
            "lines.linewidth": 1.4,
            "lines.markersize": 5,
            "pdf.fonttype": 42,
            "ps.fonttype": 42,
            "savefig.bbox": "tight",
        }
    )


def panel_title(instance):
    return instance


def finish(fig, name):
    OUT.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT / f"{name}.pdf")
    fig.savefig(OUT / f"{name}.png", dpi=200)
    plt.close(fig)


def plot_vs_workers(published, trials, instances, name, ylabel, transform, ylim=None, caption=""):
    fig, axes = plt.subplots(1, 2, figsize=(7.2, 3.5), constrained_layout=True)
    for ax, instance in zip(axes, instances):
        baseline = sequential_wall(published, instance)
        for mode, heuristic, runtime, label, color, marker in SERIES:
            xs, ys, ylo, yhi = [], [], [], []
            for workers in WORKERS:
                point = series_value(published, instance, mode, heuristic, workers, runtime, "wall_seconds")
                if point is None:
                    continue
                idle = series_value(published, instance, mode, heuristic, workers, runtime, "idle_seconds")
                value = transform(point, idle, workers, baseline)
                samples = trial_values(trials, instance, mode, heuristic, workers, runtime, "wall_seconds")
                idles = trial_values(trials, instance, mode, heuristic, workers, runtime, "idle_seconds")
                converted = [transform(wall, idle_i, workers, baseline) for wall, idle_i in zip(samples, idles)]
                xs.append(workers)
                ys.append(value)
                ylo.append(value - min(converted))
                yhi.append(max(converted) - value)
            if not xs:
                continue
            ax.errorbar(
                xs,
                ys,
                yerr=[ylo, yhi],
                color=color,
                marker=marker,
                markerfacecolor="white",
                markeredgewidth=1.2,
                capsize=2,
                label=label,
            )
        if ylabel.startswith("Speedup"):
            ax.axhline(1.0, color="#bbbbbb", linewidth=0.8, zorder=0)
        ax.set_title(panel_title(instance))
        ax.set_xlabel("Workers")
        ax.set_xticks(WORKERS)
        ax.set_xlim(0.6, 8.4)
        ax.grid(axis="y", color="#eeeeee", zorder=0)
        if ylim is not None:
            ax.set_ylim(*ylim)
        else:
            ax.set_ylim(bottom=0)
    axes[0].set_ylabel(ylabel)
    handles, labels = axes[0].get_legend_handles_labels()
    if not handles:
        handles, labels = axes[1].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", ncol=4, frameon=False, bbox_to_anchor=(0.5, 1.14))
    if caption:
        fig.text(0.0, -0.08, caption, fontsize=7.5, color="#333333")
    finish(fig, name)


def plot_steals(published, instances, name):
    fig, axes = plt.subplots(2, 2, figsize=(7.2, 5.2), constrained_layout=True)
    for row, instance in enumerate(instances):
        for col, (heuristic, title) in enumerate(HEURISTICS):
            ax = axes[row][col]
            for workers in STEAL_WORKERS:
                color, marker = WORKER_STYLE[workers]
                xs, ys = [], []
                for runtime in RUNTIMES:
                    steals = series_value(
                        published, instance, "dynamic", heuristic, workers, runtime, "steals"
                    )
                    if steals is None:
                        continue
                    xs.append(runtime)
                    ys.append(steals)
                ax.plot(
                    xs,
                    ys,
                    color=color,
                    marker=marker,
                    markerfacecolor="white",
                    markeredgewidth=1.2,
                    label=f"{workers} workers",
                )
            ax.set_title(f"{instance}\n{title}")
            ax.set_xticks(RUNTIMES)
            ax.set_xlim(-0.3, 5.3)
            ax.set_ylim(bottom=0)
            ax.grid(axis="y", color="#eeeeee")
            if row == 1:
                ax.set_xlabel("Minimum runtime (s)")
            if col == 0:
                ax.set_ylabel("Steals")
    handles, labels = axes[0][0].get_legend_handles_labels()
    fig.legend(handles, labels, loc="upper center", ncol=3, frameon=False, bbox_to_anchor=(0.5, 1.08))
    finish(fig, name)


def plot_sharing(path):
    grouped = {}
    for row in read_rows(path):
        key = (row["instance"], row["config"])
        grouped.setdefault(key, []).append(float(row["wall_seconds"]))
    panels = [
        ("countbitsrotate016", "UNSAT"),
        ("schup-l2s-abp4-1-k31", "UNSAT"),
        ("q_query_3_L60_coli.sat", "SAT"),
        ("UTI-15-5p1", "SAT"),
    ]
    configs = [("sequential", "Sequential"), ("share-off", "Sharing off"), ("share-on", "Sharing on")]
    colors = ["#666666", "#0072B2", "#E69F00"]
    fig, axes = plt.subplots(1, 4, figsize=(7.6, 3.3), constrained_layout=True)
    for ax, (instance, kind) in zip(axes, panels):
        centers = []
        heights = []
        yerr = [[], []]
        for index, (config, _label) in enumerate(configs):
            walls = sorted(grouped[(instance, config)])
            median = walls[len(walls) // 2]
            centers.append(index)
            heights.append(median)
            yerr[0].append(median - walls[0])
            yerr[1].append(walls[-1] - median)
        ax.bar(
            centers,
            heights,
            color=colors,
            width=0.72,
            yerr=yerr,
            capsize=2,
            error_kw={"elinewidth": 0.8, "ecolor": "#222222"},
            zorder=2,
        )
        ax.set_xticks(centers)
        ax.set_xticklabels([label for _config, label in configs], rotation=35, ha="right")
        ax.set_title(f"{instance}\n({kind})")
        ax.set_ylim(bottom=0)
        ax.grid(axis="y", color="#eeeeee", zorder=0)
    axes[0].set_ylabel("Median wall time (s)")
    fig.text(
        0.0,
        -0.14,
        "Dynamic mode, 4 workers, activity heuristic, 1 s minimum runtime. "
        "The bar is the median trial. Whiskers are the fastest and slowest of three trials. "
        "ghc33, results/learn.tsv.",
        fontsize=7.5,
        color="#333333",
    )
    finish(fig, "sharing")


def main():
    style()
    trials = group_trials(read_rows(SWEEP))
    published = load_medians(MEDIAN)
    check_medians(trials, published)

    speedup_note = (
        "Dynamic modes use a 1 s minimum runtime. "
        "Speedup is the sequential median divided by that configuration's median wall time. "
        "Whiskers are the fastest and slowest of three trials. ghc33, results/sweep.csv."
    )
    speedup_sat_note = (
        speedup_note
        + " Portfolio at 1 and 2 workers on UTI-15-5p1 hit the 600 s cap and is omitted."
    )
    idle_note = (
        "Idle fraction is the sum of per-worker idle time divided by workers times wall time. "
        "The point is the median-wall trial. Whiskers span the three trials. "
        "Dynamic modes use a 1 s minimum runtime. Portfolio records no idle time. "
        "ghc33, results/sweep.csv."
    )

    def speedup(wall, _idle, _workers, baseline):
        return baseline / wall

    def idle_fraction(_wall, idle, workers, _baseline):
        return idle / (workers * _wall)

    plot_vs_workers(published, trials, UNSAT, "speedup-unsat", "Speedup versus sequential", speedup, caption=speedup_note)
    plot_vs_workers(published, trials, SAT, "speedup-sat", "Speedup versus sequential", speedup, caption=speedup_sat_note)
    plot_vs_workers(
        published, trials, UNSAT, "idle-unsat", "Idle fraction", idle_fraction, ylim=(0, 1), caption=idle_note
    )
    plot_vs_workers(
        published, trials, SAT, "idle-sat", "Idle fraction", idle_fraction, ylim=(0, 1), caption=idle_note
    )
    plot_steals(published, UNSAT, "steals-unsat")
    plot_steals(published, SAT, "steals-sat")
    plot_sharing(LEARN)


if __name__ == "__main__":
    main()

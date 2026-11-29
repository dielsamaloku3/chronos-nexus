"""Plot measured reports; the plotting dependency is matplotlib, not the optimizer."""
import csv
import json
import pathlib
import statistics
import sys

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "docs/experiments")
with (root / "final-runs.csv").open(newline="", encoding="utf-8-sig") as stream:
    records = list(csv.DictReader(stream))
with (root / "final-convergence.csv").open(newline="", encoding="utf-8-sig") as stream:
    traces = list(csv.DictReader(stream))
with (root / "final-environment.json").open(encoding="utf-8-sig") as stream:
    environment = json.load(stream)

sizes = ["small", "medium", "large", "extreme"]
methods = ["greedy", "nearby", "hybrid"]
labels = {"greedy": "All ships", "nearby": "Nearby 8", "hybrid": "Hybrid (12 max.)"}
colors = {"greedy": "#24598a", "nearby": "#c57123", "hybrid": "#387b54"}
fields = ["civilization_quality", "completed", "total_ms", "peak_memory_bytes", "states_explored", "candidates", "total_candidates", "candidate_solutions_evaluated", "candidate_reduction_percent"]


def save(figure, name):
    figure.savefig(root / f"{name}.png", dpi=170)
    figure.savefig(root / f"{name}.svg")
    path = root / f"{name}.svg"
    path.write_text("\n".join(line.rstrip() for line in path.read_text(encoding="utf-8").splitlines()) + "\n", encoding="utf-8")
    plt.close(figure)


def median(rows, field):
    return statistics.median(float(row[field]) for row in rows)


def write_csv(name, rows):
    with (root / name).open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)


scale = []
for size in sizes:
    for method in methods[:2]:
        rows = [r for r in records if r["suite"] == "scale" and r["size"] == size and r["method"] == method]
        if len(rows) != environment["scale_repetitions"]:
            raise ValueError(f"Incomplete scaling group: {size}/{method}")
        scale.append({
            "size": size, "method": method, "runs": len(rows), "missions": int(rows[0]["input_missions"]),
            "completed": median(rows, "completed"), "quality": median(rows, "civilization_quality"),
            "median_ms": median(rows, "total_ms"), "min_ms": min(float(r["total_ms"]) for r in rows),
            "max_ms": max(float(r["total_ms"]) for r in rows), "median_peak_mib": median(rows, "peak_memory_bytes") / 1048576,
            "states_explored": median(rows, "states_explored"), "candidates": median(rows, "candidates"),
            "candidate_reduction_percent": median(rows, "candidate_reduction_percent"),
            "stop_reasons": ";".join(sorted({r["budget_stop"] for r in rows})),
        })
write_csv("final-scale-summary.csv", scale)

fig, axes = plt.subplots(2, 2, figsize=(11, 7), layout="constrained")
for method in methods[:2]:
    rows = [r for r in scale if r["method"] == method]
    values = [
        [100 * r["completed"] / r["missions"] for r in rows],
        [r["quality"] for r in rows],
        [r["median_ms"] for r in rows],
        [r["median_peak_mib"] for r in rows],
    ]
    for ax, points in zip(axes.flat, values):
        ax.plot([s.title() for s in sizes], points, marker="o", color=colors[method], label=labels[method])
titles = ["Completed missions", "Civilization quality", "Compute time", "Peak resident memory"]
ylabels = ["Completed / input missions (%)", "Q (before compute penalties)", "Median milliseconds (log scale)", "Median MiB (log scale)"]
for ax, title, ylabel in zip(axes.flat, titles, ylabels):
    ax.set_title(title)
    ax.set_ylabel(ylabel)
    ax.grid(alpha=0.25)
    ax.legend()
axes[0, 0].set_ylim(0, 100)
axes[1, 0].set_yscale("log")
axes[1, 1].set_yscale("log")
fig.suptitle(f"Equal search limits: 2 million queue pops, 10,000 candidates; {environment['scale_repetitions']} runs; 240 h horizon", fontsize=11)
save(fig, "final-scaling")

families = ["ring", "random", "hub", "disconnected"]
seeds = environment["diversity_seeds"]
summary = []
fig, axes = plt.subplots(1, 4, figsize=(13, 4), layout="constrained", sharey=True)
for ax, family in zip(axes, families):
    for seed in seeds:
        rows = [next(r for r in records if r["suite"] == "diversity" and r["topology"] == family and int(r["dataset_seed"]) == seed and r["method"] == method) for method in methods]
        ax.plot(range(3), [float(r["civilization_quality"]) for r in rows], "o-", label=f"Seed {seed}", alpha=0.85)
    ax.set_title(family.title())
    ax.set_xticks(range(3), ["All", "Nearby", "Hybrid"])
    ax.grid(alpha=0.25)
    for method in methods:
        rows = [r for r in records if r["suite"] == "diversity" and r["topology"] == family and r["method"] == method]
        summary.append({"topology": family, "method": method, "seeds": len(rows), **{
            f"mean_{field}": statistics.mean(float(r[field]) for r in rows) for field in fields
        }, "min_quality": min(float(r["civilization_quality"]) for r in rows), "max_quality": max(float(r["civilization_quality"]) for r in rows)})
axes[0].set_ylabel("Civilization quality Q")
axes[-1].legend(fontsize=8)
fig.suptitle("Small datasets: paired methods on independent seeds; lines are seeds, not confidence intervals", fontsize=11)
save(fig, "final-topologies")
write_csv("final-diversity-summary.csv", summary)

fig, axes = plt.subplots(1, 4, figsize=(13, 4), layout="constrained", sharey=True)
for ax, family in zip(axes, families):
    for seed in seeds:
        rows = sorted([r for r in traces if r["suite"] == "diversity" and r["topology"] == family and int(r["dataset_seed"]) == seed], key=lambda r: int(r["evaluation"]))
        baseline = float(rows[0]["best_score"])
        values = [float(r["best_score"]) - baseline for r in rows]
        if any(values[i] < values[i-1] - 1e-8 for i in range(1, len(values))):
            raise ValueError("Hybrid incumbent worsened")
        ax.plot([int(r["evaluation"]) for r in rows], values, marker=".", label=f"Seed {seed}")
    ax.set_title(family.title())
    ax.set_xlabel("Candidate plans evaluated")
    ax.grid(alpha=0.25)
axes[0].set_ylabel("Q improvement over its greedy baseline")
axes[-1].legend(fontsize=8)
fig.suptitle("Hybrid convergence under the same shared search limits (maximum 12 evaluations)", fontsize=11)
save(fig, "final-convergence")

lines = ["| Size | Method | Completed | Quality Q | Median ms | Peak MiB |", "|---|---|---:|---:|---:|---:|"]
for row in scale:
    lines.append(f"| {row['size'].title()} | {labels[row['method']]} | {row['completed']:.0f}/{row['missions']} | {row['quality']:.3f} | {row['median_ms']:.2f} | {row['median_peak_mib']:.2f} |")
(root / "final-table.md").write_text("\n".join(lines) + "\n", encoding="utf-8")
print("\n".join(lines))
print("Saved three charts, scaling and diversity summaries, and the report table.")

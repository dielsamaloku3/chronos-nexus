"""Measure the current algorithms and write CSVs and SVG figures.

Usage: python tools/Run-AlgorithmComparison.py [--skip-runs] [--quick]
       [--only route,forecast,robustness,meta,scaling,replan,exact,worst]

Datasets are generated with tools/New-Dataset.ps1 (seed 42, Windows
PowerShell) into work/datasets, the same folders the launcher uses. Every run
is one process of build/chronos_nexus.exe; results go to docs/experiments.
--skip-runs only redraws the figures from existing CSVs. --quick uses one
repetition and skips Extreme (a smoke test, not for the report). --only
reruns the named parts and keeps the other CSVs. Figures need no library.
"""
import csv
import pathlib
import statistics
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "experiments"
DATA = ROOT / "work" / "datasets"
RUNS = ROOT / "work" / "comparison"
EXE = ROOT / "build" / ("chronos_nexus.exe" if sys.platform == "win32" else "chronos_nexus")
BENCH = ROOT / "build" / ("route_benchmark.exe" if sys.platform == "win32" else "route_benchmark")
EXACT = ROOT / "build" / ("exact_benchmark.exe" if sys.platform == "win32" else "exact_benchmark")
WORST = ROOT / "work" / "worst"
QUICK = "--quick" in sys.argv
ONLY = set(sys.argv[sys.argv.index("--only") + 1].split(",")) if "--only" in sys.argv else None
LAUNCHER = ["--until-hours", "240", "--planner", "auto", "--max-search-nodes", "16000000",
            "--max-candidates", "800000", "--planner-ms", "20000", "--search-ms", "5000",
            "--search-evaluations", "12"]
FULL_EXTRA = ["--react-to-events", "--forecast-days", "5", "--construction-budget", "2000"]
BLUE, ORANGE, AQUA, YELLOW = "#257de0", "#f47230", "#00b894", "#f2a600"  # Categorical slots 1-4 (validated default palette).


def dataset(size, content="basic", topology="ring", seed=42):
    name = size if content == "basic" else f"{size}-full"
    if topology != "ring":
        name += f"-{topology}-{seed}"
    folder = DATA / name
    if not (folder / "planets.csv").exists():
        subprocess.run(["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-File",
                        str(ROOT / "tools" / "New-Dataset.ps1"), "-Size", size, "-Seed", str(seed),
                        "-Topology", topology, "-Content", content, "-OutputDirectory", str(folder)],
                       check=True)
    return folder


def run(folder, args, tag):
    RUNS.mkdir(parents=True, exist_ok=True)
    report = RUNS / f"{tag}.csv"
    subprocess.run([str(EXE), "--dataset", str(folder), *args, "--summary", "--report", str(report)],
                   check=True, stdout=subprocess.DEVNULL)
    with report.open(newline="", encoding="utf-8-sig") as stream:
        return next(csv.DictReader(stream))


def write(name, rows):
    with (OUT / name).open("w", newline="", encoding="utf-8") as stream:
        writer = csv.DictWriter(stream, fieldnames=list(rows[0]))
        writer.writeheader()
        writer.writerows(rows)
    print("wrote", name)


def read(name):
    with (OUT / name).open(newline="", encoding="utf-8") as stream:
        return list(csv.DictReader(stream))


# Civilization quality: Q = sum(weight * component) - penalty (README).
COMPONENTS = ["survival_rate", "resource_security", "economic_growth", "scientific_progress",
              "territorial_expansion", "mission_success"]
BASE_WEIGHTS = [30, 25, 10, 10, 10, 15]
SHORT = ["S", "R", "E", "C", "X", "J"]


def weight_scenarios():
    """Default weights, each weight halved and raised by half (positive weights
    rescaled to the same total of 100), and equal weights."""
    yield "default", BASE_WEIGHTS
    for i, name in enumerate(SHORT):
        for factor, label in [(0.5, "x0.5"), (1.5, "x1.5")]:
            w = list(BASE_WEIGHTS)
            w[i] *= factor
            total = sum(w)
            yield f"{name} {label}", [100 * v / total for v in w]
    yield "equal", [100 / 6] * 6


def kendall(a, b):
    """Kendall rank agreement of two score lists (1 = same order, -1 = reversed)."""
    pairs = [(i, j) for i in range(len(a)) for j in range(i + 1, len(a))]
    sign = lambda v: (v > 1e-9) - (v < -1e-9)
    agree = sum(sign(a[i] - a[j]) * sign(b[i] - b[j]) for i, j in pairs)
    return agree / len(pairs)


def sensitivity(rows):
    datasets = list(dict.fromkeys(r["dataset"] for r in rows))
    methods = list(dict.fromkeys(r["method"] for r in rows))
    def scores(weights, name):
        out = []
        for m in methods:
            runs = [r for r in rows if r["dataset"] == name and r["method"] == m]
            out.append(statistics.mean(sum(w * float(r[c]) for w, c in zip(weights, COMPONENTS)) - float(r["penalty"])
                                       for r in runs))
        return out
    result = []
    for scenario, weights in weight_scenarios():
        for name in datasets:
            base, now = scores(BASE_WEIGHTS, name), scores(weights, name)
            order = sorted(range(len(methods)), key=lambda i: -now[i])
            result.append({"scenario": scenario, "weights": " ".join(f"{w:.1f}" for w in weights),
                           "dataset": name, "best": methods[order[0]],
                           "ranking": " > ".join(methods[i] for i in order),
                           "kendall": round(kendall(base, now), 3),
                           "greedy_last": int(order[-1] == methods.index("greedy")),
                           **{f"Q_{m}": round(v, 3) for m, v in zip(methods, now)}})
    return result


def wanted(part):
    return ONLY is None or part in ONLY


def measure():
    sizes = ["Small", "Medium", "Large"] + ([] if QUICK else ["Extreme"])
    reps = 1 if QUICK else 3

    RUNS.mkdir(parents=True, exist_ok=True)
    # 1. Route search: Dijkstra vs A* with landmarks; scalar vs Pareto.
    if wanted("route"):
        route_csv = RUNS / "route-search.csv"
        route_csv.unlink(missing_ok=True)
        for size, content in [("Small", "full"), ("Medium", "full"), ("Large", "full"), ("Large", "basic")]:
            subprocess.run([str(BENCH), str(dataset(size, content)), "300", "42", str(route_csv)],
                           check=True, stdout=subprocess.DEVNULL)
        with route_csv.open(newline="", encoding="utf-8") as stream:
            rows = list(csv.DictReader(stream))
        for row in rows:
            row["dataset"] = pathlib.Path(row["dataset"]).name
        write("route-search.csv", rows)

    # 2. Forecast allocation: min-cost flow vs greedy (full content).
    if wanted("forecast"):
        rows = []
        for size in sizes[:3]:
            for method in ["flow", "greedy"]:
                r = run(dataset(size, "full"), LAUNCHER + FULL_EXTRA + ["--forecast-allocation", method],
                        f"forecast-{size}-{method}")
                rows.append({"size": size, "method": method, "requested": r["forecast_requested"],
                             "planned": r["forecast_planned"], "weighted": r["forecast_weighted"],
                             "generated_missions": r["generated_missions"], "completed": r["completed"],
                             "failed": r["failed"], "unmet_consumption": r["unmet_consumption"],
                             "Q": r["civilization_quality"], "seconds": float(r["total_ms"]) / 1000})
        write("forecast-allocation.csv", rows)

    # 3. Robust deadlines under travel-time uncertainty (20 stress samples).
    if wanted("robustness"):
        rows = []
        for size in sizes[:3]:
            for robustness in ["0", "1"]:
                r = run(dataset(size, "full"), LAUNCHER + ["--forecast-days", "5", "--construction-budget", "2000",
                        "--robustness", robustness, "--uncertainty-samples", "20", "--seed", "7"],
                        f"robust-{size}-{robustness}")
                rows.append({"size": size, "robustness": robustness, "assigned": r["assigned"],
                             "completed": r["completed"], "failed": r["failed"],
                             "Q": r["civilization_quality"], "stress_mean_Q": r["uncertainty_mean"],
                             "stress_worst_Q": r["uncertainty_worst"], "stress_stddev": r["uncertainty_stddev"]})
        write("robustness.csv", rows)

    # 4. Metaheuristic: simulated annealing vs hill climbing vs genetic algorithm, 5 seeds.
    if wanted("meta"):
        rows = []
        cases = [("Small", "basic", "ring", 42), ("Small", "full", "ring", 42),
                 ("Small", "full", "random", 43), ("Small", "full", "hub", 43)]
        for size, content, topology, seed in cases:
            folder = dataset(size, content, topology, seed)
            for evaluations in ["40", "150"]:
                for method in ["annealing", "hill-climbing", "genetic"]:
                    for run_seed in range(1, 6 if not QUICK else 2):
                        r = run(folder, ["--until-hours", "240", "--planner", "hybrid", "--search-evaluations",
                                         evaluations, "--search-ms", "120000", "--metaheuristic", method,
                                         "--seed", str(run_seed)], "meta")
                        rows.append({"dataset": folder.name, "evaluations": evaluations, "method": method,
                                     "seed": run_seed, "baseline_Q": r["search_baseline_score"],
                                     "best_Q": r["search_best_score"],
                                     "gain": float(r["search_best_score"]) - float(r["search_baseline_score"]),
                                     "worse_accepted": r["worse_accepted"], "ms": r["schedule_ms"]})
        write("metaheuristic.csv", rows)

    # 4b. Sensitivity of the civilization weights. Each plan is produced once
    #     with the default weights (greedy and the three metaheuristics, 40 evaluations, K=4 candidate ships as auto uses above 200 missions,
    #     3 seeds); its six components and its penalty are then
    #     re-weighted. A weight set is robust if the methods keep their order.
    if wanted("weights"):
        rows = []
        methods = [("greedy", ["--planner", "greedy"]),
                   ("hill-climbing", ["--planner", "hybrid", "--metaheuristic", "hill-climbing"]),
                   ("annealing", ["--planner", "hybrid", "--metaheuristic", "annealing"]),
                   ("genetic", ["--planner", "hybrid", "--metaheuristic", "genetic"])]
        for size, content in [("Small", "basic"), ("Small", "full"), ("Medium", "basic"), ("Medium", "full")]:
            folder = dataset(size, content)
            for method, args in methods:
                for run_seed in ([1] if method == "greedy" else range(1, 4 if not QUICK else 2)):
                    extra = FULL_EXTRA if content == "full" else []
                    r = run(folder, ["--until-hours", "240", "--search-evaluations", "40", "--search-ms", "120000", "--candidate-ships", "4",
                                     "--seed", str(run_seed), *args, *extra], "weights")
                    rows.append({"dataset": folder.name, "method": method, "seed": run_seed,
                                 **{k: r[k] for k in COMPONENTS}, "penalty": r["quality_penalty"],
                                 "Q": r["civilization_quality"]})
        write("weight-components.csv", rows)
        write("weight-sensitivity.csv", sensitivity(rows))

    # 4c. Hybrid vs greedy on the five measures the specification names:
    #     quality, runtime, memory, convergence and states explored. 40
    #     evaluations, 3 seeds, K=4 candidate ships above 200 missions (as auto).
    if wanted("hybrid"):
        import shutil
        rows, curves = [], []
        methods = [("greedy", ["--planner", "greedy"]),
                   ("hill-climbing", ["--planner", "hybrid", "--metaheuristic", "hill-climbing"]),
                   ("annealing", ["--planner", "hybrid", "--metaheuristic", "annealing"]),
                   ("genetic", ["--planner", "hybrid", "--metaheuristic", "genetic"])]
        for size in ["Small", "Medium", "Large"]:
            folder = dataset(size)
            ships = [] if size == "Small" else ["--candidate-ships", "4"]
            for method, args in methods:
                for run_seed in ([1] if method == "greedy" else range(1, 4 if not QUICK else 2)):
                    plan = RUNS / "hybrid-plan"
                    shutil.rmtree(plan, ignore_errors=True)
                    r = run(folder, ["--until-hours", "240", "--search-evaluations", "40", "--search-ms", "600000",
                                     "--seed", str(run_seed), *ships, *args, "--plan-output", str(plan)], "hybrid")
                    rows.append({"size": size, "method": method, "seed": run_seed,
                                 "Q": r["civilization_quality"], "completed": r["completed"],
                                 "planning_s": float(r["schedule_ms"]) / 1000,
                                 "total_s": float(r["total_ms"]) / 1000,
                                 "peak_mib": float(r["peak_memory_bytes"]) / 2**20,
                                 "evaluations": r["candidate_solutions_evaluated"],
                                 "states_explored": r["states_explored"],
                                 "candidates": r["total_candidates"]})
                    if run_seed == 1 and method != "greedy":
                        with (plan / "convergence.csv").open(newline="", encoding="utf-8") as stream:
                            for c in csv.DictReader(stream):
                                curves.append({"size": size, "method": method, "evaluation": c["evaluation"],
                                               "best_Q": c["best_score"]})
        write("hybrid-vs-greedy.csv", rows)
        write("hybrid-convergence.csv", curves)

    # 5. Scaling of the default pipeline, basic and full content.
    if wanted("scaling"):
        rows = []
        for content in ["basic", "full"]:
            for size in sizes:
                for rep in range(1 if size == "Extreme" else reps):
                    extra = FULL_EXTRA if content == "full" else ["--react-to-events"]
                    r = run(dataset(size, content), LAUNCHER + extra, f"scale-{content}-{size}-{rep}")
                    rows.append({"content": content, "size": size, "repetition": rep + 1,
                                 "planets": r["planets"], "routes": r["routes"], "ships": r["ships"],
                                 "missions": int(r["input_missions"]) + int(r["generated_missions"]) + int(r["event_missions"]),
                                 "events": r["events"], "completed": r["completed"], "failed": r["failed"],
                                 "unscheduled": r["unscheduled"], "Q": r["civilization_quality"],
                                 "seconds": float(r["total_ms"]) / 1000,
                                 "peak_mib": float(r["peak_memory_bytes"]) / 1048576,
                                 "states_explored": r["states_explored"],
                                 "reduction_percent": r["candidate_reduction_percent"],
                                 "route_search": r["route_search"], "stop": r["budget_stop"]})
        write("scaling-current.csv", rows)

    # 6. Re-planning: incremental repair (only ships whose route changed) vs
    #    the full baseline (every pending plan rescheduled after each route event).
    if wanted("replan"):
        rows = []
        for size in sizes[:3]:
            for mode in ["incremental", "full"]:
                # The full baseline on Large runs for minutes: one repetition.
                for rep in range(1 if mode == "full" and size == "Large" else reps):
                    r = run(dataset(size, "full"), LAUNCHER + FULL_EXTRA + ["--replan", mode], f"replan-{size}-{mode}-{rep}")
                    rows.append({"size": size, "mode": mode, "repetition": rep + 1,
                                 "invalidated_plans": r["invalidated_plans"],
                                 "repaired_assignments": r["repaired_assignments"],
                                 "repair_ms": r["repair_ms"], "repair_nodes": r["repair_nodes"],
                                 "mean_replan_ms": r["mean_replan_ms"], "completed": r["completed"],
                                 "failed": r["failed"], "Q": r["civilization_quality"],
                                 "seconds": float(r["total_ms"]) / 1000})
        write("replanning.csv", rows)

    # 7. Exact Branch and Bound vs heuristics on small sub-instances of Small
    #    (2 ships, 4-10 missions, 5 seeds); checks B&B against enumeration up to 8.
    if wanted("exact"):
        subprocess.run([str(EXACT), str(dataset("Small")), "6" if QUICK else "10", "2" if QUICK else "5", "2", "60",
                        str(OUT / "exact-vs-heuristic.csv"), "8"], check=True)
        print("wrote exact-vs-heuristic.csv")

    # 8. Worst and hard cases on Large (basic): deadlines scaled down until most
    #    missions are infeasible (every ship and Pareto search is tried and
    #    fails), and a network cut in two halves so that cross missions have no
    #    path at all (each search exhausts its component).
    if wanted("worst"):
        import shutil
        base = dataset("Large")
        rows = []
        def variant(name, missions=None, routes=None):
            folder = WORST / name
            if folder.exists():
                shutil.rmtree(folder)
            shutil.copytree(base, folder)
            for file, change in [("missions.csv", missions), ("routes.csv", routes)]:
                if change is None:
                    continue
                with (folder / file).open(newline="", encoding="utf-8-sig") as stream:
                    table = list(csv.DictReader(stream))
                fields = list(table[0])
                table = [row for row in (change(row) for row in table) if row is not None]
                with (folder / file).open("w", newline="", encoding="utf-8") as stream:
                    writer = csv.DictWriter(stream, fieldnames=fields)
                    writer.writeheader()
                    writer.writerows(table)
            return folder
        def scale_deadline(factor):
            def change(row):
                row["deadline_hours"] = f'{max(1.0, float(row["deadline_hours"]) * factor):g}'
                return row
            return change
        half = sum(1 for _ in (base / "planets.csv").open(encoding="utf-8")) // 2
        cut = lambda row: None if (int(row["from"]) <= half) != (int(row["to"]) <= half) else row
        cases = [("afati x1.0", base), ("afati x0.5", variant("deadline-50", scale_deadline(0.5))),
                 ("afati x0.25", variant("deadline-25", scale_deadline(0.25))),
                 ("afati x0.1", variant("deadline-10", scale_deadline(0.1))),
                 ("rrjet i ndarë", variant("network-cut", routes=cut))]
        for name, folder in cases:
            for rep in range(reps):
                r = run(folder, LAUNCHER + ["--react-to-events"], f"worst-{folder.name}-{rep}")
                rows.append({"case": name, "repetition": rep + 1, "routes": r["routes"],
                             "missions": r["input_missions"], "assigned": r["assigned"],
                             "unscheduled": r["unscheduled"], "completed": r["completed"],
                             "candidates": r["candidates"], "nodes": r["nodes"],
                             "pareto_searches": r["pareto_searches"], "pareto_abandoned": r["pareto_abandoned"],
                             "schedule_ms": r["schedule_ms"], "seconds": float(r["total_ms"]) / 1000,
                             "Q": r["civilization_quality"], "stop": r["budget_stop"]})
        write("worst-case.csv", rows)


# Figures are plain SVG written here (no plotting library needed): grouped
# bars or lines, one shared y axis per panel, light grid, legend on top.
INK, MUTED, GRID = "#1f2328", "#59636e", "#e6e8eb"


def esc(text):
    return str(text).replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;")


def nice_ticks(low, high, log=False):
    import math
    if log:
        a, b = math.floor(math.log10(low)), math.ceil(math.log10(high))
        return [10 ** e for e in range(a, b + 1)]
    span = (high - low) or 1.0
    raw = span / 5
    step = 10 ** math.floor(math.log10(raw))
    for m in (1, 2, 2.5, 5, 10):
        if raw <= m * step:
            step *= m
            break
    first = math.floor(low / step) * step
    ticks, t = [], first
    while t <= high + 1e-9 * step:
        ticks.append(round(t, 10))
        t += step
    if ticks[-1] < high:
        ticks.append(ticks[-1] + step)
    return ticks


def label(v):
    if v >= 1000:
        return f"{v / 1000:g}k"
    return f"{v:g}"


def panel(x0, y0, w, h, title, ylabel, groups, series, kind="bar", log=False, lo=None, hi=None):
    """series: list of (name, color, values) with one value per group."""
    import math
    out = []
    left, right, top, bottom = 52, 10, 28, 40
    pw, ph = w - left - right, h - top - bottom
    values = [v for _, _, vs in series for v in vs if v is not None]
    low = lo if lo is not None else (min(values) if log else min(0.0, min(values)))
    high = hi if hi is not None else max(values)
    ticks = nice_ticks(low, high, log)
    low, high = ticks[0], ticks[-1]
    f = (lambda v: math.log10(v)) if log else (lambda v: v)
    y = lambda v: y0 + top + ph - (f(v) - f(low)) / ((f(high) - f(low)) or 1) * ph
    out.append(f'<text x="{x0 + left}" y="{y0 + 16}" font-size="13" font-weight="600" fill="{INK}">{esc(title)}</text>')
    for t in ticks:
        out.append(f'<line x1="{x0 + left}" x2="{x0 + left + pw}" y1="{y(t):.1f}" y2="{y(t):.1f}" stroke="{GRID}"/>')
        out.append(f'<text x="{x0 + left - 6}" y="{y(t) + 4:.1f}" font-size="11" text-anchor="end" fill="{MUTED}">{label(t)}</text>')
    out.append(f'<text transform="translate({x0 + 13},{y0 + top + ph / 2}) rotate(-90)" font-size="11" '
               f'text-anchor="middle" fill="{MUTED}">{esc(ylabel)}</text>')
    slot = pw / len(groups)
    for g, name in enumerate(groups):
        cx = x0 + left + slot * (g + 0.5)
        out.append(f'<text x="{cx:.1f}" y="{y0 + top + ph + 18}" font-size="11" text-anchor="middle" fill="{INK}">{esc(name)}</text>')
    base = y(max(low, 0.0) if not log else low)
    if kind == "bar":
        bw = min(34.0, slot * 0.8 / len(series))
        for k, (_, color, vs) in enumerate(series):
            for g, v in enumerate(vs):
                cx = x0 + left + slot * (g + 0.5) + (k - (len(series) - 1) / 2) * (bw + 2)
                top_y = y(v)
                out.append(f'<rect x="{cx - bw / 2:.1f}" y="{min(top_y, base):.1f}" width="{bw:.1f}" '
                           f'height="{max(abs(base - top_y), 0.5):.1f}" rx="2" fill="{color}"/>')
    else:
        for _, color, vs in series:
            points = " ".join(f"{x0 + left + slot * (g + 0.5):.1f},{y(v):.1f}" for g, v in enumerate(vs) if v is not None)
            out.append(f'<polyline points="{points}" fill="none" stroke="{color}" stroke-width="2"/>')
            for g, v in enumerate(vs):
                if v is not None and len(vs) <= 20:  # Dense curves: line only, markers would overlap.
                    out.append(f'<circle cx="{x0 + left + slot * (g + 0.5):.1f}" cy="{y(v):.1f}" r="4" '
                               f'fill="{color}" stroke="white" stroke-width="2"/>')
    out.append(f'<line x1="{x0 + left}" x2="{x0 + left + pw}" y1="{y0 + top + ph}" y2="{y0 + top + ph}" stroke="{MUTED}"/>')
    return out


def figure(name, panels, legend, width_each=430, height=300):
    width = width_each * len(panels)
    parts = []
    for i, spec in enumerate(panels):
        parts += panel(i * width_each, 26, width_each, height, **spec)
    x = 52
    for text, color in legend:
        parts.append(f'<rect x="{x}" y="6" width="12" height="12" rx="2" fill="{color}"/>')
        parts.append(f'<text x="{x + 17}" y="16" font-size="12" fill="{INK}">{esc(text)}</text>')
        x += 30 + 7 * len(text)
    svg = (f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height + 30}" '
           f'viewBox="0 0 {width} {height + 30}" font-family="Segoe UI, Helvetica, Arial, sans-serif">'
           f'<rect width="100%" height="100%" fill="white"/>' + "".join(parts) + "</svg>\n")
    (OUT / name).write_text(svg, encoding="utf-8")
    print("wrote", name)


def plot():
    routes = read("route-search.csv")
    names = [r["dataset"] for r in routes]
    num = lambda rows, field: [float(r[field]) for r in rows]
    figure("route-search.svg", [
        dict(title="Lokacione të vendosura për pyetje (kosto e njëjtë)", ylabel="Mesatarja e lokacioneve", groups=names,
             series=[("Dijkstra", BLUE, num(routes, "dijkstra_nodes")), ("A*", ORANGE, num(routes, "astar_nodes"))]),
        dict(title="Koha për pyetje", ylabel="Milisekonda", groups=names,
             series=[("Dijkstra", BLUE, num(routes, "dijkstra_ms")), ("A*", ORANGE, num(routes, "astar_ms"))]),
        dict(title="Pyetje me kufizime të zgjidhura (nga 300)", ylabel="Rrugë të realizueshme", groups=names,
             series=[("Scalar", BLUE, num(routes, "scalar_feasible")), ("Pareto", ORANGE, num(routes, "pareto_feasible"))]),
    ], [("Dijkstra / rruga skalare më e lirë", BLUE), ("A* me pika referimi / kërkimi Pareto me kufizime", ORANGE)])

    forecast = read("forecast-allocation.csv")
    sizes = list(dict.fromkeys(r["size"] for r in forecast))
    pick = lambda method: [100 * float(r["planned"]) / max(1.0, float(r["requested"]))
                           for s in sizes for r in forecast if r["size"] == s and r["method"] == method]
    figure("forecast-allocation.svg", [
        dict(title="Mungesa e parashikuar e mbuluar nga furnizimi", ylabel="% e njësive që mungojnë",
             groups=sizes, series=[("Greedy", BLUE, pick("greedy")), ("Flow", ORANGE, pick("flow"))], hi=100),
    ], [("Greedy, një dhurues", BLUE), ("Rrjedhë me kosto minimale", ORANGE)], width_each=520)

    robust = read("robustness.csv")
    sizes = list(dict.fromkeys(r["size"] for r in robust))
    get = lambda level, field: [float(r[field]) for s in sizes for r in robust if r["size"] == s and r["robustness"] == level]
    values = get("0", "stress_worst_Q") + get("1", "stress_mean_Q") + get("0", "stress_mean_Q") + get("1", "stress_worst_Q")
    lo, hi = min(values) - 2, max(values) + 1
    figure("robustness.svg", [
        dict(title="Q mesatar në 20 skenarë të pasigurt", ylabel="Q", groups=sizes, lo=lo, hi=hi,
             series=[("0", BLUE, get("0", "stress_mean_Q")), ("1", ORANGE, get("1", "stress_mean_Q"))]),
        dict(title="Q më i keq në 20 skenarë të pasigurt", ylabel="Q", groups=sizes, lo=lo, hi=hi,
             series=[("0", BLUE, get("0", "stress_worst_Q")), ("1", ORANGE, get("1", "stress_worst_Q"))]),
    ], [("Kohët e pritura (robustness 0)", BLUE), ("Kohët në rastin më të keq (robustness 1)", ORANGE)])

    meta = read("metaheuristic.csv")
    names = list(dict.fromkeys(r["dataset"] for r in meta))
    mean = lambda method, ev: [statistics.mean(float(r["gain"]) for r in meta if r["dataset"] == n and
                                               r["method"] == method and r["evaluations"] == ev) for n in names]
    gains = [v for ev in ["40", "150"] for m in ["hill-climbing", "annealing", "genetic"] for v in mean(m, ev)]
    figure("metaheuristic.svg", [
        dict(title=f"{ev} vlerësime: fitimi mesatar i Q mbi greedy (5 farë)", ylabel="Fitimi i Q", groups=names,
             lo=min(0.0, min(gains)), hi=max(gains),
             series=[("HC", BLUE, mean("hill-climbing", ev)), ("SA", ORANGE, mean("annealing", ev)),
                     ("GA", AQUA, mean("genetic", ev))])
        for ev in ["40", "150"]
    ], [("Hill climbing", BLUE), ("Simulated annealing (kalitja e simuluar)", ORANGE),
        ("Algoritëm gjenetik", AQUA)], width_each=520)

    scale = read("scaling-current.csv")
    order = [s for s in ["Small", "Medium", "Large", "Extreme"] if any(r["size"] == s for r in scale)]
    series = {}
    for content, color in [("basic", BLUE), ("full", ORANGE)]:
        def med(field):
            out = []
            for s in order:
                vals = [float(r[field]) for r in scale if r["size"] == s and r["content"] == content]
                out.append(statistics.median(vals) if vals else None)
            return out
        share = [None if c is None else 100 * c / m for c, m in zip(med("completed"), med("missions"))]
        series[content] = (color, share, med("seconds"), med("peak_mib"))
    line = lambda idx: [(c, series[c][0], series[c][idx]) for c in series]
    def bounds(idx):
        vals = [v for c in series for v in series[c][idx] if v is not None]
        return min(vals), max(vals)
    figure("scaling-current.svg", [
        dict(title="Misione të përfunduara", ylabel="% e të gjitha misioneve", groups=order, kind="line",
             series=line(1), lo=0, hi=100),
        dict(title="Koha e llogaritjes (mediana)", ylabel="Sekonda (shkallë log)", groups=order, kind="line",
             series=line(2), log=True, lo=bounds(2)[0], hi=bounds(2)[1]),
        dict(title="Memoria maksimale", ylabel="MiB (shkallë log)", groups=order, kind="line",
             series=line(3), log=True, lo=bounds(3)[0], hi=bounds(3)[1]),
    ], [("Përmbajtje bazë", BLUE), ("Përmbajtje e plotë (parashikim, ngjarje, ndërtim)", ORANGE)], width_each=400)


def plot_new():
    """Figures of the re-planning, exact, worst-case and hybrid experiments."""
    if (OUT / "hybrid-convergence.csv").exists():
        curves = read("hybrid-convergence.csv")
        sizes = list(dict.fromkeys(r["size"] for r in curves))
        def curve(size, method):
            values = {int(r["evaluation"]): float(r["best_Q"]) for r in curves
                      if r["size"] == size and r["method"] == method}
            return [values.get(e) for e in range(1, 41)]
        panels = []
        for size in sizes:
            series = [(name, color, curve(size, method)) for name, color, method in
                      [("HC", BLUE, "hill-climbing"), ("SA", ORANGE, "annealing"), ("GA", AQUA, "genetic")]]
            values = [v for _, _, vs in series for v in vs if v is not None]
            spread = max(values) - min(values)
            panels.append(dict(title=f"{size}: Q i inkumbentit sipas vlerësimit", ylabel="Q", kind="line",
                               groups=[str(e) if e == 1 or e % 10 == 0 else "" for e in range(1, 41)],
                               lo=min(values) - 0.05 * spread, hi=max(values) + 0.05 * spread, series=series))
        figure("hybrid-convergence.svg", panels, [("Hill climbing", BLUE), ("Simulated annealing", ORANGE),
                                                  ("Algoritëm gjenetik", AQUA)], width_each=430)
    if (OUT / "replanning.csv").exists():
        rows = read("replanning.csv")
        sizes = list(dict.fromkeys(r["size"] for r in rows))
        med = lambda mode, field: [statistics.median(float(r[field]) for r in rows
                                                     if r["size"] == s and r["mode"] == mode) for s in sizes]
        figure("replanning.svg", [
            dict(title="Planet e anuluara dhe të riplanifikuara", ylabel="Plane (shkallë log)", groups=sizes, log=True,
                 lo=max(1.0, min(med("incremental", "invalidated_plans") + med("full", "invalidated_plans"))),
                 series=[("I", BLUE, [max(1.0, v) for v in med("incremental", "invalidated_plans")]),
                         ("F", ORANGE, [max(1.0, v) for v in med("full", "invalidated_plans")])]),
            dict(title="Koha e riplanifikimit (mediana)", ylabel="Milisekonda (shkallë log)", groups=sizes, log=True,
                 lo=max(0.1, min(med("incremental", "repair_ms"))),
                 series=[("I", BLUE, [max(0.1, v) for v in med("incremental", "repair_ms")]),
                         ("F", ORANGE, [max(0.1, v) for v in med("full", "repair_ms")])]),
        ], [("Inkrementale (vetëm anijet e prekura)", BLUE), ("Rillogaritje e plotë", ORANGE)], width_each=470)
    if (OUT / "exact-vs-heuristic.csv").exists():
        rows = read("exact-vs-heuristic.csv")
        ns = sorted({int(r["n"]) for r in rows})
        def mean(method, field):  # None where the method did not run (enumeration stops at n = 8).
            out = []
            for n in ns:
                vals = [float(r[field]) for r in rows if int(r["n"]) == n and r["method"] == method]
                out.append(statistics.mean(vals) if vals else None)
            return out
        present = lambda *lists: [v for values in lists for v in values if v is not None]
        groups = [f"n={n}" for n in ns]
        leaves = present(mean("bnb", "evaluated"), mean("exhaustive", "evaluated"))
        figure("exact-gap.svg", [
            dict(title="Largësia mesatare nga optimumi i B&B", ylabel="Humbja e Q", groups=groups, lo=0,
                 series=[("G", BLUE, mean("greedy", "gap")), ("HC", ORANGE, mean("hill", "gap")),
                         ("SA", AQUA, mean("annealing", "gap")), ("GA", YELLOW, mean("genetic", "gap"))]),
        ], [("Greedy", BLUE), ("Hill climbing", ORANGE), ("Simulated annealing", AQUA),
            ("Algoritëm gjenetik", YELLOW)], width_each=640)
        figure("exact-search.svg", [
            dict(title="Renditje të plota të vlerësuara", ylabel="Renditje (shkallë log)", groups=groups, kind="line",
                 log=True, lo=min(leaves), hi=max(leaves),
                 series=[("B&B", BLUE, mean("bnb", "evaluated")), ("n!", ORANGE, mean("exhaustive", "evaluated"))]),
            dict(title="Koha mesatare", ylabel="Milisekonda (shkallë log)", groups=groups, kind="line", log=True,
                 lo=min(present(mean("bnb", "ms"), mean("exhaustive", "ms"))),
                 hi=max(present(mean("bnb", "ms"), mean("exhaustive", "ms"))),
                 series=[("B&B", BLUE, mean("bnb", "ms")), ("n!", ORANGE, mean("exhaustive", "ms"))]),
        ], [("Branch and Bound", BLUE), ("Enumerim i plotë (n!)", ORANGE)], width_each=470)
    if (OUT / "worst-case.csv").exists():
        rows = read("worst-case.csv")
        cases = list(dict.fromkeys(r["case"] for r in rows))
        med = lambda field: [statistics.median(float(r[field]) for r in rows if r["case"] == c) for c in cases]
        done = [100 * c / m for c, m in zip(med("completed"), med("missions"))]
        figure("worst-case.svg", [
            dict(title="Misione të përfunduara", ylabel="% e misioneve", groups=cases, lo=0, hi=100,
                 series=[("", BLUE, done)]),
            dict(title="Koha e planifikimit (mediana)", ylabel="Sekonda", groups=cases, lo=0,
                 series=[("", BLUE, [v / 1000 for v in med("schedule_ms")])]),
        ], [("Large, përmbajtje bazë", BLUE)], width_each=520)


if __name__ == "__main__":
    if "--skip-runs" not in sys.argv:
        measure()
    plot()
    plot_new()

# Experimental evidence

This folder holds the measurements cited by the main [README](../../README.md).
Earlier exploratory runs (19–22 November) were removed once the final evaluation
and the weighted scheduler comparison superseded them; they remain in Git history.

## Algorithm comparisons (5 December 2026)

Produced by `python tools/Run-AlgorithmComparison.py` (Windows; it generates the
datasets with seed 42 and runs `build/chronos_nexus.exe` and
`build/route_benchmark.exe`, `build/exact_benchmark.exe`). `--skip-runs` only
redraws the figures (plain SVG, no plotting library); `--only
route,forecast,robustness,meta,scaling,replan,exact,worst` reruns named parts.
Forecast, robustness and scaling rows were measured with the cost-model `auto`
selector, transport-cost flow and the route uncertainty files that include early
arrivals; the route-search and metaheuristic rows do not depend on those changes.

- `route-search.csv`, `route-search.svg`: 300 random queries per dataset;
  Dijkstra vs A* with landmarks (settled locations, equal costs) and scalar
  cheapest path vs the Pareto constrained search.
- `forecast-allocation.csv`, `forecast-allocation.svg`: min-cost flow vs greedy
  supply for forecast shortages.
- `robustness.csv`, `robustness.svg`: expected vs worst-case deadline checks,
  each plan stress-tested in 20 scenarios with route delays.
- `metaheuristic.csv`, `metaheuristic.svg`: simulated annealing vs hill climbing vs genetic algorithm,
  four Small datasets, five seeds, 40 and 150 evaluations.
- `weight-components.csv`, `weight-sensitivity.csv`: the civilization weights
  justified by sensitivity: plans of greedy and the three metaheuristics on Small
  and Medium (basic and full) re-weighted under 14 weight sets; method ranking
  compared with Kendall agreement.
- `hybrid-vs-greedy.csv`, `hybrid-convergence.csv`, `hybrid-convergence.svg`:
  greedy vs the hybrid with hill climbing, annealing and the genetic algorithm
  on Small, Medium and Large (basic), 40 evaluations, three seeds, measuring
  quality, planning time, peak memory, states explored and convergence (best Q
  after each evaluation, seed 1).
- `scaling-current.csv`, `scaling-current.svg`: the default pipeline at every
  size, basic and full content (three repetitions; one for Extreme).
- `exact-vs-heuristic.csv`, `exact-gap.svg`, `exact-search.svg`: exact Branch
  and Bound vs greedy, hill climbing, annealing and the genetic algorithm on 4-10 random missions of
  Small with 2 ships (5 seeds per size), and B&B vs plain enumeration of all
  n! orders up to n = 8 (the tool fails if their optima differ).
- `replanning.csv`, `replanning.svg`: incremental repair vs the full
  re-planning baseline (`--replan full`) on the full-content datasets.
- `worst-case.csv`, `worst-case.svg`: Large with every deadline scaled by 1,
  0.5, 0.25 and 0.1, and with the network cut into two halves.

## Current scheduler: weighted, stock-aware nearby search (4 December 2026)

- [weighted-nearby-comparison.csv](weighted-nearby-comparison.csv): the BFS,
  stock-blind scheduler (`--nearby-search bfs --no-stock-check`) against the
  default (`--planner auto`). It covers Small to Extreme under the quick budget
  (2M queue pops, 10k candidate checks) and Large to Extreme 4x under the
  extended budget (8M, 400k, event reaction). The two `Extreme-1.5M-routes` rows
  use the current Extreme preset (1,500,000 routes, 100,000 missions, 20,000
  ships) with the
  launcher's doubled budget (16M, 800k). Each row is one process run on a
  4-core i5-7200U laptop. Columns: completed, failed and unscheduled missions;
  full quality Q; compute seconds; peak resident MiB; search stop reason.

- [full-content-runs.csv](full-content-runs.csv): one launcher-setting run per
  size on the full-content datasets (`-Content full`: seven resources, three
  ship classes, facilities and all event kinds), with the time split into
  scheduling, repair and event response.

Reproduce one row (datasets come from `tools/New-Dataset.ps1`, seed 42, ring;
add `-Content full` and `--forecast-days 5 --construction-budget 2000` for the
full-content rows):

```powershell
./build/chronos_nexus.exe --dataset ./work/datasets/Extreme --until-hours 240 --planner auto --max-search-nodes 16000000 --max-candidates 800000 --planner-ms 20000 --search-ms 5000 --search-evaluations 12 --react-to-events --summary --report ./work/extreme.csv
```

## Final evaluation of the BFS scheduler (26 November 2026)

- [final-summary.md](final-summary.md): results, tables and figures for 65
  process runs and 168 convergence points.
- [final-methodology.md](final-methodology.md): the protocol.
- [final-validation.md](final-validation.md): the verification record.
- Raw data: `final-runs.csv`, `final-scale-summary.csv`,
  `final-diversity-summary.csv`, `final-convergence.csv`,
  `final-uncertainty-greedy.csv`, `final-uncertainty-hybrid.csv`,
  `final-budget.csv`, `final-civilization.csv` and `final-table.md`.
- Provenance: `final-environment.json`, `final-input-checksums.csv`,
  `final-source-checksums.csv` and `input-checksums.csv`.
- Figures: `final-scaling.png`, `final-topologies.png`, `final-convergence.png`.

Regenerate them with `tools/Run-FinalEvaluation.ps1`, then
`python tools/Plot-FinalEvaluation.py docs/experiments` (requires matplotlib).
These numbers describe the BFS scheduler; the current default is compared
against it above.

## Other experiments

- [selective-summary.md](selective-summary.md) with `selective-comparison.csv`:
  the stock-aware selective planner.
- [launcher-validation.md](launcher-validation.md) with `launcher-validation.csv`:
  the terminal launcher and the full Kaggle network.
- `kaggle-openflights.csv`: one historical run on the 100-airport OpenFlights scenario, before real distances were added
  (see [its dataset README](../../datasets/kaggle-openflights/README.md)).

## Dynamic-event mechanism checks

These small deterministic fixtures verify mechanisms, not general performance.

- `reactive-baseline.csv` and `reactive-enabled.csv` come from
  `examples/reactive-supply`. Production stops at hour 12. With a fixed
  schedule, 24 units go unmet. With event response enabled, one supplemental
  delivery covers the shortage. A repeated event at hour 13 sees the committed
  delivery and creates no duplicate.
- `construction-0.csv` and `construction-20.csv` come from
  `examples/construction` at a 48-hour horizon. With zero budget, 10 units go
  unmet. A budget of 20 builds one farm and leaves zero unmet.
- `transport-reactive.csv`: the reactive fixture to hour 60. One delivery
  covers distance 10 in 2 flight hours and uses 5 fuel units, which checks the
  transport metrics in the report.

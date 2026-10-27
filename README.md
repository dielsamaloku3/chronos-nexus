# Chronos Nexus

Project for **Dizajni dhe Analiza e Algoritmeve**.

Chronos Nexus models decisions for a changing interstellar civilization. The system is decomposed into algorithmic components so that each difficult subproblem can use a suitable method and can be evaluated independently.

## Scope and requirement map

| Requirement area | Planned implementation | Evidence in report |
|---|---|---|
| Dynamic weighted galaxy and entity models | C++20 graph plus typed planet, resource, spacecraft, mission, facility, route, and event models | Data structure definitions and update complexity |
| Mission-specific multi-objective route planning | Dijkstra baseline using a configurable weighted sum; A* and Pareto-label search are planned extensions for heuristic and non-dominated alternatives | Cost formulation, correctness conditions, and route experiments |
| Resource distribution | Student implementation of minimum-cost flow with shortage penalties and capacity constraints | Flow model, complexity, delivered/shortage measurements |
| Mission/spacecraft schedule | Student-designed urgency-aware hybrid: greedy construction, constraint repair, then bounded local search | Pseudocode, assumptions, failure cases, comparison against greedy baseline |
| Facility construction | 0/1 knapsack dynamic programming under construction budget | Recurrence, correctness argument, complexity |
| Prediction and uncertainty | Resource depletion forecast; reliability-aware route costs and deadline slack | Forecast examples and uncertainty assumptions |
| Dynamic events and incremental replanning | Versioned graph objects, dependency tracking for decisions, invalidate/replan affected missions | Event scenarios and replanning time |
| Search-space reduction and meta-optimization | Bounds, dominance/pruning, bounded local search; select exact/heuristic mode from size, urgency, and budget | Ablations and search-space reduction |
| Performance and scaling | Deterministic dataset generator and benchmark runner for the supplied size tiers | Tables/graphs with runtime, memory, quality, and counters |
| Deliverables | Modular C++ source, CMake build, usage documentation, tests, and this technical report | Build/run instructions and reproducible results |

## Algorithm plan

1. **Route planning:** Dijkstra is the exact baseline for nonnegative weighted-sum costs. Mission profiles choose weights for distance, fuel, time, risk, and unreliability. Later, A* uses geographic distance as an admissible lower bound when its assumptions hold. A weighted sum returns one trade-off; it does not enumerate every Pareto-optimal route.
2. **Resource allocation:** the current implementation builds a per-resource minimum-cost flow network from forecast surplus, active route capacities/costs, and forecast demand. A direct shortage edge with penalty keeps the model feasible. Flow handles expose shipment quantities per route. The current solver uses successive shortest augmenting paths with SPFA over the residual graph.
3. **Mission scheduling (student-designed):** score missions by urgency, shortage impact, importance, and deadline slack; greedily assign a feasible spacecraft and route; repair violations; then use bounded local moves (swap, reassign, defer) to improve total score. A deterministic budget limits candidate evaluations.
4. **Infrastructure:** 0/1 knapsack dynamic programming chooses facilities under budget, using a documented value estimate for resource, population, energy, and strategic effects.
5. **Prediction:** the current forecast estimates stock after a planning horizon and reports days until shortage and predicted storage overflow. Allocation reserves another horizon of expected consumption before marking stock as surplus. **Dynamic replanning:** every decision will record the route/resource/spacecraft versions it depends on. An event will mark affected decisions stale; only those decisions and their dependent reservations are reconsidered.
6. **Meta-optimization:** choose exact or bounded methods using input size, urgency, uncertainty, and remaining compute budget. The policy and thresholds will be measured and documented.

## Objective model (initial proposal)

The implementation will normalize score terms to comparable ranges before applying weights:

`Quality = ws*survival + wr*resource_security + we*economic_growth + wt*science + wx*expansion + wm*mission_success`

`Penalty = pc*transport_cost + pw*waste + pf*mission_failures + pr*risk + pe*energy + pk*compute_cost`

`CivilizationScore = Quality - Penalty`

Weights and normalization must be stated explicitly in the final report and included in configuration, rather than hidden in algorithm code.

## Build and run

Requires a C++20 compiler and CMake 3.20 or newer.

```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\chronos_nexus.exe
```

On single-configuration generators, the executable may be under `build/` instead of `build/Release/`.

## Current implementation status

Implemented so far: core entity models; directed adjacency lists; route validation, updates, and version tracking; mission-weighted Dijkstra; min-cost flow with tracked route shipment quantities; forecast-based resource allocation with shortage penalties; depletion/waste forecasts; and 0/1 facility knapsack DP. Still to implement: A*/Pareto alternatives, hybrid mission scheduler, event simulator and dependency-aware replanning, uncertainty experiments, data generator, benchmark runner, tests, and measured results. No experimental results are claimed yet.

## Final report checklist

- [ ] Formal problem, assumptions, input/output, and mathematical objective
- [ ] Data structures and update costs
- [ ] At least three meaningful algorithmic techniques, including a student-designed/modified one
- [ ] Pseudocode, correctness arguments, and best/average/worst time and space complexity
- [ ] NP-hard components and justification of heuristics/approximations
- [ ] Pruning, bounds, dominance, and measured search-space reduction
- [ ] Increasing dataset sizes, algorithm comparisons, and reproducible methodology
- [ ] Dynamic events, invalidation, replanning cost, uncertainty, and prediction
- [ ] Quality, runtime, memory, worst-case behavior, limitations, and conclusions
- [ ] Build/run instructions and test cases



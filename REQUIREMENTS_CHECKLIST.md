# Chronos Nexus requirements checklist

Source: professor's full problem description supplied in this conversation.
A requirement is complete only when its implementation, relevant tests, and
report evidence have been verified. Partial demos do not establish full coverage.
Unchecked boxes include partial implementations; the evidence audit at the end distinguishes them.

Verified measurements are maintained in docs/experiments. The 19 November update adds lazy stock advancement,
per-mission route caching, multiple resource CSV input, a common simulation horizon,
structured reports and automated tests. The 22 November evidence audit below supersedes the initial status.

## Core requirements

- [ ] 1. Large weighted dynamic graph with efficient storage and updates.
- [ ] 2. Model planets, colonies, stations, spacecraft, resources, routes, missions, events.
- [ ] 3. Efficient routing between locations.
- [ ] 4. Simultaneous distance, fuel, time, risk, reliability objectives.
- [ ] 5. Allocate limited resources among competing settlements.
- [ ] 6. Schedule spacecraft and missions respecting capacity, availability, priority, deadlines.
- [ ] 7. Choose infrastructure within a construction budget.
- [ ] 8. Handle changes to routes, resources, spacecraft, and missions.
- [ ] 9. Detect decisions invalidated by events.
- [ ] 10. Recompute affected decisions and preserve valid decisions.
- [ ] 11. Predict shortages and proactively schedule prevention.
- [ ] 12. Model route failure probabilities and variable travel times.
- [ ] 13. Implement at least three fundamentally different meaningful techniques.
- [ ] 14. Design or significantly modify at least one algorithm; document the contribution.
- [ ] 15. Analyze theoretical time and space complexity.
- [ ] 16. Run experiments on increasing dataset sizes.
- [ ] 17. Implement and measure pruning, approximation, or search reduction.
- [ ] 18. Respect predefined computation time and memory budgets.

## Model completeness

- [ ] Routes: distance, travel time, fuel, risk, capacity, reliability/failure, availability.
- [ ] Planets: population, production, consumption, storage, technology, defense, importance, location.
- [ ] Resources: food, water, energy, fuel, medicine, rare minerals, construction materials.
- [ ] Spacecraft: location, cargo/fuel capacity, current fuel, speed, availability, reliability, operating cost.
- [ ] Missions: origin, destination, resource and amount, deadline, priority, importance, required capabilities.
- [ ] Infrastructure: cost, construction time, resource/population/energy impacts, strategic value.
- [ ] State: consistent inventory, reservations, spacecraft timelines, operational constraints.
- [ ] Units and assumptions documented, including capacity windows and probability assumptions.

## Planning and events

- [ ] Allocation objective includes transportation, shortage penalties, risk, waste.
- [ ] Mission-dependent routing weights justified and evaluated.
- [ ] Missions can be assigned, delayed, or prioritized under feasible constraints.
- [ ] Infrastructure selection optimizes justified benefit within budget.
- [ ] Civilization objective defines exact components, normalization, and justified weights.
- [ ] Wormhole collapse and route closure.
- [ ] Pirate blockade.
- [ ] Spacecraft destruction and mechanical failure.
- [ ] Emergency medical supply request.
- [ ] Production decline, including the example 60 percent decline.
- [ ] New colony and population growth.
- [ ] Temporary resource unavailability.
- [ ] New urgent mission and increased route danger.
- [ ] Event time, affected object, severity, and event processing.
- [ ] Dependency structures and cascading invalidation across ship schedules.
- [ ] Release and restore reservations consistently when replanning.
- [ ] Explain which decisions survive, which change, and update complexity.
- [ ] Prediction includes stock evolution and scheduled deliveries.
- [ ] Uncertainty influences route and assignment decisions.

## Algorithms and report evidence

- [ ] Core algorithms implemented by students rather than delegated to optimization libraries.
- [ ] Formal definition, assumptions, mathematical formulation.
- [ ] Data structures, algorithm designs, pseudocode.
- [ ] Correctness arguments where formal guarantees apply.
- [ ] For heuristics: guarantees, assumptions, motivation, failure cases.
- [ ] Identify NP-hard components and justify exact/approximate choices.
- [ ] Best, average where meaningful, worst time and space bounds for major algorithms.
- [ ] Distinguish measured behavior from theoretical complexity.
- [ ] Establish reproducible baselines and controlled comparisons.
- [ ] Measure effectiveness of pruning and heuristics with comparable unpruned baselines.
- [ ] Worst-case behavior and scalability analysis.
- [ ] Results, tables, graphs, limitations, conclusions in GitHub README.

## Input and output

- [ ] Input covers graph, coordinates, wormholes, planets, resources, spacecraft, missions, infrastructure, events.
- [ ] Input validation and documented schema; hidden evaluation format adapted when provided.
- [ ] Output civilization plan, assignments, allocations, schedule, routes, infrastructure choices.
- [ ] Output predicted shortages, replanning decisions, overall score, detailed statistics.
- [ ] Distinguish planned deliveries from completed deliveries and mission outcomes.

## Required performance statistics

- [ ] Civilization score and population survival rate.
- [ ] Delivered resources, shortages, waste.
- [ ] Completed and failed missions.
- [ ] Total distance, fuel, transportation cost, risk.
- [ ] Graph nodes, candidate solutions, states explored.
- [ ] Search-space reduction percentage with defined denominator.
- [ ] Events handled and average replanning time.
- [ ] Total execution time and peak memory.

## Dataset and evaluation requirements

- [ ] Small: 100 planets, 500 routes, 50 missions.
- [ ] Medium: 1,000 planets, 10,000 routes, 500 missions.
- [ ] Large: 10,000 planets, 100,000 routes, 5,000 missions.
- [ ] Extreme: 100,000+ planets, 1,000,000+ routes, 50,000+ missions.
- [ ] Repeatable seeds, documented hardware/configuration, repeated measurements.
- [ ] Compare quality, runtime, memory, event handling, replanning.
- [ ] Prepare for unseen topology, unknown future events, and equal computation budgets.
- [ ] Adapt to official scoring coefficients when supplied.
- [ ] Kaggle dataset selection, license, citation, preprocessing, and mapping if used.
      Kaggle was mentioned verbally; the supplied written specification does not mandate it.

## Advanced challenges included in the requested full scope

- [ ] Meta-optimization selects algorithms by size, urgency, budget, uncertainty, and quality needs.
- [ ] Hybrid optimization combines techniques with constraint repair.
- [ ] Compare hybrid quality, runtime, memory, convergence, and states against baselines.

## Delivery

- [ ] Complete modular source code.
- [ ] Build and execution instructions verified from a clean checkout.
- [ ] Meaningful automated tests, including edge cases and regressions.
- [ ] Complete technical report in README.
- [ ] Reproducible experimental evaluation and results.
- [ ] Final audit of every requirement and evidence.
- [ ] Git author name dielsamaloku3; preserve user's configured email.

Construction integration evidence (partial requirement coverage): optional facilities
CSV, integer budget selection, completion events and production/population/strategic
updates are implemented. See tests/construction_test.cpp, Test-Dataset.ps1 and
examples/construction. Material costs, maintenance and calibrated utility remain
open; these checks do not mark the full development requirement complete.

Executed transport metrics: distance, flight hours, operating transportation cost
and additive route risk now appear in CLI/CSV. Fleet tests cover failed departure,
failed pickup and speed scaling; dataset tests cover reactive-trip reporting.
Full score, population survival and end-to-end hard budgets remain outstanding. Peak resident memory is now measured.

## Evidence audit — 22 November

Status is deliberately conservative: tests of a component do not prove the whole
integrated requirement. No numerical completion percentage is asserted.

| Requirement | Evidence now available | Remaining qualification |
|---|---|---|
| 1 Dynamic weighted graph | Directed adjacency, route versions; bounded runs through 1M edges | More topology distributions |
| 2 Full entities | Planet/resource/route/fleet/mission/facility models | Colony/station distinctions, capabilities and metadata input |
| 3 Routing | Weighted Dijkstra, residual-capacity filtering, cached delivery routes | Alternative feasible paths after reliability/fuel rejection |
| 4 Multiple objectives | Mission-specific distance/fuel/time/risk/reliability weights | Sensitivity and Pareto tradeoffs |
| 5 Resource allocation | Min-cost flow, shortage forecasts, actual pickups/deliveries | Full joint allocation with fleet optimization |
| 6 Scheduling | Greedy and hybrid, fuel/capacity/availability/deadline tests | Broader capability and adversarial cases |
| 7 Construction | Exact knapsack and bounded-space 1/2 approximation; timed completion | Calibrated civilization utility |
| 8 Dynamic changes | Timed route block/restore/risk and resource events | New colony, population, emergency mission and timed ship-event integration |
| 9 Invalidation | Route dependency index, cascading ship commitments | Dependencies for every remaining event family |
| 10 Local repair | Preserve unaffected commitments; cancel generations; repair affected missions | Busy-ship insertion and retry on restoration |
| 11 Prediction | Stock depletion, proactive dispatch, pending delivery-aware response | Multiple simultaneous supplemental shipments and failed incoming promises |
| 12 Uncertainty | Seeded outages, ship failure, travel-delay replay; reliability constraints | Calibration and optimizing expected/worst-case performance |
| 13 Different techniques | Dijkstra, min-cost flow, DP, greedy, BFS, local search | Core implementations exist; student explanation remains essential |
| 14 Modified algorithm | Shortage urgency repair and reverse-BFS nearby-ship candidate restriction | Additional topology/seed ablation, no universal novelty claim |
| 15 Analysis | Complexity, invariants, knapsack guarantee and hybrid monotonicity in README | Complete final cross-check for every module |
| 16 Scaling | Repeated bounded-budget runs on all four required dimensions | More seeds, hidden-data validation |
| 17 Reduction | Route caching, duplicate permutations, nearby-ship restriction, exact DP cap | Full search-space denominator is not defined; no fabricated reduction percentage |
| 18 Budgets | Exact queue-pop/candidate caps; cooperative time/memory stopping; peak memory | Hard process-wide limits including loading/execution/event repair |

Advanced challenges: hybrid construction/local search/feasibility repair and
rule-based method selection are implemented. They are not a globally optimal or
learned optimizer. Experiments compare quality, runtime and peak memory; full
convergence analysis and generalization remain open.

Highest-priority remaining deliverables: complete CivilizationScore and population
survival semantics; remaining timed event families; end-to-end budget enforcement;
expanded input schema; broader experiments, report review and presentation practice.

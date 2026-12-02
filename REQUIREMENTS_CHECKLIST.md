# Chronos Nexus — requirement evidence audit

Audit date: 1 December 2026. Scope: the professor's supplied **Chronos Nexus: Autonomous Interstellar Civilization Optimization** specification. This file maps requirements to implementation, tests and report evidence; it does not claim a grade or global optimality.

**Verified:** all 19 test groups passed on 26 November: 14 C++ suites, four PowerShell integration suites and the Windows supervisor suite. The source-only rebuild and integrated smoke test passed, 65 experiment runs completed, and all three figures were inspected. See [verification evidence](docs/experiments/final-validation.md).

**Latest revision:** all 21 test groups passed on 1 December (16 C++ suites,
four CLI integrations and the Windows supervisor). Auto's large-queue policy
and bounded shortage generation were
rechecked on Extreme. [Review, measured results and remaining limits](docs/REVIEW.md).
This supplements the historical 65-run evidence; it does not rerun that matrix.
The optional browser interface was removed on 2 December; execution and CSV exports remain available through the C++ command line.

## The 18 core requirements

“Implemented” below describes the available mechanism. Its scope and limitations are part of the result, not omitted exceptions.

| # | Requirement | Implementation and evidence | Qualification |
|---:|---|---|---|
| 1 | Large weighted dynamic graph | Implemented: directed adjacency lists, ID indexes, route versions and route updates in [Galaxy](include/chronos/galaxy.hpp) and [galaxy.cpp](src/galaxy.cpp). Scaling inputs reach 100,000 vertices and 1,000,000 edges. | Bounded runs can leave missions unassigned; loading a large graph is not proof of an optimal complete schedule. |
| 2 | Full entities and events | Implemented: [model.hpp](include/chronos/model.hpp), [dataset.hpp](include/chronos/dataset.hpp), [world_event.hpp](include/chronos/world_event.hpp). Planet/colony/station kinds, coordinates, population, technology, defense, seven resources, importance, ships/fleets, capabilities, missions, wormholes and facilities. [Metadata tests](tests/metadata_test.cpp). | Fleet IDs group ships; the model does not add coordinated fleet formations. Resource quantities use abstract simulation units. |
| 3 | Efficient route planning | Implemented: heap-based weighted Dijkstra, residual route-capacity checks, path reconstruction and delivery-route caching. [Fleet tests](tests/fleet_test.cpp), [hybrid tests](tests/hybrid_test.cpp). | Scalar shortest-path optimality applies to nonnegative weights. Rejecting the chosen route for a separate fuel/reliability constraint can miss another feasible route. |
| 4 | Multiple objectives | Implemented: mission-dependent distance/fuel/time/risk/reliability weights in [mission_scheduler.hpp](include/chronos/mission_scheduler.hpp). | Weighted scalarization is the chosen method; the specification does not require enumerating a Pareto frontier. Risk exposure and failure probability are distinct. |
| 5 | Limited-resource allocation | Implemented: shortage-generated cargo missions, donor reservations, incoming-delivery accounting, physical pickups and storage limits. [shortage_missions.hpp](include/chronos/shortage_missions.hpp), [resource_response.hpp](include/chronos/resource_response.hpp), [inventory tests](tests/inventory_test.cpp). Separate min-cost-flow implementation and oracle cases in [optimization tests](tests/optimization_test.cpp). | The fleet-integrated allocation is heuristic. The separate divisible-flow optimum is not asserted to solve joint ship scheduling. |
| 6 | Constrained spacecraft scheduling | Implemented: cargo/fuel/capability checks, speed, availability, priorities, deadlines, reliability and nonoverlapping ship commitments. [Fleet tests](tests/fleet_test.cpp), [metadata tests](tests/metadata_test.cpp). | No automatic refueling. Route cargo capacity is a shared planning-window budget. |
| 7 | Infrastructure under budget | Implemented: exact 0/1 knapsack or density-versus-best-single 1/2 approximation, with timed production/population/energy/technology/defense effects. [development_planner.hpp](include/chronos/development_planner.hpp), [construction tests](tests/construction_test.cpp), [optimization tests](tests/optimization_test.cpp). | Guarantees concern nonnegative additive facility value, not the complete civilization score. Construction-material consumption and maintenance are documented model extensions, not additional written requirements. |
| 8 | Dynamic routes, resources, ships and missions | Implemented: timed route changes, production/consumption changes, ship destruction/failure/restoration, new colonies/routes, population changes, resource quarantine and mission releases. [delivery_execution.hpp](include/chronos/delivery_execution.hpp), [world-event tests](tests/world_event_test.cpp), [integrated fixture](examples/civilization). | Equal-time ordering and atomic started-route semantics are documented in the report. Ship loss can abort an active mission. |
| 9 | Detect invalid decisions | Implemented: reverse route-to-mission indexes, ship-chain dependencies, mission generation numbers, departure/pickup validation and destroyed-ship checks. [Route-event tests](tests/route_event_test.cpp), [world-event tests](tests/world_event_test.cpp). | Detection does not imply every failed plan can be rescued. Inventory failures are recorded rather than counted as successful deliveries. |
| 10 | Recompute affected decisions | Implemented: affected pending missions are repaired with current stocks/fleet, retained commitments keep reservations, stale queue entries cannot execute. [urgent_replanning.hpp](include/chronos/urgent_replanning.hpp), [repair tests](tests/repair_test.cpp), [route-event tests](tests/route_event_test.cpp). | Graph/stock snapshots and commitment scans still have nonconstant cost. Busy or already committed ships are conservatively excluded; restoration does not retry every earlier failure. |
| 11 | Predict and prevent shortages | Implemented: depletion forecasts, initial preventive missions and event-triggered responses after rate/population/colony/resource-reopening changes. [Forecast integration](tests/Test-Forecast.ps1), [reactive tests](tests/reactive_test.cpp), [world-event tests](tests/world_event_test.cpp). | A response attempts a feasible supplemental shipment; it does not guarantee coverage when resources, ships or time are insufficient. |
| 12 | Uncertainty | Implemented: route/ship reliability in feasibility and seeded scenario replay with outages and travel-time variation. [uncertainty.hpp](include/chronos/uncertainty.hpp), [uncertainty tests](tests/uncertainty_test.cpp). | Independent scenario distributions are assumptions. Planning does not see sampled future outcomes or optimize a proven worst-case bound. |
| 13 | At least three different techniques | Implemented in meaningful components: Dijkstra for routing, greedy for scheduling, dynamic programming for construction and local search for hybrid improvement. Minimum-cost flow, BFS/DFS, sorting and Kruskal also have explicit implementations. | Core optimization is implemented in this repository; no external optimization solver supplies the answer. Auxiliary demonstration algorithms are distinguished from the integrated planning path. |
| 14 | Significant algorithm modification | Implemented: reverse-BFS nearby-ship candidate restriction with route feasibility checks, plus shortage-urgency repair. All-ships baseline and Nearby 8 comparison are reproducible. [mission_scheduler.hpp](include/chronos/mission_scheduler.hpp), [urgent_replanning.hpp](include/chronos/urgent_replanning.hpp). | This is a project-specific modification, not a claim of worldwide algorithmic novelty. It has no general approximation ratio. |
| 15 | Theoretical analysis | Report includes formal decomposition, data structures, pseudocode, correctness arguments, NP-hard components, best/worst time and space bounds, and the limits of average-case claims. See [README](README.md). | Report cross-check includes the current bounded donor-search policy. Empirical means are not theoretical average-case bounds. |
| 16 | Increasing-size experiments | Generator supports the four prescribed sizes. Earlier repeated bounded runs are retained; the expanded matrix adds topology/seed variation, Kaggle and paired uncertainty. [Evaluation protocol](docs/experiments/final-methodology.md), [evaluation script](tools/Run-FinalEvaluation.ps1). | [Final results](docs/experiments/final-summary.md) cover 65 runs and 168 convergence points. Small diversity cases complement rather than replace Large/Extreme measurements. |
| 17 | Search reduction / approximation | Implemented: route caching, duplicate-order elimination, nearby candidate selection, exact queue/candidate caps and bounded-size knapsack fallback. [Hybrid tests](tests/hybrid_test.cpp), [optimization tests](tests/optimization_test.cpp), comparative experiments. | Candidate reduction uses a defined mission/ship-pair denominator and includes budget-stopped work. It is not a percentage of safely pruned full civilization states. |
| 18 | Predefined time and memory budgets | Implemented: cooperative initial-search limits and a Windows Job Object supervisor covering the child process tree from before its first instruction. [BudgetRunner.cpp](tools/BudgetRunner.cpp), [Run-Budgeted.ps1](tools/Run-Budgeted.ps1), [BudgetTest.ps1](tests/BudgetTest.ps1). | OS cap concerns committed memory, not RSS; supervisor/compiler overhead is outside the child budget. Time enforcement has polling/OS overhead. Interruption returns a clearly marked empty fallback, not a completed simulation or a useful-quality guarantee. |

## Event examples from the specification

| Professor's example | Model/input mapping | Evidence |
|---|---|---|
| Wormhole collapse, major route closure, pirate blockade | `route-events.csv` with `block`; wormholes are identified in `route-details.csv` | Route-event tests and the integrated civilization example |
| Spacecraft destroyed or mechanically broken | `ship-events.csv`: `destroy`, `fail_until`, `restore` | World-event tests verify active cargo loss, replacement assignments and no revival after destruction |
| Emergency medical supplies / high-priority mission | `mission-events.csv`, `Medicine`, priority, deadline and capability mask | Integrated civilization example and metadata/world-event tests |
| Production decreases by 60% | `events.csv`: `scale_production` with value `0.4` | Integrated civilization example and resource-event tests |
| New colony / population increase | `colony-events.csv`, `population-events.csv`; optional new connecting routes | Temporal-reference validation, same-time releases and preventive-supply tests |
| Temporary resource unavailability | `resource-availability.csv`, availability `0` then `1` | Quarantine tests preserve hidden stock/rates and record unavoidable shortage |
| Route becomes more dangerous | `route-events.csv` with `risk` | Route-event tests and integrated example |

These are semantic event mappings. A pirate blockade does not require a separate combat simulator to represent its stated effect on a route.

## Objective, inputs, outputs and statistics

The full objective is implemented in [civilization_score.hpp](include/chronos/civilization_score.hpp): population survival, resource security, economic production, scientific progress, territorial expansion and mission success, minus transport, fuel, energy, waste, risk, failure and computation penalties. [Score tests](tests/score_test.cpp) check the direction of these effects. The README defines the exact formula and weight rationale. Mortality is an explicit synthetic life-support model, not an empirical biological claim. Resource importance affects generated-mission utility; aggregate resource-security accounting uses the documented abstract units.

[Dataset loading](include/chronos/dataset.hpp) validates mandatory CSV tables and optional entity/event metadata, including duplicates, nonfinite values, probabilities, unknown references and references before release. The public input contract is documented in [INPUT_FORMAT.md](docs/INPUT_FORMAT.md). Future objects remain absent from the initial planning graph; reserving external mission IDs prevents collisions without revealing future mission content to the optimizer.

`--plan-output DIRECTORY` exports nine files through [plan_export.hpp](include/chronos/plan_export.hpp):

| Output | Required information supplied |
|---|---|
| `missions.csv` | Cargo allocation, ship assignment, departure/arrival, selected route IDs, completed/failed/unscheduled status and failure reason |
| `resources.csv` | Final reserves, storage/rates and projected depletion time |
| `population.csv` | Expected survivors, integer population, technology and defense |
| `construction.csv` | Selected infrastructure, cost, completion time and completion status |
| `spacecraft.csv` | Final ship location, fuel, availability, destruction state, capabilities and fleet |
| `forecasts.csv` | Initial stock predictions and shortage times when forecasting is enabled |
| `replanning.csv` | Supplemental and replacement assignments |
| `score.csv` | Overall score and its positive component values |
| `convergence.csv` | Hybrid incumbent quality after each evaluated candidate |

[main.cpp](src/main.cpp) also reports every requested performance category: civilization score/survival; delivered, unmet and wasted resources; completed/failed missions; distance/fuel/transport cost/risk; graph expansions, candidate checks and evaluated plans; search reduction; events and mean replanning time; compute time and peak resident memory. Counters distinguish initial, hybrid, response and repair work. `states_explored` counts graph expansions, including repeated visits; it does not count unique full civilization states. `total_ms` excludes final plan/report serialization. [Civilization integration](tests/Test-Civilization.ps1) cross-checks exported outcomes, score and entity effects.

## Advanced challenges and experimental delivery

- **Meta-optimization:** `--planner auto` chooses hybrid for small instances with positive search time and greedy/nearby candidates for larger instances (K=1 from 10,000 missions, K=8 below that); construction independently chooses exact DP or approximation by table size. This is a documented rule-based policy, not a learned optimizer or an assertion that every listed selection factor must be used.
- **Hybrid:** feasible greedy construction, priority seed, seeded local swaps, duplicate elimination, deterministic execution scoring and strict incumbent improvement. Dynamic repair is applied when later events arrive. Known-state improvement does not guarantee improvement after unseen events.
- **Comparison:** the expanded protocol measures quality, runtime, memory, graph work, completion and convergence. Disconnected topology cases exercise structural infeasibility; fixed-budget large cases expose search starvation. Raw results and hashes remain reproducible.
- **Kaggle:** [OpenFlights dataset documentation](datasets/kaggle-openflights/README.md) records the source, license, cleaning, mapping and simulated operational fields. The additional [full network](datasets/kaggle-openflights-full/README.md) retains all 3,330 valid airports and 37,273 unique directed connections, with 5,000 simulated missions and 1,000 ships. Kaggle supplements the prescribed synthetic sizes; it was mentioned verbally and is not mandatory in the supplied written specification.

## Final delivery gates

| Deliverable | Evidence / verification state |
|---|---|
| Modular source and examples | Present under `include/chronos`, `src` and `examples`; source hash and file consistency checks passed |
| Build/run instructions | PowerShell/GCC source-only rebuild and integrated smoke test passed; CMake definition supplied but not executed on this machine |
| Automated tests | All 19 groups passed on 26 November, including the Windows BudgetTest suite |
| Technical report in GitHub README | Completed: formal model, algorithms, guarantees, complexity, measured results, three figures and limitations |
| Experimental evaluation | Completed: 65 runs, input/source hashes, 168 convergence records, summary tables and inspected PNG/SVG charts; old results retain their original score definition |
| Authorship and publication | Repository Git identity verified as `dielsamaloku3`; publication is recorded in Git history |

The only externally unavailable competition details are the official hidden-input adapter contract and any subsequently supplied scoring coefficients/evaluation procedure. They must be integrated when provided. They are not evidence that unseen evaluation has already passed. The present bounded heuristics deliberately permit partial schedules, especially at Extreme size; neither test success nor meeting a time budget establishes global optimality.

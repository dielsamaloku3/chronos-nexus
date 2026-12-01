# Chronos Nexus

Chronos Nexus is a C++20 project for **Dizajni dhe Analiza e Algoritmeve**. It plans and executes interstellar resource deliveries, selects infrastructure, predicts shortages and repairs affected decisions when the galaxy changes. It combines graph search, greedy scheduling, dynamic programming, local search and event-driven simulation. Core optimization algorithms are implemented in this repository without an external optimization solver.

This README is the technical report. Exact schemas are in [Input and output format](docs/INPUT_FORMAT.md), requirement evidence in [Requirements checklist](REQUIREMENTS_CHECKLIST.md), and raw measurements in [Final experiments](docs/experiments/final-summary.md). The model uses explicit simplifying assumptions and does not claim a globally optimal civilization plan.

## Build, test and run

### Local visual control panel

The interface in `visual/` uses HTML/CSS/JavaScript. The Python standard-library
bridge runs the real C++ executable; no optimization is reimplemented in the
browser and no Python package installation is required. Build the current source,
then run:

```powershell
./tools/Start-Visual.ps1 -Python python -Executable ./build/chronos_nexus.exe
```

Open `http://127.0.0.1:8765`. Choose a dataset and run Auto. The page first
explains input sizes, then the completed/failed/unassigned outcome. Separate
views expose missions, resources, ships, construction, forecasts, replanning,
population, events and performance. Tables use 50-row pages with primary-ID
search, mission-status filtering and complete CSV downloads. Clicking a mission
loads its approach/delivery path from the full graph, even beyond the first
120 locations; only the drawing is capped at 120 places and 800 edges.

Quick mode uses two million search pops and 10,000 ship checks; extended mode
uses eight million and 400,000. Both have a 20-second cooperative scheduler limit
and a 60-second child-process timeout. The comparison uses identical settings
for all-ships Greedy and the selected method. The server binds only to loopback,
accepts preset datasets and serializes executions. Memory is measured; this UI
does not replace the Windows committed-memory supervisor. Runs are stored in
ignored `work/visual-runs`. Stop a foreground server with Ctrl+C; `-Background`
starts a hidden server and `-OpenBrowser` opens its page on Windows. Starting the
launcher again reuses a running server instead of failing on an occupied port.

`python tests/test_visual_server.py` checks real C++ results, all exported tables,
mission detail, downloads, input validation and origin/path restrictions.
[Latest review and Extreme measurements](docs/REVIEW.md) distinguish corrections,
validation and remaining limitations. The full 21-group C++/CLI/supervisor suite
passed on 1 December 2026; the earlier 19-group result below is historical.

### Stock-aware selective planning

`--planner selective --candidate-ships 8 --until-hours 240` adds a bounded
portfolio: evaluate a no-action reference, rank jobs by mission utility and
recipient deficit, admit a subset using donor stock after reserving its own net
consumption through the horizon, then construct a feasible nearby-ship plan.
If search budget remains, try the unrestricted priority order too. All candidates
are scored against the **complete original mission set**, so rejecting jobs does
not remove them from the denominator. Keep the highest-quality known-state plan.
The same queue-pop/candidate budget is shared across constructions. Fixed
portfolio evaluation is independent of hybrid's `--search-evaluations` and
`--search-ms`; `--planner-ms` remains the cooperative routing/scheduling limit.

There is a known-state no-action quality floor, not a guarantee to beat the
deadline-order baseline or future-event execution. Conservative donor reserves
can exclude useful jobs that could rely on later production. Ranking adds
`O(M log M + V log V + R)` work and `O(M+R)` storage, plus up to two ordinary
scheduler executions and three simulation evaluations. Numerical roundoff uses
the same tolerance as hybrid incumbent replacement.

[Measured comparison and limitations](docs/experiments/selective-summary.md)
records improved Small/Large quality, a slight Medium regression, and the
Extreme no-action outcome. The UI exposes these tradeoffs rather than assuming
the new method is universally better.

The optimizer needs a C++20 compiler. PowerShell 7 runs the dataset generator and integration scripts. Python is also used by the optional visual bridge; matplotlib is needed only to regenerate figures.

The verified Windows build uses GCC 15.2.0:

```powershell
$env:Path='C:\msys64\ucrt64\bin;'+$env:Path
./tools/Build-And-Test.ps1 -Compiler C:/msys64/ucrt64/bin/g++.exe -BuildDirectory ./build
./build/chronos_nexus.exe --help
./build/chronos_nexus.exe --dataset ./examples/civilization --until-hours 48 --forecast-days 2 --react-to-events --construction-budget 20 --plan-output ./work/plan --report ./work/civilization.csv --summary
```

All **19 test groups passed** in the [final validation](docs/experiments/final-validation.md) on 26 November 2026: fourteen C++ suites, four PowerShell integration suites and the Windows budget-supervisor suite. A source-only copy also rebuilt and passed the integrated civilization smoke test. `-SkipTests` builds only the application. Running without arguments starts a small teaching demonstration; dataset execution is used for evaluation.

A CMake definition is also provided; CMake itself was not installed on the validation laptop:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

The executable is `build/chronos_nexus` for single-configuration generators and usually `build/Release/chronos_nexus.exe` with Visual Studio. Test assertions remain active in Release. CTest adds the four integration scripts when `pwsh` is available. Run the Windows supervisor suite separately with `tests/BudgetTest.ps1 -Compiler g++`.

## Formal problem and assumptions

Let `G(t)=(V(t),E(t))` be a directed dynamic multigraph. Vertices represent planets, colonies or stations. Routes contain distance, time, fuel cost, risk, cargo capacity, reliability and availability. Ships contain location, cargo/fuel capacity, current fuel, speed, availability, reliability, operating cost, capability bits and fleet membership. Locations have population, coordinates, technology, defense, importance and stocks of Food, Water, Energy, Fuel, Medicine, RareMinerals or ConstructionMaterials.

For mission `m`, choose at most one ship `s`, departure `t_m`, approach and loaded paths `P_m`, and the requested cargo `q_m`. For facility `f`, choose binary `y_f`. Constraints are:

- Each accepted job is assigned once. Ship sequencing respects preceding arrival, updated location and fuel.
- Cargo fits ship capacity; cumulative fuel stays within remaining fuel; required capability bits are present.
- Arrival is within deadline. Ship speed divides hours, not fuel or distance.
- Ship reliability multiplied by all approach/loaded route reliabilities meets the mission threshold.
- Loaded cargo reservations on each edge fit its capacity over the entire planning window.
- `sum(cost_f*y_f) <= constructionBudget`. Facilities chosen for an explicit horizon finish by that horizon.
- Real stock is removed at pickup. Only successful arrival adds recipient stock, capped by storage.

Time is in simulation hours, rates in units/day and construction time in integer days. Other quantities use abstract simulation units. Routes are directed; parallel edges have separate IDs. Coordinates and kinds describe locations rather than determining travel weights. A wormhole is a marked route; collapse and pirate blockade are represented as route unavailability, without combat mechanics. Ships are scheduled individually; fleet ID is descriptive. There is no automatic refueling.

Between events, `stock' = stock + (production-consumption)*deltaHours/24`. Unmet consumption is `max(0,-stock')`; overflow waste is `max(0,stock'-capacity)`; stored quantity is clamped to `[0,capacity]`. Consumption is exogenous: mortality alone does not reduce it. Explicit population events scale consumption by new/previous expected population when the previous value is positive. Construction population gains do not automatically introduce demand. Route capacity is a shared planning-window budget, not hourly throughput.

The full problem is decomposed because joint routing, assignment, ordering and development is combinatorial. Facility selection contains 0/1 knapsack; joint fleet scheduling contains resource-constrained job scheduling. Unrestricted ordering has `M!` permutations. Exact subproblem solvers therefore support a bounded heuristic, not a proof of global optimality.

## Architecture and data structures

| Module | Responsibility |
|---|---|
| `model.hpp`, `galaxy.hpp`, `src/galaxy.cpp` | Entities, adjacency lists, ID indexes, route versions and Dijkstra |
| `mission_scheduler.hpp`, `hybrid_planner.hpp` | Feasible assignment, nearby filtering and local search |
| `shortage_missions.hpp`, `resource_response.hpp`, `urgent_replanning.hpp` | Forecasts, commitment-aware supply and urgency repair |
| `development_planner.hpp`, `src/optimization.cpp` | Exact/approximate construction and independent flow allocation |
| `delivery_execution.hpp`, event headers | Inventory/fleet execution and dynamic reaction |
| `civilization_score.hpp`, `uncertainty.hpp`, `plan_export.hpp` | Full score, robustness tests and complete plan export |
| `dataset.hpp`, `src/main.cpp` | Validated input and command-line orchestration |
| `tests`, `examples`, `tools`, `docs/experiments` | Regression checks, demonstrations and reproducibility |

Hash maps index IDs. Dijkstra uses a binary heap; BFS uses a queue; DFS uses an explicit stack. Incoming adjacency and a ship-location index support candidate reduction. Route-to-mission reverse indexes identify affected commitments. An event priority queue orders changes and journey stages. Generation numbers prevent cancelled journey events from executing. Stocks advance lazily at relevant events and the horizon rather than scanning every planet each simulated hour.

## Algorithm design

### Multi-objective routing

An edge has scalar cost

`c(e)=wD*distance+wF*fuel+wT*time+wR*risk+wU*(1-reliability)`.

Weights and terms are nonnegative. Standard weights are `(0.2,1,0.5,2,2)`; Medicine uses `(0.1,0.1,3,3,5)`. Medical transport deliberately favors time/safety, while ordinary cargo gives fuel more weight. These are declared design choices, not calibrated market values. `MissionRouteProfiles` accepts alternative weights through the C++ API. Scalarization handles simultaneous objectives but does not enumerate a Pareto frontier.

```text
distance[source] = 0; push source
while queue nonempty and budget permits:
    pop cheapest entry; discard stale entries
    if destination settled: reconstruct path
    for available outgoing edges with enough residual capacity:
        relax endpoint using nonnegative weighted cost
return no path if unreachable or interrupted
```

Correctness: induct on settled vertices. A cheaper path to the next settled vertex would cross from an earlier settled predecessor and already have relaxed it. Thus Dijkstra finds minimum scalar cost in the filtered graph. This does not guarantee constrained-route completeness: rejecting that route for aggregate fuel/reliability can miss a more expensive feasible alternative. Interrupted searches return no provisional path.

### Greedy scheduling and the modified nearby-ship method

Baseline scheduling orders jobs by earliest deadline, then higher priority. It checks empty approach and loaded routes, availability, capacity, capabilities, fuel, deadline and reliability; chooses the feasible ship with minimum route/operating cost; and updates reservations and ship state. Loaded routes are cached per distinct ship speed within a mission. Insertion sort handles queues of at most 32; merge sort handles larger queues.

The significant modification is `--candidate-ships K`: reverse BFS from the cargo origin finds up to K ships, expanding at most 4,096 locations. Ordinary weighted feasibility checks are applied only to these ships. The location index is updated after acceptance. K=0 is the all-ships baseline; the evaluated reduced method uses K=8.

```text
initialize residual capacities and optional incoming/location indexes
for mission in deadline/priority order:
    candidates = all ships OR up to K found by reverse BFS
    for candidate ship while budget remains:
        reject destroyed/incompatible/undersized ships
        compute approach and loaded routes
        reject fuel/deadline/reliability/capacity violation
        retain least-cost feasible candidate
    accept best and update state, or record unassigned
```

Feasibility follows inductively from checking each assignment against state left by earlier assignments and retained commitments. Exact future donor inventory is checked during execution, so an assigned mission may still fail pickup. Nearby restriction has no approximation ratio: fewest hops need not mean lowest cost, local ships may lack capabilities and the exploration cap can miss a feasible distant ship. Quality and work must both be compared.

### Allocation and shortage prediction

With constant rates, depletion time is `stored/(consumption-production)` days if consumption exceeds production, otherwise infinity. Initial prediction uses `stored+(production-consumption)*horizonDays`. Generated jobs reserve donor stock already on hand and try to arrive before depletion. Their priority/importance multiplies recipient strategic importance by resource importance.

Event response processes pending receipts in arrival order, subtracts unpicked outgoing cargo, and preserves spent/retained capacity. It uses free ships without busy or retained future assignments, creating at most one feasible supplemental shipment per targeted stock response. It is conservative: it does not guarantee coverage of every preventable shortage or optimal preemption.

The independent min-cost-flow allocator builds supply/demand, route-capacity and shortage-penalty arcs. Successive shortest augmenting paths use SPFA because residual reverse arcs have negative cost. Bottleneck augmentation preserves capacity and flow conservation; shortest residual paths maintain minimum cost for the achieved flow under nonnegative original costs, within numerical tolerance. Reverse arcs can undo earlier choices. This library optimizes divisible single-resource flow; it is tested separately and is not the CLI's joint fleet/time driver.

### Infrastructure: dynamic programming and approximation

Facility value is the sum of resource, population, energy, strategic, technology and defense gains. Equal weights are explicit illustrative utility choices, not calibrated equivalence between physical units. `planDevelopment` accepts other weights in C++; the CLI's adaptive planner uses equal weights.

The recurrence is `DP_i[b]=max(DP_(i-1)[b],value_i+DP_(i-1)[b-cost_i])` when affordable. Descending budget updates prevent reuse; take bits reconstruct choices. The invariant that row i contains the best value from the first i items proves exactness for the additive 0/1 model. Zero-cost items are included at most once.

Useful budget is capped by affordable-cost sum. Up to five million item/budget cells, adaptive selection uses exact DP; an exact table estimated above 256 MiB is refused. Larger cases retain free items and take the better of density packing and the best affordable single paid item. The fractional upper bound is at most the affordable density prefix plus the next item. Packing contains that prefix; best single is at least the next item. Their maximum therefore reaches at least half the optimum for nonnegative additive 0/1 knapsack. This guarantee does not apply to total civilization quality.

Buildings start at hour zero and contribute only after completion, following settlement of previous stock evolution. Material expenditure, maintenance, concurrent building limits and discounting are outside the model.

### Hybrid search and meta-optimization

Hybrid search starts with deadline-order greedy, tries a priority/importance seed, then seeded random swaps of the incumbent order. Each proposal passes through the same scheduler and actual deterministic execution. Duplicate permutations are eliminated. Evaluation and attempt budgets are finite; only strict improvement replaces the incumbent.

```text
incumbent = feasible_greedy(deadline_order)
quality = execute_and_score(incumbent, current state, common horizon)
while evaluation/attempt budgets and cooperative time permit:
    order = priority seed or random swap of incumbent order
    skip previously evaluated order
    candidate = feasible_greedy(order)
    if execute_and_score(candidate) > quality: retain candidate
    record incumbent quality
return incumbent
```

Retaining the baseline proves nondecreasing known-state quality, not global optimality or improvement after unseen events. Known construction completions are included. Future route/resource/world events are hidden from candidate evaluation; future mission IDs are only reserved against collisions.

`--planner auto` uses hybrid for at most 200 missions, at most 20,000 routes and positive hybrid time; otherwise greedy, with K=8 below 10,000 missions and K=1 for queues of at least 10,000, unless explicitly overridden. The narrower large-queue policy spreads a finite search budget over more missions; it can miss a feasible alternative ship. Infrastructure separately selects by estimated DP size. This is a rule-based meta-optimization layer, not learned optimization; its thresholds are conservative policies, not universal optima.

### Bounded initial shortage planning

For more than 1,000 planets the CLI builds a reverse adjacency index and considers
up to 16 nearby stocked donors per threatened stock (at most 2,048 reverse-BFS
expansions). A separate shared 200,000-pop / 10,000-donor / two-second cooperative
budget bounds this initial supply search. Forecast values remain complete;
preventive missions can be partial. The report discloses forecast search counters
and stop reason. Smaller inputs retain exhaustive donor consideration. See the
[review](docs/REVIEW.md) for complexity, guarantees and limitations.

## Dynamic execution and repair

Timed changes cover route block/restore/risk, production/consumption, temporary resource unavailability, population, new colonies/routes/missions, ship destruction and mechanical failure. The [civilization example](examples/civilization) combines these with capability restrictions and construction.

Route changes use reverse dependencies to find affected pending jobs, then invalidate later commitments of the same ship because their location/fuel assumptions may depend on the cancelled plan. Started flights are atomic with respect to route changes and keep their booked journey. Unaffected assignments retain their ships, routes, times and capacity. A current stock/fleet snapshot feeds urgency repair, ordered by the earlier of deadline and predicted depletion. Old generations cannot deliver duplicate cargo.

Ship failure aborts its active mission and loses loaded cargo; pending jobs are tried on remaining eligible ships. Started-leg costs remain charged. Mechanical failure keeps the last known endpoint and availability until repair, an explicit abstraction rather than continuous recovery physics. Destruction is irreversible. Restoration alone does not retry every previously failed or initially unassigned job.

New missions are inserted only at release. With `--react-to-events`, population/new-colony/rate changes and resource reopening can trigger preventive supply. Quarantine holds stock aside and stops production/access while demand continues; rate/facility changes are preserved for reopening. Pickups and deliveries cannot use unavailable stock.

Equal-time ordering is: colonies, routes added, population, resource availability, ship changes, released missions, route changes, rate changes, construction, journey stages, responses. Therefore a released job does not assume a same-time arrival has already freed its ship. Snapshot construction and commitment scans still cost `O(V+E+M)` or more: partial repair avoids rebuilding valid decisions, not all global scans.

## Full civilization objective

The default CLI objective is `civilization`; `--objective operational` retains the historical logistics score. Let `b(x,a)=x/(a+x)` and `D=max(1,sum requested cargo)` over initial/generated/released jobs. Define:

- S: final expected survivors divided by population potential, clamped to `[0,1]`. Potential includes initial population, colonies and positive additions. Zero potential gives S=1.
- R: `1-unmetConsumption/totalDemand`, clamped to `[0,1]`; zero demand gives R=1.
- E: `0.5+0.5*g/(1+B+abs(g))`, where B is initial production times horizon and `g=max(0,totalProduction-waste)-B`.
- C: positive technology growth divided by one plus that growth.
- X: new locations divided by `max(1,initial location count)`, clamped to `[0,1]`.
- J: completed mission utility divided by total utility, where utility is `(1+priority)*(1+importance)`; no missions gives J=1.

```text
Q = 30*S + 25*R + 10*E + 10*C + 10*X + 15*J
    - 2*b(transportCost,D) - 2*b(fuelUsed,D) - 2*b(energyConsumed,D)
    - 5*b(waste,D) - 2*b(additiveRisk,1) - 5*failedMissionFraction
CivilizationScore = Q - b(computeMilliseconds,1000) - b(peakResidentBytes,256 MiB)
```

Survival/resource security receive the largest weights because preventing population loss and shortage is primary. Mission completion follows; development terms reward long-term value. Waste/failure penalties exceed individual bounded operating penalties. Normalization prevents arbitrary raw costs from overwhelming every benefit. These are declared design assumptions, not instructor competition coefficients. Security/economy sum abstract units rather than calibrated resource utility; resource importance affects initial supply priorities, not these sums. Discovery is exogenous, so expansion is partly outside planner control.

For unmet Food/Water quantity u at daily consumption c>0, population becomes `P*exp(-0.02*u/c)`. Each full day of unmet life-support demand contributes a 2% continuous mortality hazard; Food and Water exposures compound. This is a synthetic survival model, not biology. Expected population is used for scoring; exported integers are floored. External downward population changes also count as loss.

Hybrid optimizes Q without machine-time noise. Final score penalizes compute cost including uncertainty work if requested. Compare identical horizons and workload options. Historical `planning_score` remains

`100*(0.65*missionUtilityFraction+0.35*deliveredCargoFraction)-20*unmet/D-5*waste/D-2*b(fuel,D)-2*b(transport,D)-2*b(risk,1)`.

It must not be mixed numerically with the full civilization score. Higher full Q can accompany fewer completed missions when survival/security and weighted mission utility trade off against raw completion count.

## Uncertainty

Reliability influences route cost and assignment thresholds. After planning, seeded scenarios independently sample route/ship availability from input reliabilities and route-time multipliers uniformly in `[1,1+maxDelayFraction]`. Outages persist unless an explicit restoration changes availability. Initial assignments stay fixed; downstream starts are delayed to respect sequencing, and late arrivals fail original deadlines. Configured timed repair remains active, but automatic resource responses are disabled in stress testing. Newly added routes are not part of the initial outage sample.

All samples share a horizon at least the requested horizon and maximum original arrival times `(1+delay)`. Mean, worst score and sample standard deviation describe assumed distributions, not calibrated confidence. The planner sees no random future outcome and does not directly optimize expected/worst-case stochastic quality.

```powershell
./build/chronos_nexus.exe --dataset ./datasets/kaggle-openflights --until-hours 240 --planner hybrid --search-evaluations 12 --uncertainty-samples 100 --max-delay-fraction 0.3 --seed 42 --uncertainty-report ./work/stress.csv --summary
```

## Complexity analysis

Let V/E/M/S/F be locations/edges/missions/ships/facilities, B the capped integer budget, K the nearby limit, H hybrid evaluations, A flow augmentations, L stored route entries, N timed/journey events and `R<=7V` stocks. Write `Dg=(V+E)log(V+E)`. Bounds assume expected constant-time hash lookup; adversarial hash collisions add lookup costs.

| Component | Best case or shortcut | Worst-case time | Extra space |
|---|---|---|---|
| BFS/DFS | Reachable component only; isolated source constant | `O(V+E)` | `O(V)` |
| Dijkstra | Source equals destination `O(1)` | `O(Dg)` including duplicate heap entries | `O(V+E)` |
| Kruskal backbone | Empty galaxy constant | `O((V+E) log(V+E))`, including sorted vertex IDs | `O(V+E)` |
| Insertion sort | Ordered queue `O(M)` | `O(M^2)` | `O(1)` |
| Merge sort | `O(M log M)` for nontrivial queues | `O(M log M)` | `O(M)` |
| All-ships greedy | Setup/ordering when no candidate is feasible | `O(Dg+M log M+M*S*Dg)` | `O(V+E+M+S*V+L)` including route cache |
| Nearby greedy | BFS stops after K ships | `O(Dg+M log M+M*(E+K*Dg))` | Baseline plus `O(V+E+S)` indexes |
| Forecast supply | No shortages: `O(V log V+R+S+M)` | `O(V log V+R log R+S+M+R*V*Dg)` donor searches | `O(R+V+E+M)` plus paths |
| Resource response | No shortage/free ship: early exit after scans | Conservatively `O(Dg+V*(S*Dg+L)+M log M)`, including retained-route scans per donor | Snapshot and commitments plus route paths |
| Exact facility DP | Zero useful budget `O(F)` | `O(F*(B+1))` | `O(B)` numbers and `O(F*(B+1))` reconstruction bits |
| Facility approximation | No paid candidates: linear filtering | `O(F log F)` | `O(F)` |
| Min-cost flow solve | Zero flow request `O(1)` after graph construction | `O(A*V*E)` with SPFA | `O(V+E)` |
| Repair k affected jobs | Dependency query can find no affected jobs | Snapshot/scans `O(V log V+E+M+L)` plus `O(k*S*Dg)` | Graph/state copies and affected paths |
| Simulation without replanning | No events: setup and final stock pass | Base `O(V log V+N log N+R+L)` plus stock/metadata scans | `O(V+E+M+S+N+L)` |
| Hybrid | One baseline | H scheduling/execution evaluations plus bounded order attempts | Baseline plus `O(H*M)` duplicate-order storage |
| U uncertainty scenarios | One graph copy/replay per sample | U times graph copy, execution and configured repair | One scenario plus `O(U)` samples |

Population/snapshot operations can advance all relevant stocks; repeated scans add to the base simulation cost. Reverse BFS caps expanded vertices, not outgoing edge scans: a high-degree visited vertex may expose many edges. Exact knapsack is pseudo-polynomial because numeric B can be exponential in its encoding length. Augmentation count A depends on capacities and residual bottlenecks and is not assumed constant.

No distribution over hidden input is specified, so universal average-case bounds for searches, scheduling or SPFA would be unjustified. Structural bounds for sorting/DP are separate from measured medians and seed variation. Difficult cases include disconnected endpoints, exhausted fuel, narrow bottlenecks, infeasible capabilities, many candidate permutations and early search-budget exhaustion. Empirical timings do not prove asymptotic bounds.

## Reduction techniques and computational budgets

The implementation uses per-speed route caching, physical/capability rejection, nearby filtering, duplicate-order elimination, lazy stock evolution, partial repair and adaptive DP/approximation.

`--max-search-nodes` exactly caps initial queue/BFS pops, including stale entries; `--max-candidates` caps initial ship checks. Hybrid shares these budgets across proposals. `--planner-ms` checks time at candidate boundaries and every 256 queue pops. `--search-ms` checks between whole evaluations; `--memory-mb` checks peak resident memory cooperatively. Already completed assignments survive interruption. Loading, construction, simulation and later repair are outside these initial search controls.

For whole-workload enforcement on Windows, `Run-Budgeted.ps1` starts the application suspended, assigns it to a Job Object, then resumes it. Committed-memory limits cover its process tree; a wall-time monitor terminates the job on exhaustion. Child loading, computation and output are included; compilation/supervisor cost is excluded. Polling is at most every 10 ms plus OS scheduling/cleanup overhead, not a real-time guarantee. Committed memory differs from peak resident working set. Windows can report peak job commit slightly above the threshold around denied allocations; successful over-limit allocation is prevented and notifications are best-effort.

```powershell
./tools/Run-Budgeted.ps1 -Executable ./build/chronos_nexus.exe -OutputDirectory ./work/budgeted -Milliseconds 5000 -MemoryMiB 512 -Compiler g++ -Arguments @('--dataset','./datasets/kaggle-openflights','--until-hours','240','--plan-output','./work/budgeted/plan','--summary')
```

Inspect `budget-status.json` first. Success uses the child's plan. Timeout, memory exhaustion, child failure or setup failure uses an explicitly empty fallback with all missions unassigned and `simulation_completed=false`. It never fabricates completed execution or a score. Partial CSVs from a killed child are not final results. Codes: 0 completed, 124 timeout, 125 observed memory limit, 126 child failure, 127 setup failure. A bounded fallback does not guarantee useful quality at arbitrarily small budgets. The mechanism is described in [Microsoft's Job Object documentation](https://learn.microsoft.com/en-us/windows/win32/procthread/job-objects).

## Output and statistics

`--plan-output DIR` writes missions/routes/allocations, final stocks/population/fleet, selected construction, initial forecasts, successful replacements, score components and hybrid convergence. See the [output schema](docs/INPUT_FORMAT.md#output-files). `--report FILE` emits one detailed statistics row; `--summary` reduces console verbosity.

Counters distinguish winning initial-plan work, total hybrid work and later response/repair. `total_candidates` includes greedy/hybrid, response and repair checks. `candidate_solutions_evaluated` is one for greedy or the hybrid evaluation count. `states_explored` counts graph expansions, including revisits across searches, not distinct complete civilization states.

`candidate_reduction_percent=100*max(0,1-winningInitialChecks/(initialMissionCount*shipCount))`; zero possible pairs gives zero. This includes work skipped by budget exhaustion or infeasibility, not just candidate filtering. It does not claim safe pruning of that percentage of factorial schedule space.

Mean replanning time divides response+repair milliseconds by corresponding attempt counts; a route event finding no affected plan still counts as an attempt. `events` counts external world/route/resource events; construction completions are separate. `assigned` counts distinct jobs ever assigned; `unscheduled` counts never-assigned jobs, which can overlap failed event insertion outcomes.

Distance/risk include empty approaches and repeated traversals. Risk is additive exposure, not combined failure probability. Transport cost is flight hours times ship operating cost, excluding waiting. Started legs are charged when they start; failures can waste loaded cargo. Compute time spans load through execution/uncertainty and excludes final export/report formatting; supervisor time covers child lifetime. Peak memory is process-lifetime Windows working set or Linux/macOS RSS; zero means unavailable.

## Experimental evaluation

The [protocol](docs/experiments/final-methodology.md) records equal search limits, machine/runtime metadata, input/source/executable SHA-256 fingerprints and sequential measurement. All 65 planned runs completed: 24 scaling repetitions, 36 Small topology/seed/method cases, three observed-network methods and two paired 100-scenario uncertainty experiments.

| Preset | Locations | Routes | Missions |
|---|---:|---:|---:|
| Small | 100 | 500 | 50 |
| Medium | 1,000 | 10,000 | 500 |
| Large | 10,000 | 100,000 | 5,000 |
| Extreme | 100,000 | 1,000,000 | 50,000 |

Scaling uses ring topology/seed 42, three process runs per method, horizon 240 hours, two million queue/BFS pops and ten thousand candidate checks. Medians include the first run; no warm-up is excluded. OS cache/background load is uncontrolled. The diversity matrix uses ring, random, hub and disconnected graphs, seeds 42/43/44, and all-ships, nearby and hybrid. Independent seeds are not repeated timing of identical input. Disconnected graphs deliberately include structurally unreachable missions.

```powershell
./tools/New-Dataset.ps1 -Size Small -Seed 42 -Topology random -OutputDirectory ./work/small-random
./tools/Run-FinalEvaluation.ps1 -Executable ./build/chronos_nexus.exe -WorkDirectory ./work/final-evaluation -OutputDirectory ./docs/experiments
python ./tools/Plot-FinalEvaluation.py ./docs/experiments
```

| Size | Method | Completed | Full quality Q | Median compute ms | Median peak MiB |
|---|---|---:|---:|---:|---:|
| Small | All ships | 36 / 50 | 60.745 | 18.55 | 4.84 |
| Small | Nearby 8 | 36 / 50 | 60.734 | 14.35 | 4.85 |
| Medium | All ships | 19 / 500 | 53.837 | 1,844.52 | 7.56 |
| Medium | Nearby 8 | 449 / 500 | 64.586 | 255.02 | 8.04 |
| Large | All ships | 0 / 5,000 | 55.496 | 1,361.08 | 32.58 |
| Large | Nearby 8 | 1,142 / 5,000 | 56.351 | 869.53 | 34.02 |
| Extreme | All ships | 0 / 50,000 | 55.460 | 4,140.07 | 280.35 |
| Extreme | Nearby 8 | 1,112 / 50,000 | 53.761 | 3,576.48 | 282.66 |

![Quality, execution time and memory across required sizes](docs/experiments/final-scaling.png)

Nearby filtering strongly improves Medium completion/quality under the same search limits. Its Small quality is slightly lower. Extreme completes only 2.224% of jobs and its Q is below the all-ships empty-plan outcome: extra missions do not necessarily offset costs/failures and survival/resource effects. Zero baseline completion reflects budget starvation, not proof of infeasibility. Both methods can receive substantial Q from existing population/resources even without deliveries, a consequence of the explicit score model. This is a measured tradeoff, not universal superiority.

Across twelve Small topology/seed pairs, hybrid improved known-state Q over its own all-ships baseline in all twelve, at more runtime/search work. Ring/seed 42 rose from Q=60.745 to 62.523 while raw completion fell from 36 to 32: weighted utility and other score terms matter. Strict incumbent replacement explains monotone convergence but does not guarantee improvement beyond tested cases.

![Quality across graph families and seeds](docs/experiments/final-topologies.png)

![Hybrid incumbent convergence](docs/experiments/final-convergence.png)

In 100 paired Small ring uncertainty scenarios with 0–30% delays and horizon 240, mean Q was 55.177 for greedy and 59.774 for hybrid; worst Q was 51.190 and 55.252 respectively. These results concern the stated independent distributions and fixed plans, not calibrated real-world reliability. Full distributions, raw rows, timings and scope are in the [final results](docs/experiments/final-summary.md).

The included [Kaggle OpenFlights scenario](datasets/kaggle-openflights/README.md) has 100 locations and 3,940 observed directed connections. Ten ships, fifty missions, operational weights and resources are synthetic. Import removes invalid/self edges and duplicate directed connections, deterministically selects an induced subgraph, and preserves source/license, original ID mapping and checksums. This supplements the prescribed sizes. The prepared repository copy needs no new Kaggle login. Historical CSVs use the earlier operational score; they are retained as historical evidence and are not numerically interchangeable with full Q.

Regression evidence includes exhaustive small-knapsack oracles, the half-approximation bound, residual flow rerouting, route/fleet constraints, hybrid monotonicity/reproducibility, forecast prevention and incoming-commitment accounting, all event families, invalid metadata/temporal references, quarantine, released mission ID reservation, full score and plan-export consistency. Supervisor tests cover quoting/Unicode, success/failure, timeout, single/aggregate process memory denial, descendant cleanup and stale-status replacement. Tests establish these semantics, not optimality on every unseen input.

## Limitations and conclusion

The decomposition provides at least three fundamentally different meaningful techniques and a documented scheduling modification. Formal guarantees apply locally: scalar shortest paths, additive knapsack/its approximation, conservation checks and nondecreasing known-state hybrid quality. Global civilization optimization remains heuristic.

Limitations include conservative exclusion of committed ships during repair, no refueling, fixed-window capacities, no automatic retry of every failed job, possible missed alternative constrained paths and synthetic utility/survival/uncertainty. Extreme inputs load and execute but remain poorly served under tight budgets. Hidden evaluation formats and official scoring coefficients require adaptation if later supplied; compatibility with an unspecified grader is not claimed.

The results support reducing expensive candidate search under resource limits while measuring quality loss as well as gain. Future improvements can add multi-label constrained routing, insertion into busy-ship schedules, calibrated utility and stochastic optimization without changing the validated input/execution contract.

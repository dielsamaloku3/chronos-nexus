# Chronos Nexus

Project for **Dizajni dhe Analiza e Algoritmeve**. The program models interstellar logistics with graph routing, mission scheduling, inventory execution, and repeatable CSV experiments.

## Course-aligned algorithm plan

The main runnable demonstration uses algorithms that directly serve the galaxy requirements:

- **BFS:** finds planets reachable in the fewest route hops and checks the reachable region.
- **DFS:** explores the directed network and helps identify locations cut off from a starting colony.
- **Dijkstra:** chooses an operational route using configurable distance, fuel, time, risk, and reliability weights.
- **Kruskal:** proposes a low-distance infrastructure backbone. For this construction estimate only, candidate routes are treated as undirected; spacecraft travel still follows directed routes.
- **Insertion sort and merge sort:** order urgent missions by deadline, with priority as a tie-breaker. The scheduler uses insertion sort for up to 32 missions and merge sort for larger queues. This threshold is a configurable starting assumption, not a measured optimum.
- **Greedy mission scheduling:** handles missions in earliest-deadline order and picks a feasible spacecraft with the lowest weighted travel and operating cost.
- **Greedy resource dispatch:** serves higher-strategic-importance shortages first, then chooses the cheapest available donor route that still has capacity.
- **Dynamic programming / 0/1 knapsack:** chooses infrastructure by estimated impact under a construction budget.
- **Incremental event handling:** route plans remember route versions; a route event returns only the missions whose plans used that route.

The course materials also include string matching, numerical algorithms, and parallel algorithms. They are not part of the main system because the current civilization-planning requirements do not need them. A separate minimum-cost-flow prototype remains in `optimization.cpp`, and the standalone greedy resource dispatcher remains available. The runnable demo uses forecast-generated supply missions with spacecraft scheduling.

## Data structures

- A directed **adjacency list** stores outgoing routes from each planet.
- Hash maps index planets and routes by ID.
- A queue supports BFS; a vector used as a stack supports DFS without risking deep recursive calls.
- A priority queue supports Dijkstra's next-lowest-cost selection.
- Vectors hold missions, facilities, and route candidates.
- A disjoint-set structure prevents cycles while Kruskal builds the infrastructure backbone.
- Route-to-mission reverse indexes support targeted invalidation after events.

## Objective and assumptions

Route cost is a mission profile's weighted sum:

`routeCost = wD*distance + wF*fuel + wT*time + wR*risk + wU*(1-reliability)`

All weights and edge costs must be nonnegative for Dijkstra. Medical missions use a time- and reliability-heavy profile; other cargo uses a balanced profile.

The scheduler uses earliest deadline first, then higher priority for ties. It checks spacecraft capacity, fuel, availability, route capacity, deadline, and combined route/spacecraft reliability. It is a heuristic and can miss a globally better schedule. Route capacity is treated as a shared planning-window budget, which is a simplifying assumption.

Resource forecasts use:

`projectedStock = currentStock + (dailyProduction - dailyConsumption) * horizonDays`

The allocator keeps an additional horizon of expected consumption in reserve. It records shortages with a penalty. Greedy allocation is practical but does not guarantee globally minimum total cost.

Facility value is the weighted sum of resource, population, energy, and strategic impacts. The exact weights must be justified in the final report.

## Complexity analysis

Let `V` be planets, `E` routes, `M` missions, `S` spacecraft, `F` facilities, and `B` the integer construction budget.

| Algorithm | Time | Extra space | Notes |
|---|---:|---:|---|
| BFS / DFS | `O(V + E)` | `O(V)` | Traverses currently available directed routes |
| Dijkstra | `O((V + E) log V)` typical with a binary heap | `O(V + E)` | Uses nonnegative weighted route cost |
| Kruskal | `O(E log E)` | `O(V + E)` | Sorting dominates; gives a backbone only if the undirected candidate graph is connected |
| Insertion sort | Best `O(M)`, worst `O(M^2)` | `O(1)` | Stable; used on small urgent queues |
| Merge sort | `O(M log M)` | `O(M)` | Stable; used on larger queues |
| Greedy mission schedule | `O(M*S*(V + E) log V)` typical | `O(V + E + M + S*V)` | Approach searches per ship; delivery searches reused per distinct speed within a mission; heuristic quality is not guaranteed |
| Greedy resource dispatch | Data-dependent; repeated donor-to-demand Dijkstra searches | `O(V + E + D + S)` | `D` demands and `S` supply entries; candidate-route counter reports actual checks |
| Facility knapsack DP | `O(F*B)` | `O(F*B)` | Exact for the 0/1 model and integer budget |
| Event invalidation | `O(k)` average | `O(M + E)` | `k` planned missions use the changed route |

The table gives theoretical bounds, not benchmark measurements. Measured initial results are recorded under docs/experiments. Peak memory is now measured; bounded-search evaluation covers all four prescribed sizes. See the evaluation section below.

## Build and run

Requires C++20 and CMake 3.20 or newer.

```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\chronos_nexus.exe
```

The executable demonstrates graph traversal, route selection, resource forecasts and forecast-driven missions, facility selection, mission scheduling, route-event invalidation, and search counters on a small sample galaxy.

## Current limitations

- The built-in demo is small. Separate bounded-search experiments include Large and Extreme; these are not unrestricted optimum solutions.
- The mission and resource allocators are heuristics, not global optimizers.
- Forecast-driven and manual missions share the scheduler's cargo capacity for the planning window. The standalone allocator remains available for comparison.
- The scoring weights need calibration and justification.
- Timed route block/restore/risk and resource changes execute from CSV. Other dynamic event types remain pending.
- Peak memory and an operational planning score are measured; the complete civilization score remains pending.

## Project requirements still to complete

- Broaden repeated experiments beyond the current synthetic topology and seed.
- Full event suite and simulation-time replanning.
- Correctness arguments and detailed best/average/worst-case analysis for each component.
- Experimental comparison of insertion sort vs merge sort and greedy choices on repeatable datasets.
- Full score model, operational statistics, charts/tables, and final conclusions.
- Expand input schema, instructions, and test coverage for the remaining components.

## Forecast-driven supply missions

The demo predicts a food shortage at Haven after 24 simulation hours and generates a delivery from available donor stock. It proposes one delivery per threatened stock in a planning pass. The scheduler checks generated and manual missions together and reserves cargo on the loaded part of each route. A blocked edge triggers replanning for dependent missions and subsequent assignments of their spacecraft. The demo replans before departure and retains route capacity reservations for unaffected assignments. It conservatively excludes spacecraft with retained assignments from this replanning pass.

## Generate benchmark input

From the project directory in PowerShell 7, run:

```powershell
.\tools\New-Dataset.ps1 -Size Small -Seed 42
```

The presets are Small (100 planets, 500 routes, 50 missions), Medium (1,000 / 10,000 / 500), Large (10,000 / 100,000 / 5,000), and Extreme (100,000 / 1,000,000 / 50,000). Each writes four CSV files under datasets/<Size> by default. Pass -OutputDirectory to choose a different location. Route topology includes a directed ring so all planets are reachable. With the same PowerShell runtime and seed, the generated inputs can be reused for repeatable comparisons. The executable accepts these files through --dataset DIRECTORY. Bounded-search benchmarks cover all four sizes. Facilities and dynamic events remain separate fixtures rather than generated random events.

## Run CSV datasets

Generate the Small dataset, then pass its directory to the executable:

```powershell
.\tools\New-Dataset.ps1 -Size Small -Seed 42
.\build\Release\chronos_nexus.exe --dataset .\datasets\Small
```

The directory must contain planets.csv, routes.csv, spacecraft.csv, and missions.csv
with the exact headers produced by the generator. UTF-8 BOM, CRLF/LF endings,
quoted single-line fields, escaped quotes, and blank lines are supported.
Numeric values must be finite and nonnegative. IDs must be unsigned integers.
Duplicate IDs, unknown locations, invalid probabilities, excess stock and fuel,
and malformed rows produce a file/line error and a nonzero exit status.
CSV fields containing embedded newlines are outside this input format.

The dataset entry point schedules the supplied missions and prints assignments,
unscheduled IDs, load and scheduling milliseconds, explored nodes, and candidate
counts. Total compute time excludes printing. It currently measures a single
scheduling pass. Forecast mission generation and dynamic event simulation are
demonstrated by running the executable without arguments.

A local Small run with seed 42 assigned 42 of 50 missions with 100 planets,
500 routes, and 10 spacecraft, checking 500 candidates. Timing depends on the
machine and should be measured over repeated runs for the final report.

## Forecast-driven dataset planning

To generate supply missions for shortages projected over five days:

```powershell
.\build\Release\chronos_nexus.exe --dataset .\datasets\Small --forecast-days 5
```

Omitting --forecast-days schedules only input missions. The additional option
reports threatened resource stocks and generated supply missions, with separate
forecast and scheduling timings. Generated missions compete with input missions
in the same scheduler. They are proposals; assignment does not establish delivery
or prevention of a shortage. The current heuristic proposes at most one shipment
per threatened stock and reserves donor stock conservatively across proposals.
It does not yet account for incoming deliveries when predicting shortages.
Forecast routing work is included in forecast time; the printed node/candidate
counters currently cover scheduling only.

The Small seed-42 run with this option generated seven supply missions.
It scheduled 45 of 57 total missions and left 12 unscheduled. This is a single
planning pass rather than a completed simulation.

Run the focused end-to-end checks with PowerShell 7:

```powershell
.\tests\Test-Forecast.ps1 -Executable .\build\Release\chronos_nexus.exe
```

The checks verify automatic creation of a 100-unit delivery arriving in 11 hours,
baseline execution with no generated missions, and rejection of negative horizons.

## Inventory execution

Dataset runs now execute the fixed schedule against a separate inventory snapshot.
Stock evolves continuously at constant net production minus consumption rates.
Cargo is removed at pickup, after the empty approach journey, and added at arrival.
Insufficient source stock fails pickup without creating cargo. Destination overflow
is counted as waste; partial or late deliveries are counted as failed missions,
while their accepted resource amount is still reported. Unknown destination
resource storage rejects the cargo as waste. Unscheduled missions are reported
separately. The input galaxy remains available for comparisons.

Equal-time events use assignment order, with each mission's pickup preceding its
arrival. This deterministic convention can affect same-time transfer chains.
By default execution ends at the latest scheduled arrival or resource event. An explicit --until-hours horizon also evolves stocks when no missions are assigned. Unmet consumption measures accumulated units that
could not be consumed. It does not estimate population survival.

This is inventory execution of a fixed plan. Mid-flight route failures, feedback into replanning, and stochastic execution remain
pending. In particular, the scheduler can propose cargo without sufficient stock;
execution now exposes such proposals as failed pickups.

Execution now advances only stocks touched by pickup, arrival, or a resource event, then advances every stock once to the final horizon. See the resource-event complexity bound below.

Inventory tests cover normal transfer and stock conservation, insufficient donor
stock, storage overflow, late arrival with unmet consumption, and duplicate
assignment rejection. Run them through CTest after building:

```powershell
ctest --test-dir build -C Release --output-on-failure
```

## Spacecraft execution

Dataset execution passes the initial fleet into the inventory simulator. Departure
checks actual location, availability, cargo capacity, route availability, and enough
fuel for both approach and delivery. The ship is busy until arrival or failed
pickup. Fuel is debited at the start of each leg. Position updates at pickup and
delivery; a failed pickup leaves the ship at the origin with only approach fuel
spent. Subsequent assignments check that resulting position and fuel again.

Route continuity, cargo route suffix, and arrival time are validated against the
graph. Travel hours use baseline route duration divided by ship speed. Mid-flight position and random failures remain future work.

Equal-time events follow assignment order, then departure, pickup, and arrival
within each assignment. The scheduler emits each ship's assignments in execution
order, allowing arrival and the next departure at the same time, including
zero-duration journeys. External callers must preserve that ordering. Conflicting
assignments are rejected at execution through the busy-ship check.

The optional fleet argument preserves the inventory-only calling interface.
Returned results include final spacecraft states, actual fuel spent, and reasons
for departure and pickup failures. Each run starts from its supplied snapshots.

Fleet tests cover consecutive missions with reversed mission IDs, exact-time
handoff, insufficient fuel, overlapping assignments, a downstream mission after
failed pickup, and fuel/location after an empty approach and failed pickup.
## Speed-aware planning

Spacecraft speed is a positive dimensionless multiplier. A route taking two
baseline hours takes one hour at speed 2. The scheduler scales the time weight
during path search, checks deadlines with actual travel duration, and charges
hourly operating cost using that duration. Execution uses the same conversion
for pickup and arrival. Fuel cost remains the per-route cost from the dataset.
Forecast proposals use the fastest valid ship as an optimistic reachability
bound; the scheduler still validates the specific ship and its approach.

Tests verify a speed-2 ship meeting a deadline that a speed-1 ship misses,
execution agreement, constant route fuel cost, and rejection of zero speed.

## Shortage-aware bounded repair

The route-event demo now orders affected missions by the earlier of their
deadline and the destination's predicted stock depletion time. Ties use higher
priority then lower mission ID. The scheduler preserves this order and enforces
its normal route, cargo, fuel, reliability, and deadline constraints. A configurable
mission-count budget caps the selected prefix. The demo uses 32. Deferred missions
are reported separately and their invalid plans remain removed from the index.

This bounds assignment candidate checks by B*S for B selected missions and S
ships. It does not provide a wall-clock or memory bound. Ranking K affected
missions costs O(K log K), with O(K) extra storage. Routing still dominates the
scheduler cost. Existing demo dependency propagation and reservations remain in
use; ships with retained assignments are conservatively excluded from repair.

The controlled test compares earliest-deadline scheduling with shortage-aware
repair: one colony exhausts food in 3 hours and another in 20 hours, while their
mission deadlines have the reverse order. With one mission allowed, repair
selects the colony facing the earlier shortage. Tests also cover zero budget
and retained cargo capacity.

This is the initial modified heuristic contribution. It has no global optimality
guarantee. Incoming deliveries are not included in its depletion estimate.
Ranking can defer valuable missions and conservative ship exclusion can lose
feasible opportunities. General dynamic simulation, strict runtime budgets,
resource-reservation dependency propagation, and larger comparative experiments
remain pending. The controlled test alone does not establish broad superiority
or uniqueness.
## Timed resource events

An optional events.csv in the dataset directory introduces production and
consumption changes during execution. Existing four-file datasets still run.
The supported schema and example are:

```csv
time_hours,type,planet,resource,value
12,scale_production,1,Food,0.4
24,set_consumption,1,Food,180
```

The first event reduces current production by 60 percent at hour 12. The second
sets consumption to 180 units/day at hour 24. set_production sets an absolute
daily production rate. Values and timestamps must be finite and nonnegative.
Targets must have a defined resource stock. CSV errors include file and row.

Events execute chronologically. Equal-time resource changes follow CSV order,
before spacecraft events at that time. Old production and consumption apply up
to the event; new rates apply afterward. The simulation ends at the latest
mission arrival or resource event, including when no missions are assigned.
The output reports events handled. Source data remains a reusable snapshot.

These events update inventory execution. Optional --react-to-events enables targeted supplemental supply planning after changed rates. Replacement of existing invalid commitments remains pending. Forecasts currently use the
initial stock snapshot, without future event knowledge. Mid-flight spacecraft
failures and route events in this CSV are also pending.

For A assignments, E resource events, and R stocks, the current implementation
uses expected O((A+E) log(A+E) + A+E+R+M+S+L) time and
O(A+E+R+M+S) extra memory, including M missions, S ships, and L route edges visited during setup. Hash-map operations use expected constant time. Each touched stock is updated lazily with its own timestamp.

The resource event regression checks the 60-percent production decrease,
subsequent shortage, out-of-order input, unknown target rejection, and immutable
initial state. Small CSV integration with two events was also executed.

## Complete dataset execution and reports

Optional resources.csv adds or replaces individual resource stocks after planets.csv
has loaded. A Food row overrides that planet's initial Food stock. Each
planet/resource pair may appear only once in resources.csv.

```csv
planet,resource,stored,capacity,production_per_day,consumption_per_day
1,Medicine,50,100,0,0
2,Medicine,0,100,0,0
```

Food, Water, Energy, Fuel, Medicine, RareMinerals and ConstructionMaterials use
the same validation and execution logic. Events may reference these stocks.

```powershell
.\build\chronos_nexus.exe --dataset .\datasets\Small --forecast-days 5 --until-hours 240 --summary --report results.csv
```

--until-hours extends the run to a common end time for comparisons. It must be
at least the latest scheduled arrival and resource event; partial journeys are
currently rejected. Without it, the old last-event horizon is preserved.
--summary suppresses per-mission and per-ship output. --report writes a numeric CSV
with quality measures, event counts, stock updates, route counters and measured
stage times. Missing parent directories and write errors are reported.
Population survival, peak memory and a complete civilization score remain pending.

Delivery routes are cached per exact ship speed while evaluating one mission.
Endpoints, cargo, weights and residual capacities are fixed during that evaluation.
The cache is discarded between missions, preventing reuse after capacity changes.
Distinct speeds retain separate routes. --no-route-cache supplies a baseline for
comparison. Route-node counters count actual searches; route_cache_hits records
avoided delivery searches. The cache holds at most S paths of at most V vertices,
so its worst-case additional memory is O(S*V).

## Build and repeatable checks with GCC

PowerShell 7 and an available C++20 GCC toolchain can run the build and all checks:

```powershell
.\tools\Build-And-Test.ps1 -Compiler g++
.\tools\Measure-Runs.ps1 -Executable .\build\chronos_nexus.exe -Dataset .\datasets\Small -Runs 3 -ForecastDays 5 -UntilHours 240 -OutputDirectory .\results\small
```

The script builds the application, six C++ test executables and runs two CLI
integration checks. CMake/CTest registration is also provided. The GCC script was
executed during the 19 November work session; CMake itself was unavailable there.
The benchmark script saves each run and an aggregate CSV. Add -NoRouteCache for
the cache baseline. Dataset generation seeds and a common simulation horizon
must match across comparisons.

The independent dense-reference test uses 100 stocks and 100 events, advances
all stocks at every event, and compares final stocks, shortage and waste against
lazy advancement. The optimized version performs 199 updates against 10,100
dense stock visits while matching values within 1e-8. This is a controlled test,
not a universal speedup claim.

Example optional files are in examples/resources.csv and examples/events.csv; copy them into a generated dataset directory to try them.
## Resource-event response during execution

```powershell
.\build\chronos_nexus.exe --dataset .\examples\reactive-supply --until-hours 60 --react-to-events --summary --report reactive.csv
```

--react-to-events requires --until-hours and a fleet. After the rate changes and
same-time mission events have executed, the response planner forecasts the
affected planet/resource from the current simulation snapshot. Its default
lookahead is five days, clipped to the simulation horizon. --forecast-days also
sets this lookahead when specified. Future event data is not passed to the
planner.

Pending scheduled receipts are processed in arrival order, with storage caps and
the first predicted depletion time. Cargo not yet picked up reserves donor
stock. Ships with active or future assignments are excluded from supplemental
planning. Current location, fuel, availability and route-window reservations
are checked by the existing scheduler. Completed cargo retains its capacity use
under the shared planning-window model; failed pickups release it.

One feasible supplemental mission at most is inserted per resource response.
It receives an unused mission ID, and its departure, pickup and arrival enter
the same chronological event queue. The queue stores assignment values so
inserting later plans does not invalidate existing assignments. Repeated events
account for pending receipts, preventing the duplicate delivery in the example.
Existing committed plans are retained. The result includes new missions,
assignments, response time, candidates and explored nodes.

The example has balanced production and consumption until hour 12. Production
then stops. A response delivers 24 units at hour 14, preventing the 24-unit
shortage that the fixed plan incurs by hour 60. A second event at hour 13
does not create another shipment. Unit tests also cover existing inbound cargo,
future ship commitments, consumed route capacity and missing simulation horizon.

This phase provides targeted resource-event response, not full dynamic repair
for every event type. Existing invalid future commitments are not cancelled or
rescheduled here. Ships already committed cannot be inserted into new schedules.
The planner reserves stock conservatively and relies on scheduled incoming
deliveries that may subsequently fail. It attempts prevention before depletion;
already-empty stocks and partial/multiple shipments require further work.
There is no hard execution-time budget yet.

For each response the initial implementation synchronizes the affected resource
across possible donors, scans commitments and considers donors with free ships.
It can run O(V*S) route searches per event; graph searches dominate this cost.
A planning graph copy is created once per reactive run. The baseline mode
continues to perform only the fixed scheduled work.

CSV report generated_missions and assigned include supplemental missions when
enabled. response_missions identifies the supplemental subset. Completed and
failed counts cover actual execution of both initial and supplemental plans.
The execution timing includes response planning; response_ms exposes that
subset, so it must not be added again to total_ms.
## Budgeted construction during simulation

```powershell
.\build\chronos_nexus.exe --dataset .\examples\construction --until-hours 48 --construction-budget 20 --summary --report construction.csv
```

Optional `facilities.csv` columns are
`id,planet,type,cost,construction_days,resource,production_gain,population_gain,energy_gain,strategic_gain`.
Costs and construction days are nonnegative integers. Construction starts at hour
zero; only candidates completing by an explicit simulation horizon are eligible.
Without `--construction-budget`, no facilities are selected. Exact 0/1 knapsack
maximizes the weighted sum of impacts within the budget. Default weights are one;
these illustrative weights do not establish a calibrated civilization utility.
The dynamic program is pseudo-polynomial in the integer budget and is unsuitable
for arbitrarily large budgets without further optimization.

At completion, production_gain adds units per day to the selected resource;
energy_gain adds Energy units per day. Both require existing stock definitions.
Population and strategic gains update the simulation result. Stocks advance to
the completion time before production changes, so no benefit is retroactive.
Resource-change events at the same timestamp precede construction; construction
precedes mission processing. Population growth does not automatically change
consumption rates. Construction material costs, concurrent building limits,
maintenance, and discounting of future benefit are not yet modeled.

The example's 10 units of food last 24 hours. With budget zero, demand unmet by
hour 48 is 10 units. Budget 20 selects a farm completing at hour 24, then producing
20 units/day; demand unmet is zero and final food stock is 10. The more expensive
farm cannot fit the budget; the cheaper slow farm completes beyond the horizon
and is excluded. Reports include selected/completed facility counts, committed
construction cost and planning time. These are deterministic scenario checks,
not evidence of general optimality of the full civilization plan.

## Executed transport statistics

The dataset CLI and CSV report now expose distance_travelled, flight_hours,
transportation_cost and accumulated_risk. Distance and risk are sums over each
traversed edge, including empty repositioning. Repeated traversals count again.
Risk is an additive exposure measure, not a combined failure probability.
Transportation cost is flight hours times the ship's operating cost per hour;
fuel is reported separately because no currency price per fuel unit is defined.
Waiting time is excluded. Speed changes hours and operating cost, not distance.

Execution charges each leg when that leg starts. The deterministic simulator
finishes all started legs and rejects horizons truncating assignments; it does
not yet model mid-flight destruction. A rejected departure contributes zero;
a failed pickup contributes only the completed empty approach. Inventory-only
API calls without a fleet do not infer travel metrics. Fleet regression tests
check successful travel, rejected departures, failed pickup and speed changes.
These metrics do not yet constitute the full required CivilizationScore or
population-survival model.

## Kaggle network integration

A reproducible OpenFlights route-network scenario from Kaggle is included in
[datasets/kaggle-openflights](datasets/kaggle-openflights/README.md), with source,
license, transformation rules and original airport mapping. Run it with
`--dataset ./datasets/kaggle-openflights --until-hours 240 --summary`.
It contains 100 locations, 3,940 observed directed connections, 10 simulated ships
and 50 simulated missions. All operational weights/resources are fictional.
The import script cleans invalid endpoints and parallel duplicates, records a
checksum and deterministically selects the subgraph. The import regression test
covers cleaning, repeatability and compatibility with the C++ application.
This supplements rather than replaces the prescribed benchmark sizes.

## Hybrid planning, algorithm selection and bounded search

Dataset options:

```powershell
.\build\chronos_nexus.exe --dataset .\datasets\kaggle-openflights --until-hours 240 --planner hybrid --search-evaluations 24 --search-ms 1000 --seed 42 --summary
.\build\chronos_nexus.exe --dataset .\datasets\kaggle-openflights --until-hours 240 --planner auto --max-search-nodes 100000 --max-candidates 5000 --planner-ms 1000 --memory-mb 256 --summary
```

`greedy` remains the default. `hybrid` builds an earliest-deadline greedy plan,
tries descending priority/importance, then seeded swaps of the incumbent order.
Every proposal passes through the fleet/capacity/deadline scheduler and is scored
by inventory execution. Duplicate permutations are eliminated. Only strict score
improvements replace the incumbent. Future resource/route events are not exposed
to this search. Known construction completions are included. All candidates use
the same explicit horizon; mission deadlines are capped at that horizon.

`auto` uses hybrid only with at most 200 missions, 20,000 routes and positive
search time; otherwise it uses greedy. These thresholds are conservative policy
choices, not learned or empirically optimal cutoffs. Infrastructure independently
uses exact knapsack at up to 5 million DP cells and a density heuristic otherwise.
The heuristic retains free facilities and chooses the better of density packing
and the best single affordable paid facility. It has a 1/2 approximation bound
for the additive nonnegative facility objective, not for the whole civilization.

Pseudocode:

```
incumbent = feasible_greedy(deadline_order)
score = execute_and_evaluate(incumbent, current_state, common_horizon)
while evaluation budget remains and cooperative time permits:
    order = priority_seed_or_swap(incumbent_order)
    if order already evaluated: skip
    candidate = feasible_greedy(order)
    if execute_and_evaluate(candidate) > score:
        incumbent = candidate
return incumbent
```

The evaluation count includes the baseline and is limited to 1..1000 in the CLI.
`--search-ms` is checked between full candidate evaluations, so one evaluation
may exceed it. `--max-search-nodes` strictly caps priority-queue pops, including
stale entries, across initial planning. `--max-candidates` strictly caps ship
candidate checks. `--planner-ms` checks time at candidate boundaries and every
256 queue pops. Interrupted Dijkstra returns no path, never a provisional path.
Previously completed assignments survive budget exhaustion. Unscheduled jobs are
reported. `--memory-mb` checks process peak resident memory at those boundaries;
it is a stop threshold, not an allocator/OS-enforced hard ceiling. Loading,
construction, execution and later event repairs are outside the initial search
budget. Therefore requirement 18 is only partially met: end-to-end hard time and
memory enforcement remains outstanding.

Peak memory is process-lifetime peak working set on Windows and peak RSS on
Linux/macOS; zero means unavailable. CSV fields separate winning-plan node counts
from total hybrid search work. Budget queue pops differ from expanded graph nodes.
Convergence scores are retained by the C++ API. Duplicate orders count rejected
orders, not a claimed percentage reduction of the complete factorial search space.

## Explicit operational score

Let `D` be requested cargo (use `max(1,D)` for resource-penalty normalization),
`C` the fraction of mission utility completed successfully, and `L` the delivered
cargo fraction, capped to [0,1]. Mission utility is `(1+priority)*(1+importance)`.
Let `U` be unmet consumption, `W` wasted resources, `F` consumed fuel, `T` operating
transport cost and `R` additive route-risk exposure. The implemented score is:

```
Q = 100*(0.65*C + 0.35*L)
    - 20*U/max(1,D) - 5*W/max(1,D)
    - 2*F/(max(1,D)+F) - 2*T/(max(1,D)+T) - 2*R/(1+R)
```

Completion receives the largest weight because feasible on-time missions are the
primary operational output; delivery rewards useful partial cargo. Shortage has
a higher penalty than waste. Bounded operating penalties keep raw currency/fuel
magnitudes from overwhelming completion. These are explicit design assumptions,
not instructor-supplied coefficients; sensitivity/calibration remains needed.
Negative scores are valid. The score does NOT yet represent population survival,
scientific progress, economic growth or territorial expansion; it is reported as
`planning_score`, not a falsely complete CivilizationScore. Future events may
reverse a predicted improvement; only the known-state evaluation is monotonic.

## Timed route events and partial repair

Optional `route-events.csv` has header `time_hours,type,route,value`, with `block`,
`restore`, or `risk` types. Value is a probability in [0,1], used only for risk.
See `examples/route-repair`. An explicit execution horizon is required.

The reverse route-to-mission index finds affected pending assignments. Future
assignments of the same ship from its first invalidated departure onward are
invalidated too, because their location/fuel assumptions may depend on that plan.
The affected missions are rescheduled with the shortage-urgency heuristic and
current stock/fleet state. Capacity reservations of retained and already-used
cargo routes are kept; cancelled plans release their reservations. Queue entries
carry generation numbers, so cancelled departure/arrival events are ignored.
Unaffected commitments retain their assignment times and routes.

At the same timestamp, network changes run before resource changes, construction
and mission stages. A flight already started is atomic and completes its booked
journey even if an edge becomes blocked during flight. Busy ships and ships with
unaffected future commitments are excluded from repair. Infeasible repairs are
marked failed; route restoration does not automatically retry previously failed
or initially unassigned missions. Population/new-colony events and real-time
ship destruction still need integration. Graph/stock snapshots and commitment
scans are O(V+E+M), so targeted repair does not mean constant-time processing.

## Uncertainty experiments

```powershell
.\build\chronos_nexus.exe --dataset .\datasets\kaggle-openflights --until-hours 240 --planner hybrid --uncertainty-samples 20 --max-delay-fraction 0.5 --seed 42 --uncertainty-report uncertainty.csv --summary
```

After planning, seeded scenarios independently sample each route's availability
from its reliability, each ship's operational status from ship reliability, and
route travel-time multipliers uniformly in [1,1+delay]. Outages persist for a
scenario. The initial assignments remain fixed; downstream departures are delayed
to respect ship availability. Timed route repair, if configured, remains active;
automatic resource-response missions are excluded from this stress-test policy.
Late arrivals fail their original deadlines. Reliability zero always fails and
one always succeeds. Risk is a separate cost, not an extra failure probability.

All samples share an evaluation horizon at least as long as the input horizon
and the maximum original arrival times `(1+delay)`. The reported common horizon
must be used when comparing scores; it may differ from the nominal run's horizon.
Samples report completed/failed jobs, deliveries, shortage and score; mean, worst
score and sample standard deviation are reported separately. These assumed
independent distributions are experimental models, not calibrated probabilities.
The test does not yet optimize expected score or model a mid-flight ship loss.

## Correctness, difficulty and complexity of the extensions

* Dijkstra: nonnegative scalar edge costs imply a settled node has minimum cost.
  Induct on settled vertices: a cheaper unsettled path would cross an edge from
  an earlier settled predecessor and already have relaxed the node. This proves
  scalar shortest-path optimality, not Pareto optimality. Rejecting a shortest
  route for fuel/reliability can miss a different feasible route.
* Exact knapsack: after item i, DP[b] is the maximum additive value of a subset
  of the first i items costing at most b. Descending budgets prevent reuse of
  an item; reconstruction records the chosen row decision. Free items are used
  at most once. The adaptive density method compares its packing with the best
  single item; the fractional upper bound is at most their sum, proving the
  1/2 bound (free items add equally to both sides).
* Hybrid search: the baseline is retained, and a replacement requires a strict
  score increase under the same deterministic execution model. Induction proves
  nondecreasing incumbent score. Feasibility comes from reconstructing candidates
  through the checked scheduler. This is not a global-optimality guarantee.
* Event generations: only the current generation for a mission can execute;
  cancellation removes its current journey/index entry before replacements are
  inserted. This prevents stale events from delivering duplicated cargo.
* NP-hard components: budgeted facility selection contains 0/1 knapsack; joint
  fleet scheduling/routing includes combinatorial assignment and ordering.
  Exhaustive ordering has M! possibilities. Heuristic search therefore limits
  evaluation count and retains an incumbent rather than promising exact results.

For a binary heap Dijkstra is O((V+E) log(V+E)) worst-case time with O(V+E) working
space including duplicate heap entries; the source-equals-target case is O(1).
One greedy plan is O(E + M log M + M*S*(V+E)*log(V+E)) in the worst case, plus
stored route output. K hybrid evaluations multiply planning/execution work by K;
duplicate-order storage uses O(K*M), and swap attempts are bounded as well.
Exact knapsack takes O(F*B) time, O(B) numeric cells and O(F*B) reconstruction bits;
the useful budget is capped by total affordable cost and an exact table above
256 MiB is rejected. Adaptive fallback is O(F log F) time and O(F) space.
One uncertainty sample copies the graph and executes the fixed plan: O(V+E)
copy plus event-queue/route-validation work. Samples run sequentially.
No input distribution is specified, so there is no justified general average-case
bound; measured runtimes are empirical and must not be labeled theoretical bounds.

Tests include 100 small knapsack instances checked against exhaustive enumeration,
the approximation lower bound, residual min-cost-flow rerouting, hybrid strict
improvement and reproducibility, budget interruption, route repair/cascades,
stale-event rejection, deterministic uncertainty and zero/one reliability cases.

## Nearby-ship search reduction

`--candidate-ships K` (zero means all ships) builds incoming adjacency and a
ship-location index. For each mission it searches backwards from the cargo origin
by BFS, collecting up to K nearby ships and expanding at most 4,096 locations.
It then runs the ordinary weighted-route feasibility checks on just those ships.
Ship locations are updated in the index after every accepted assignment. Reverse
BFS work is included in graph-node/queue-pop budgets. Directed connectivity is
preserved; this is not a straight-line or ID-distance approximation. `auto` selects
K=8 on larger cases unless the caller explicitly supplies `--candidate-ships`.

This is a significant modification of the baseline all-ships greedy method.
It reduces candidates from S per mission to at most K, paying O(V+E+S) index space
and bounded reverse exploration. It is heuristic: fewest hops does not imply
lowest weighted cost, and nearby ships may lack capacity/fuel/availability while
a farther ship is feasible. Exhausting the 4,096-node neighborhood can leave a
mission unassigned. There is no approximation ratio for the scheduling objective.
The benchmark therefore reports both quality and computation under identical
search budgets; lower runtime alone is not treated as success.

## Formal decomposition

Choose binary mission assignments x[m,s], departure times t[m], directed paths
P[m], cargo amounts q[m] and binary facility decisions y[f]. Each accepted mission
uses one ship; q[m] must fit ship cargo, traversals must fit the planning-window
route capacities, fuel consumption must not exceed the ship's remaining fuel,
and the preceding ship mission's arrival/location constrains the next departure.
Successful mission arrival must not exceed its deadline. Facility choices satisfy
sum(cost[f]*y[f]) <= construction budget. Stock follows production minus consumption
between discrete pickups, arrivals and rate/completion events, clamped to storage
capacity with separately measured unmet consumption and waste.

The full civilization objective is decomposed into routing, allocation, scheduling
and infrastructure subproblems. Dijkstra minimizes a scalar path cost, min-cost
flow optimizes a separate divisible-resource network, knapsack selects additive
facility benefits, and hybrid scheduling optimizes the stated operational score.
These objectives are not silently asserted to equal a single globally optimized
CivilizationScore. The current implementation assumes deterministic consumption,
nonnegative route weights, no refueling, atomic started flights, and fixed
planning-window cargo capacities. Individual resource quantities are modeled in
abstract simulation units; population mortality/science/expansion need explicit
additional semantics before the full civilization objective can be claimed.

The min-cost-flow residual solver uses successive shortest augmenting paths with
SPFA to handle negative reverse arcs. With A augmentations its conventional
worst-case bound is O(A*V*E), with O(V+E) storage; A depends on capacities and
residual bottlenecks. Positive flow conservation is preserved by each residual
augmentation. Shortest residual paths maintain minimum cost for the achieved flow;
a regression case verifies that reverse arcs undo an earlier assignment when
needed. This does not prove optimal fleet transport once timing and ship capacity
constraints are reintroduced.

## Measured results and current conclusion

The [bounded evaluation](docs/experiments/README.md#bounded-search-evaluation-22-november)
contains three runs per method/size, raw reports, input checksums, hardware/runtime
notes and an explicit equal-search-budget comparison. Full dimensions through
100,000 planets / 1,000,000 routes / 50,000 missions were loaded and simulated.
With the specified limits, the nearby-ship heuristic completed 449/500 Medium,
1,142/5,000 Large and 1,112/50,000 Extreme missions. Baseline all-ships completed
19, 0 and 0 respectively under those same limits. Extreme remains poorly served,
and Small nearby score was slightly worse than the baseline: the method is not
universally superior. Hybrid Small improved operational score from 2.276 to 8.153
and completed 37 instead of 36 missions, at higher computational cost.

![Quality, runtime and memory under equal search limits](docs/experiments/bounded-comparison.png)

Fourteen test groups pass: eleven C++ suites plus forecast, dataset/CLI and Kaggle
integration scripts. The final requirement audit is maintained in
[REQUIREMENTS_CHECKLIST.md](REQUIREMENTS_CHECKLIST.md). Remaining substantive gaps
include the complete civilization score/population-survival model, several event
families and entity metadata, end-to-end hard budgets, and broader evaluation.
The project should not yet be described as fully complete or as a verified 90%.

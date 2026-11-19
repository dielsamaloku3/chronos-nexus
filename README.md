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

The table gives theoretical bounds, not benchmark measurements. Measured initial results are recorded under docs/experiments. Peak memory and full-scale evaluation remain pending.

## Build and run

Requires C++20 and CMake 3.20 or newer.

```powershell
cmake -S . -B build
cmake --build build --config Release
.\build\Release\chronos_nexus.exe
```

The executable demonstrates graph traversal, route selection, resource forecasts and forecast-driven missions, facility selection, mission scheduling, route-event invalidation, and search counters on a small sample galaxy.

## Current limitations

- The sample galaxy is small; no large or extreme dataset results are claimed yet.
- The mission and resource allocators are heuristics, not global optimizers.
- Forecast-driven and manual missions share the scheduler's cargo capacity for the planning window. The standalone allocator remains available for comparison.
- The scoring weights need calibration and justification.
- Route block/restore/risk changes are demonstrated before departure; timed resource changes execute from CSV. Other dynamic event types remain pending.
- Peak memory and full civilization score are not yet measured by the demo.

## Project requirements still to complete

- Run repeatable simulation experiments at increasing dataset sizes.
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

The presets are Small (100 planets, 500 routes, 50 missions), Medium (1,000 / 10,000 / 500), Large (10,000 / 100,000 / 5,000), and Extreme (100,000 / 1,000,000 / 50,000). Each writes four CSV files under datasets/<Size> by default. Pass -OutputDirectory to choose a different location. Route topology includes a directed ring so all planets are reachable. With the same PowerShell runtime and seed, the generated inputs can be reused for repeatable comparisons. The executable accepts these files through --dataset DIRECTORY. Full simulation benchmarks are pending. Facilities and dynamic events are also pending in the generator.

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

# Chronos Nexus

Project for **Dizajni dhe Analiza e Algoritmeve**. The program models a small interstellar logistics network and demonstrates algorithms covered in the course material.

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

The course materials also include string matching, numerical algorithms, and parallel algorithms. They are not part of the main system because the current civilization-planning requirements do not need them. A separate minimum-cost-flow prototype remains in `optimization.cpp`, but the runnable demonstration uses the course-aligned greedy resource dispatcher instead.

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
| Greedy mission schedule | `O(M*S*(V + E) log V)` typical | `O(V + E + M)` | Two route searches per mission/ship candidate; heuristic quality is not guaranteed |
| Greedy resource dispatch | Data-dependent; repeated donor-to-demand Dijkstra searches | `O(V + E + D + S)` | `D` demands and `S` supply entries; candidate-route counter reports actual checks |
| Facility knapsack DP | `O(F*B)` | `O(F*B)` | Exact for the 0/1 model and integer budget |
| Event invalidation | `O(k)` average | `O(M + E)` | `k` planned missions use the changed route |

The table gives theoretical bounds, not benchmark measurements. Runtime, memory, and quality results will be added only after running repeatable experiments.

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
- Event handling currently demonstrates route block/restore/risk changes; other event types remain to be added.
- Peak memory and full civilization score are not yet measured by the demo.

## Project requirements still to complete

- Load generated datasets into the simulator and run experiments at increasing sizes.
- Full event suite and simulation-time replanning.
- Correctness arguments and detailed best/average/worst-case analysis for each component.
- Experimental comparison of insertion sort vs merge sort and greedy choices on repeatable datasets.
- Full score model, operational statistics, charts/tables, and final conclusions.
- Input/output files, user instructions, and test cases.

## Forecast-driven supply missions

The demo predicts a food shortage at Haven after 24 simulation hours and generates a delivery from available donor stock. It proposes one delivery per threatened stock in a planning pass. The scheduler checks generated and manual missions together and reserves cargo on the loaded part of each route. A blocked edge triggers replanning for dependent missions and subsequent assignments of their spacecraft. The demo replans before departure and retains route capacity reservations for unaffected assignments. It conservatively excludes spacecraft with retained assignments from this replanning pass.

## Generate benchmark input

From the project directory in PowerShell 7, run:

```powershell
.\tools\New-Dataset.ps1 -Size Small -Seed 42
```

The presets are Small (100 planets, 500 routes, 50 missions), Medium (1,000 / 10,000 / 500), Large (10,000 / 100,000 / 5,000), and Extreme (100,000 / 1,000,000 / 50,000). Each writes four CSV files under datasets/<Size> by default. Pass -OutputDirectory to choose a different location. Route topology includes a directed ring so all planets are reachable. With the same PowerShell runtime and seed, the generated inputs can be reused for repeatable comparisons. The current executable still runs the built-in demo. Loading these files and measuring end-to-end performance are pending. Facilities and dynamic events are also pending in the generator.

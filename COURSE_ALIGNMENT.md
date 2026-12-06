# Course alignment

Chronos Nexus connects course techniques to concrete planning subproblems. The [README](README.md) gives the mathematical model, pseudocode, correctness arguments, complexity and measured results for each of the eighteen project requirements.

| Course topic | Implemented use | Evidence |
|---|---|---|
| Graph representations and traversals | Directed adjacency lists, BFS reachability/nearby-ship search, iterative DFS | Teaching demo, graph search counters and topology experiments |
| Weighted shortest paths and heuristic search | Dijkstra with mission-dependent costs; reverse Dijkstra trees; A* with Euclidean and landmark (ALT) bounds | Randomized equal-cost tests against Dijkstra; route-search benchmark (settled locations) |
| Multi-objective optimization | Pareto label-setting search for the cheapest route within a robust deadline and a reliability floor | Brute-force oracle over all simple paths; feasible routes found where the scalar path fails |
| Minimum spanning trees | Kruskal's undirected infrastructure backbone in the teaching demo | Disjoint-set cycle avoidance; directed travel remains separate |
| Sorting | Insertion sort for small mission queues and merge sort for larger queues | Deadline/priority ordering used by the scheduler |
| Dynamic programming | Exact 0/1 knapsack for additive facility selection | Exhaustive small-instance oracle tests and timed construction |
| Branch and bound / backtracking | Exact mission-order search for small instances: depth-first branching on prefixes, an upper bound from lost missions and unavoidable shortage (operational objective) or lost mission utility (civilization objective), and dominance pruning of prefixes that decode to the same state | Equal to exhaustive enumeration on 12 random and 25 dataset instances; 34x faster than enumeration at n=8; optimality gap of greedy, hill climbing and annealing up to n=10 |
| Approximation | Density packing compared with the best affordable single facility | Nonnegative additive knapsack 1/2 guarantee and regression tests |
| Greedy and heuristic design | Feasible mission scheduling, weighted reverse-Dijkstra candidate search with a stock ledger (the students' modified algorithm), shortage-urgency repair | Old/new comparisons at all four sizes; zero stock failures |
| Local search, simulated annealing and hybrid methods | Greedy seed, priority seed, annealing over swap/relocate moves, constraint repair by the scheduler, incumbent retention | Annealing vs hill climbing on four datasets, five seeds, two budgets |
| Network flow | Minimum-cost flow (successive shortest paths) plans proactive supply for forecast shortages with transport cost + risk on donor arcs, shortage penalty on sink arcs and storage-capped sinks (no waste); separate route-level allocator | Oracle cases; flow vs greedy coverage of predicted shortages |
| Dynamic algorithms | Reverse dependency indexes, ship-chain invalidation and generation-based cancellation | Route/world-event tests and preserved unaffected commitments; incremental repair vs full re-planning baseline (`--replan full`) |
| Meta-optimization | `--planner auto` picks exact B&B, hybrid (annealing or hill climbing) or greedy from instance size, time budget and a measured probe evaluation; route search by graph size | Printed selection reason; thresholds taken from the measured experiments |
| Dynamic data structures | Incremental route-capacity, per-ship and per-resource indexes kept in step with every plan change, so an event costs O(affected plans) instead of O(all journeys) | Identical results on Small/Medium/Large; Extreme full execution 47.1 s to 9.9 s |
| Objective and competition score | Civilization quality Q with stated weights; `--score-weights` computes the specification's `Score = aQ - bT - gM - dR` | CLI breakdown, report columns and integration checks |
| Complexity and experimental analysis | Best/worst bounds, average case where meaningful, time/memory/search measurements | 65-run historical evaluation, current algorithm comparisons (including exact vs heuristic, re-planning and worst cases), 19 C++ suites and 4 integration scripts |

The at-least-three-techniques requirement is met by meaningful components: heuristic search and Pareto optimization for routing, greedy construction with simulated annealing for scheduling, min-cost flow for supply, and dynamic programming with approximation for development. Traversal demonstrations are supplementary. The modified nearby-ship search is documented with its motivation, counterexamples and measured quality/computation tradeoffs. It is not claimed to be universally novel or globally optimal.

String matching, numerical methods and parallel computing are not inserted merely to reproduce every course topic: the supplied project specification does not require them. The system's assumptions and limitations are part of the analysis and should be explained during presentation.
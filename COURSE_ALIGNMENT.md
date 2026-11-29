# Course alignment

Chronos Nexus connects course techniques to concrete planning subproblems. The [README](README.md) gives the mathematical model, pseudocode, correctness arguments, complexity and measured results; the [requirement audit](REQUIREMENTS_CHECKLIST.md) maps all eighteen project requirements to evidence.

| Course topic | Implemented use | Evidence |
|---|---|---|
| Graph representations and traversals | Directed adjacency lists, BFS reachability/nearby-ship search, iterative DFS | Teaching demo, graph search counters and topology experiments |
| Weighted shortest paths | Dijkstra with mission-dependent distance, fuel, time, risk and reliability costs | Fleet constraints, route repair and weighted path tests |
| Minimum spanning trees | Kruskal's undirected infrastructure backbone in the teaching demo | Disjoint-set cycle avoidance; directed travel remains separate |
| Sorting | Insertion sort for small mission queues and merge sort for larger queues | Deadline/priority ordering used by the scheduler |
| Dynamic programming | Exact 0/1 knapsack for additive facility selection | Exhaustive small-instance oracle tests and timed construction |
| Approximation | Density packing compared with the best affordable single facility | Nonnegative additive knapsack 1/2 guarantee and regression tests |
| Greedy and heuristic design | Feasible mission scheduling, reverse-BFS candidate restriction, shortage-urgency repair | Equal-budget all-ships/nearby comparisons at all four sizes |
| Local search and hybrid methods | Greedy seed, priority seed, randomized swaps, constraint checks and incumbent retention | Twelve paired topology/seed comparisons and convergence traces |
| Network flow | Independent minimum-cost-flow resource allocator with residual reverse arcs | Flow conservation and rerouting oracle cases; not a joint fleet/time optimum |
| Dynamic algorithms | Reverse dependency indexes, ship-chain invalidation and generation-based cancellation | Route/world-event tests and preserved unaffected commitments |
| Complexity and experimental analysis | Best/worst bounds, no unsupported distributional average claims, time/memory/search measurements | 65-run evaluation and 19 passing test groups |

The at-least-three-techniques requirement is met by meaningful routing, scheduling and development components; traversal demonstrations are supplementary. The modified nearby-ship heuristic is documented with its motivation, counterexamples and measured quality/computation tradeoffs. It is not claimed to be universally novel or globally optimal.

String matching, numerical methods and parallel computing are not inserted merely to reproduce every course topic: the supplied project specification does not require them. The system's assumptions and limitations are part of the analysis and should be explained during presentation.
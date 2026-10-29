# Course alignment

The main demonstration will use techniques present in the course material supplied for this project. Each algorithm is kept small enough to explain with its input, steps, correctness idea, and complexity.

| Course topic | Chronos Nexus use | Planned evidence |
|---|---|---|
| Graph representations and traversals | Galaxy adjacency list; BFS reachability and hop distances; DFS exploration | Visited-node order and `O(V + E)` traversal analysis |
| Weighted graphs and shortest paths | Dijkstra for travel routes | Mission-specific nonnegative edge costs and path reconstruction |
| Minimum spanning tree | Kruskal to propose a low-total-distance undirected backbone | Sorted edges, cycle avoidance, and `O(E log E)` analysis |
| Insertion and merge sort | Order urgent missions by deadline/priority, comparing a simple method with a scalable one | Best/worst and space complexity comparison |
| Dynamic programming / knapsack | Choose infrastructure under a budget | Recurrence, 0/1 choice, and `O(nB)` time/space |
| NP and job scheduling | Build a practical greedy deadline-aware mission schedule and state where it can miss a better schedule | Heuristic assumptions and bounded search cost |
| Algorithm analysis | Count graph visits and candidate checks; document asymptotic bounds | Theoretical cost separated from any future measurements |

The source PDFs also cover string matching, numerical, and parallel algorithms. They will not be inserted into the main simulator because the current requirements do not need them. The earlier minimum-cost-flow prototype remains separate from the course-aligned demonstration until that topic is covered in class.

## Eleven planned commits

1. Record the course-to-project map and keep scratch work out of Git.
2. Add breadth-first traversal and minimum-hop reachability for logistics.
3. Add depth-first connectivity checks for isolated colonies.
4. Add Kruskal planning for a low-distance infrastructure backbone.
5. Add insertion sort for small urgent mission queues.
6. Add merge sort for large mission queues and compare the costs.
7. Add a greedy, deadline-aware spacecraft scheduler using route plans.
8. Add greedy per-resource dispatch using route costs and capacities.
9. Connect the dynamic-programming knapsack to facility impact values.
10. Add event-based invalidation and re-planning for affected missions.
11. Integrate the course algorithms in the demo and document assumptions and complexity.

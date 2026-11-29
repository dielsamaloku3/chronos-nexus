# Final evaluation protocol

These experiments use the complete civilization quality function `Q`, before the
bounded execution-time and memory penalties. `civilization_score` also records
those penalties. The older CSVs in this directory use the earlier operational
score; compare methods within the same score definition and dataset.

## Reproduction

Build and test the project first, then run the matrix in a fresh PowerShell 7
process. Keep compilation and other heavy tasks stopped during the measurement.

```powershell
./tools/Run-FinalEvaluation.ps1 -Executable ./build/chronos_nexus.exe -WorkDirectory ./work/final-evaluation -OutputDirectory ./docs/experiments
python ./tools/Plot-FinalEvaluation.py ./docs/experiments
```

Plotting requires matplotlib. The optimizer and dataset generator do not depend
on Python or matplotlib. Dataset generation uses the .NET runtime identified in
`final-environment.json`; inputs are checked by SHA-256 in
`final-input-checksums.csv`. The executable hash and relevant source hashes are
recorded separately so an edited working tree can still be identified.

## Controlled choices

- All planning comparisons use a 240-hour simulation horizon, 2,000,000 queue/BFS
  pops and 10,000 ship-candidate checks. These limits are shared across all hybrid
  evaluations, rather than reset for every proposal.
- All-ships greedy examines every available ship candidate; Nearby 8 restricts
  the candidate neighborhood; hybrid uses all-ships construction with a maximum
  of 12 candidate plans and 60,000 ms between-evaluation search timeout.
- Routing weights, route cache, infrastructure budget (zero), simulation model
  and civilization scoring are identical within each comparison. Initial
  forecasts and automatic event responses are not enabled in this scaling
  matrix. Event and construction behavior has separate fixtures and tests.
- Every run is a separate process. There is no excluded warm-up. The OS page
  cache and background activity are uncontrolled, so small timing differences
  should not be interpreted as universal performance differences.
- The search budgets constrain initial scheduling. Loading and simulation are
  included in reported compute time but are outside those search budgets. The
  separate Windows supervisor enforces whole-child-process-tree limits; its
  memory metric is committed memory, whereas this matrix reports peak resident
  working set. Those measurements are not interchangeable.

## Matrix

The default invocation contains 65 runs:

| Group | Inputs | Methods | Repetitions | Runs |
|---|---|---|---:|---:|
| Scaling | Small, Medium, Large, Extreme; ring topology, seed 42 | All ships, Nearby 8 | 3 per input/method | 24 |
| Diversity | Small; ring, random, hub, disconnected; seeds 42, 43, 44 | All ships, Nearby 8, hybrid | 1 per input/method | 36 |
| Observed network | Kaggle OpenFlights induced subgraph | All ships, Nearby 8, hybrid | 1 per method | 3 |
| Uncertainty | Small ring, seed 42; 100 paired random scenarios | All ships, hybrid | 1 experiment per method | 2 |

Scaling uses the professor's exact prescribed sizes: 100/500/50,
1,000/10,000/500, 10,000/100,000/5,000 and 100,000/1,000,000/50,000
locations/routes/missions. Synthetic fleets contain one ship per five missions.

The ring family adds forward local offsets to a directed ring. Random retains a
connecting ring and samples additional non-self edges. Hub begins with a
bidirectional star then adds the usual offset edges. Disconnected keeps every
edge inside one of two components. The latter exercises unreachable endpoints;
low completion under this family can represent structural infeasibility as well
as heuristic misses or exhausted budgets. Parallel edges have distinct IDs and
are permitted by the graph model.

The diversity group varies dataset seeds; it is not three timing repetitions of
the same input. Charts show paired scores by seed. They do not show confidence
intervals or establish population-wide statistical superiority.

Uncertainty uses input route and ship reliabilities, independent persistent
outages per scenario, and uniform 0–30% travel delays. Each method plans before
the random scenarios are revealed. The same random seed creates paired
scenarios. The common horizon is reported in each sample file and must match
before comparing scores. The distributions are assumptions, not calibrated
astrophysical or transport measurements.

## Files and interpretation

`final-runs.csv` contains all report columns and labels for suite, topology,
dataset seed, method and repetition. Scaling summaries use medians and preserve
minimum/maximum compute times. Diversity summaries report means across seeds and
the minimum/maximum quality; each raw result remains available.

`final-convergence.csv` contains the incumbent quality after each hybrid
evaluation. It measures known-state convergence, not improvement under unseen
future events. `states_explored` counts graph expansions, including repeated
visits across searches; it is not a count of distinct full civilization states.
`candidate_reduction_percent` measures candidate checks avoided relative to
initial mission/ship pairs, including skipped work caused by budget exhaustion;
it is not a proof that the corresponding portion of the factorial search space
was safely pruned.

Incomplete schedules are valid outcomes of a bounded heuristic. A stopped run
must retain its stop reason, and zero completed missions under a tight budget
must not be presented as proof that no feasible schedule exists. Report quality,
completion, runtime and memory together; improvement in only one dimension does
not establish an unqualified better method.

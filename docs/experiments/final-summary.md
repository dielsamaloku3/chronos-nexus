# Final measured evaluation

The matrix completed 65 separate program runs and recorded 168 hybrid incumbent
values. The full protocol, commands, assumptions and file descriptions are in
[final-methodology.md](final-methodology.md). Every number below is derived from
[final-runs.csv](final-runs.csv); inputs, executable and source files have SHA-256
records. Compiler: GCC 15.2.0, C++20, `-O2 -Wall -Wextra -Wpedantic` on Windows
10.0.19045, four logical processors, PowerShell 7.6.9 / .NET 10.0.14. Detailed
environment values are in [final-environment.json](final-environment.json).

Quality `Q` is the complete civilization objective before runtime and memory
penalties. All comparisons use the same 240-hour horizon, two million queue/BFS
pops and 10,000 ship-candidate checks. Loading and simulation are included in
compute time but are not restricted by those initial-search counters. These
experiments test bounded heuristics; they do not claim optimal solutions.

## Scaling under equal search limits

Each cell is based on three independent sequential process runs of the same
seed-42 input. Quality and completion were identical across repetitions. Time
and peak resident memory are medians, including the first run.

| Size | Method | Completed | Quality Q | Median ms | Peak MiB |
|---|---|---:|---:|---:|---:|
| Small | All ships | 36/50 | 60.745 | 18.55 | 4.84 |
| Small | Nearby 8 | 36/50 | 60.734 | 14.35 | 4.85 |
| Medium | All ships | 19/500 | 53.837 | 1844.52 | 7.56 |
| Medium | Nearby 8 | 449/500 | 64.586 | 255.02 | 8.04 |
| Large | All ships | 0/5000 | 55.496 | 1361.08 | 32.58 |
| Large | Nearby 8 | 1142/5000 | 56.351 | 869.53 | 34.02 |
| Extreme | All ships | 0/50000 | 55.460 | 4140.07 | 280.35 |
| Extreme | Nearby 8 | 1112/50000 | 53.761 | 3576.48 | 282.66 |

![Quality, completed missions, runtime and memory](final-scaling.png)

Medium nearby completes 449 missions within the search limit, compared with 19
for the all-ships baseline. At Large and Extreme, all-ships spends the node budget
before accepting a mission. This is search starvation, not proof that missions
are infeasible. Nearby reaches the 10,000-candidate limit instead. Only 2.224% of
Extreme missions complete, so Extreme service coverage remains poor.

Nearby is not uniformly superior. Small quality is slightly lower despite equal
completions. Extreme quality is lower despite 1,112 completions: additive risk,
operating costs, some failures and changes to donor stocks outweigh the small
successful-mission fraction under the stated weights. For example, Extreme
nearby incurs 409.38 units of additive route-risk exposure while the empty
baseline incurs zero. This exposes a limitation of the current heuristic and
score scaling; completed-mission counts alone would conceal it.

Peak memory grows with loaded graph size; the nearby indexes incur additional
space. Resident memory here differs from the Windows supervisor's committed
memory limit. Runtime variation was material: Medium all-ships ranged from
986.07 to 1871.76 ms and Extreme all-ships from 3908.81 to 5346.04 ms. Background
OS activity and page-cache state were not controlled. Three repeats do not
support a precise universal speedup estimate.

## Different graph families and independent seeds

Each Small family was generated with seeds 42, 43 and 44. Methods are paired on
the same input; the following means vary inputs, not just timing repetitions.

| Family | All-ships mean Q | Nearby mean Q | Hybrid mean Q | All-ships mean ms | Hybrid mean ms |
|---|---:|---:|---:|---:|---:|
| Ring | 61.871 | 61.959 | 62.801 | 27.30 | 293.84 |
| Random with connecting ring | 61.089 | 60.546 | 62.757 | 36.90 | 437.06 |
| Hub | 63.537 | 63.075 | 64.470 | 33.52 | 378.63 |
| Disconnected | 60.554 | 60.554 | 61.559 | 14.74 | 174.70 |

![Paired quality on four families and three seeds](final-topologies.png)

Hybrid improves the full quality score in all 12 tested family/seed pairs, by
0.0011 to 2.3415 points, using 12 evaluations in each case. This is evidence for
these instances, not a guarantee for arbitrary inputs or unseen events. It
requires substantially more work: ring mean graph expansions rise from 25,862
to 304,780 and total ship-candidate checks from 500 to 6,000. Mean peak memory
rises from 4.84 to 5.03 MiB on that family. Similar work increases occur elsewhere.

Higher full quality need not mean more completed missions. On ring seed 42,
hybrid improves Q from 60.745 to 62.523 while completing 32 rather than 36 missions.
The objective also values survival, resource security and operational effects.
Nearby loses quality on the random and hub means; on disconnected instances it
matches all-ships quality with fewer graph expansions. The disconnected family
contains unreachable mission endpoints and tests adverse connectivity, but it
does not establish a tight theoretical worst case.

## Hybrid convergence

[final-convergence.csv](final-convergence.csv) records every incumbent. All 12
diversity traces are nondecreasing, as expected from acceptance of strict
improvements only. The plot subtracts each instance's own greedy baseline.

![Incumbent quality improvement by evaluation](final-convergence.png)

The shared search limits are not reset for each hybrid proposal. These Small
experiments reach all 12 evaluations; larger or tighter-budget cases may stop
earlier. Nondecreasing known-state Q does not prove improvement under subsequent
unknown failures.

## Uncertainty and observed network

For Small ring seed 42, 100 paired scenarios use independent route/ship outages
from input reliabilities and uniform 0–30% route-time increases. Both methods
have the same 240-hour evaluation horizon. Per-sample outcomes are preserved in
[greedy samples](final-uncertainty-greedy.csv) and
[hybrid samples](final-uncertainty-hybrid.csv).

| Frozen initial plan | Mean Q | Worst Q | Sample standard deviation | Mean completed missions |
|---|---:|---:|---:|---:|
| All-ships greedy | 55.177 | 51.190 | 1.715 | 21.58 |
| Hybrid | 59.774 | 55.252 | 1.624 | 24.65 |

Hybrid is more resilient in this experiment, despite fewer nominal completions.
The assumed distributions are not calibrated forecasts and this is not a proof
of robust optimality.

All three methods complete 50/50 missions in the prepared Kaggle OpenFlights
scenario. Greedy and nearby achieve Q=72.903; hybrid achieves Q=72.932. Their
single-run compute times are 33.39, 21.11 and 266.96 ms respectively. This small
observed topology is an integration check with synthetic operational weights,
not a demanding benchmark proving broad superiority. Source and transformation
details remain in [the dataset documentation](../../datasets/kaggle-openflights/README.md).

## Interpretation and remaining external inputs

The evidence demonstrates working algorithms at all four required input sizes,
their budget/quality tradeoffs, convergence and uncertainty handling. It also
shows why no single method is best on every metric. Larger candidate neighborhoods,
adaptive objective normalization and better feasible-path alternatives are
possible improvements, not implemented guarantees. The instructor's hidden
evaluation schema and final competition coefficients were not supplied; these
measurements use the documented project schema and explicit project score.

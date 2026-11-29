Current evaluation: [final results](final-summary.md), [methodology](final-methodology.md), and [verification](final-validation.md).

The material below is a historical record. Its earlier pending-work statements and operational scores describe those earlier versions; current implementation status is in the main README and requirement audit.

# Initial experiments, 19 November 2026

The generator used seed 42 and the documented Small and Medium presets.
Build used GCC 15.2.0, C++20, -O2, -Wall, -Wextra, -Wpedantic on Windows.
Every run simulated 240 hours. CPU identification was unavailable to the session.
No timed resource events or optional additional resource stocks were added to
these benchmark inputs.

| Experiment | Runs | Assigned | Completed | Failed | Unmet consumption | Total compute time |
|---|---:|---:|---:|---:|---:|---|
| Small, no forecast, before route cache | 3 | 42 | 36 | 6 | 7,081 | median 35.83 ms |
| Small, five-day forecast, cache enabled | 3 | 45 | 39 | 6 | 6,414 | median 40.70 ms |
| Small, five-day forecast, cache disabled | 3 | 45 | 39 | 6 | 6,414 | median 45.34 ms |
| Medium, no forecast, before route cache | 1 | 482 | 443 | 39 | 40,830 | 33,308.13 ms |
| Medium, no forecast, cache enabled | 1 | 482 | 443 | 39 | 40,830 | 22,526.91 ms |

No-forecast Small has 50 input missions. Forecast adds seven supply missions.
The shortage reduction is 667 units over this horizon. Timings exclude console
and report writing. Initial runs include cold effects; builds and other laptop
work may have overlapped. Medium has only one observation per variant. These are
exploratory results, not a statistically controlled speedup claim.

For the same Small forecast workload, route caching reduces explored nodes from
33,265 to 29,449 and records 513 reused delivery searches. Quality counts are
identical between cached and uncached variants. Medium quality fields were also
compared and matched. Raw per-run data is included alongside this file.

The previous full-stock update was separately compared with an independent dense
reference in simulation_test.cpp. For 100 stocks and 100 events, lazy advancement
performs 199 updates versus 10,100 dense visits and reproduces inventory, waste,
and unmet consumption within 1e-8.

Remaining evaluation includes independent seeds, broader graph topologies,
controlled repeated Medium runs, Large/Extreme execution, peak memory,
uncertainty, event-triggered repair comparisons and final scoring weights.

## Targeted resource-event response

A separate two-planet scenario is provided in examples/reactive-supply.
It starts with no missions and balanced food production/consumption.
Production stops at hour 12; the same rate is repeated at hour 13.
Both variants run to hour 60.

| Variant | Supplemental missions | Completed | Delivered | Unmet consumption | Fuel |
|---|---:|---:|---:|---:|---:|
| Fixed schedule | 0 | 0 | 0 | 24 | 0 |
| Event response enabled | 1 | 1 | 24 | 0 | 5 |

The second resource event observes the already committed delivery and creates
no duplicate. Raw reports are reactive-baseline.csv and reactive-enabled.csv.
This controlled scenario verifies mechanism and consistency. Broader quality
comparisons with multiple donors, ships, seeds and failure events remain pending.

Construction integration: examples/construction at a shared 48-hour horizon.
construction-0.csv records zero budget and 10 unmet units; construction-20.csv
records one completed farm, cost 20, and zero unmet units. This small deterministic
fixture checks accounting and completion timing, not general performance.

Transport metrics evidence: transport-reactive.csv runs the reactive-supply
fixture to hour 60. One completed delivery traverses distance 10 in 2 flight
hours, consumes 5 fuel units, and has zero operating cost and risk under the
fixture inputs. This verifies report integration; fleet_test.cpp independently
checks nonzero costs/risks and failed pickup accounting.

## Bounded-search evaluation (22 November)

These results supersede the earlier exploratory timings for the new methods.
Windows; GCC 15.2.0, C++20, `-O2 -Wall -Wextra -Wpedantic`; CPU identifier
`Intel64 Family 6 Model 142 Stepping 9, GenuineIntel`, 4 logical processors.
Exact marketed CPU model and physical RAM were not queried successfully.
PowerShell 7.6.9 / .NET 10.0.14. Processes ran sequentially after compilation;
background OS activity was not controlled. Each method/size has three runs,
including the first run, and tables use the median. Quality is deterministic for
the fixed inputs and seed. These timings are observations, not complexity bounds.

All methods receive 2,000,000 priority-queue/BFS pops and 10,000 ship-candidate
checks, horizon 240 hours. Each size uses the prescribed V/E/M dimensions and the
existing synthetic directed-ring-plus-offset topology. Source CSV checksums are
in input-checksums.csv. Seed 42 reproduces the Small input under the stated runtime.
Nearby limits candidates to eight ships using reverse BFS; baseline scans all.
The node budget includes proximity-search work. Limits constrain initial planning,
not CSV loading or execution. Stopping leaves partial schedules; zero completed
missions means budget starvation, not infeasibility of the whole dataset.

| Size | Method | Completed / missions | Median ms | Median peak MiB | Operational score |
|---|---|---:|---:|---:|---:|
| Small | All ships | 36 / 50 | 17.99 | 4.78 | 2.276 |
| Small | Nearby 8 | 36 / 50 | 14.18 | 4.77 | 2.090 |
| Small | Hybrid, 12 evaluations | 37 / 50 | 240.83 | 4.92 | 8.153 |
| Medium | All ships | 19 / 500 | 835.98 | 7.21 | -42.691 |
| Medium | Nearby 8 | 449 / 500 | 223.44 | 7.69 | 41.123 |
| Large | All ships | 0 / 5,000 | 1143.02 | 29.48 | -40.759 |
| Large | Nearby 8 | 1,142 / 5,000 | 710.33 | 30.85 | -20.322 |
| Extreme | All ships | 0 / 50,000 | 3222.32 | 247.11 | -42.237 |
| Extreme | Nearby 8 | 1,112 / 50,000 | 2739.51 | 254.29 | -41.990 |

![Bounded search comparison](bounded-comparison.png)

Nearby scheduling improves budget utilization strongly on this topology, but its
Small score is slightly worse despite equal completions. The hybrid improves
Small score at substantially higher runtime. Extreme nearby still completes only
2.224% of input missions; this is NOT a solved full Extreme workload. The reverse
index costs extra memory. Operational scores should be compared within the same
dataset/horizon; their resource normalization is not a universal cross-size scale.
No broad superiority claim follows from a single synthetic topology/seed.

Uncertainty: 100 paired seeded scenarios on Small, 0..30% uniform route delays,
independent route and ship outages using input reliabilities, common horizon 240.
The initial plan is fixed before sampling. Greedy mean/worst score was
-23.197 / -47.980; hybrid mean/worst was -17.242 / -42.171. See
uncertainty-*-summary.csv and the per-sample CSVs. These are experimental assumed
distributions, not calibrated confidence or guarantees about real failures.

Reproduction, from repository root (generate the four dataset directories first):

```powershell
./tools/Run-Evaluation.ps1 -Executable ./build/chronos_nexus.exe -DatasetRoot ./work -OutputDirectory ./work/evaluation -Runs 3
```

The expected directories are work/dataset-small, work/dataset-medium,
work/dataset-large and work/dataset-extreme; create each with New-Dataset.ps1 and
its matching -Size and -OutputDirectory. Copy each resulting runs.csv to
`docs/experiments/<size>-<method>.csv` to regenerate the figure with
`python tools/Plot-Evaluation.py docs/experiments` (requires matplotlib).
Future evaluation must add different graph families, seeds, adversarial cases,
unseen-input validation and sensitivity to the explicit score weights.

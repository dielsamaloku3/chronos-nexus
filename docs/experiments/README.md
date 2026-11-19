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

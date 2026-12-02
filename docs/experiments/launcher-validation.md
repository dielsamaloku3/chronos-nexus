# Terminal launcher and full-network validation

Verified on Windows, 3 December 2026, GCC 15.2.0, C++20, `-O2`. The application
sources are unchanged from revision `7265494`; this change adds a launcher and
extends the Kaggle importer and dataset. The executable was rebuilt from source
through the launcher's first-run path. Commands were invoked from outside the
repository, verifying that file resolution does not depend on the current folder.

## Extreme launch

`Run-Chronos.ps1 -Scenario Extreme` built the executable, generated the prescribed
seed-42 input inside `work/datasets/Extreme`, executed the optimizer and exported
reports/plans. No sibling dataset was used. Dimensions: 100,000 planets,
1,000,000 routes, 10,000 ships and 50,000 missions.

Completed 41,067; failed 3,474; unassigned 5,459; Q 63.90379. Compute time was
7.870 seconds and the process including exports took 9.33 seconds. Compilation
and dataset generation are additional first-run work, excluded from those times.
Peak process memory was 498.3 MiB. Search stopped normally (`complete`); this
means the bounded scheduling pass finished, not that every mission succeeded.

## Full Kaggle network

The included conversion contains all 3,330 valid airports and 37,273 unique
directed connections from the stored source snapshot. The 5,000 missions and
1,000 ships are simulated. See [provenance and transformation](../../datasets/kaggle-openflights-full/README.md).

Sequential launcher commands from the repository root:

```powershell
./Run-Chronos.ps1 -Scenario KaggleFull
./Run-Chronos.ps1 -Scenario KaggleFull -Planner greedy
```

Both allow 8,000,000 queue pops, 400,000 ship candidates and 20 seconds cooperative
planning time, with a 240-hour horizon, forecasts off and event response enabled.
Auto uses greedy scheduling with eight nearby ships on this input; explicit
greedy scans all ships. The same input and executable were used for both.

| Method | Completed | Failed | Unassigned | Q | Compute s | Stop |
|---|---:|---:|---:|---:|---:|---|
| Auto, nearby 8 | 4603 | 0 | 397 | 70.726 | 20.11 | time |
| Greedy, all ships | 4 | 0 | 4996 | 59.898 | 12.78 | nodes |

Under these shared upper limits, reducing candidates allowed more missions to
be scheduled before a limit stopped search. The runs hit different limits and
consumed different resources. These are single development observations, not
statistically controlled performance estimates or a universal improvement claim.
The time-bounded result can vary with machine load. Unassigned missions are not
proven infeasible. Fictional uniform weights and synthetic demand limit what can
be inferred about real networks. The larger Kaggle case complements the synthetic
scaling benchmarks; it does not turn the Extreme input into observed data.

Raw report rows: [launcher-validation.csv](launcher-validation.csv). Older
experiment matrices remain historical snapshots.

## Targeted checks

- Import regression passed: invalid/self rows, duplicate removal, deterministic
  small and full conversions, both fixtures accepted and executed by C++, and
  requesting more observed airports than available rejected before dataset output.
- Small launched twice; the second run reused the existing generated input, as
  verified by the unchanged generation marker timestamp. Its quality/counts matched.
- Civilization launched with its separate horizon, forecast and construction
  options; the terminal included event-generated missions as well as initial jobs.
- Extreme and KaggleFull exported numerical reports and detailed plans. The
  terminal is the interaction surface; no web server or graphical UI is required.

Only the application build and checks relevant to the importer/launcher were
rerun for this change. This is not a claim that the complete historical experiment
matrix was rerun.

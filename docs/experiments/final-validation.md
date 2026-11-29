# Final verification

Verified on 26 November 2026 with GCC 15.2.0, C++20 and `-O2 -Wall -Wextra -Wpedantic` on Windows.

All **19 test groups passed**: inventory, fleet, repair, resource events, simulation, reactive supply, construction, hybrid, uncertainty, optimization, route events, metadata, score, world events; four PowerShell integration groups (Forecast, Dataset, KaggleImport, Civilization); and the Windows budget-supervisor suite. The optimization suite includes 100 exhaustive small-instance knapsack oracles and residual-flow rerouting. Release-mode CMake tests explicitly keep assertions enabled.

A separate source-only copy was built using `tools/Build-And-Test.ps1 -SkipTests`, then passed `tests/Test-Civilization.ps1`. No existing object files or executable were copied into that build. CMake instructions are supplied, but CMake itself was unavailable on the verification machine; the executed build path was PowerShell/GCC.

The complete civilization fixture covers 17 external events, construction and exports. Its latest structured report is [final-civilization.csv](final-civilization.csv). Three missions completed, one failed after mechanical loss, 50 cargo units were delivered and 20 were lost. Colony expansion, scientific progress, mortality and preserved production after quarantine are checked against the exported files.

## End-to-end budget evidence

[final-budget.csv](final-budget.csv) preserves the measured supervisor results. The workload is created suspended and placed in a Windows Job Object before execution. Tests cover argument quoting, normal completion, nonzero child exit, setup failure invalidating old status, timeout, memory allocation denial, descendant cleanup and aggregate process-tree memory.

The 200 ms timeout returned after 200.546 ms; the descendant case returned after 506.435 ms under a 500 ms limit. A 1 ms limit on the actual application returned an explicit empty fallback after 6.8468 ms, including OS process-creation/termination overhead. These are measured bounds for these runs, not hard real-time guarantees. The normal integrated application completed within a 5,000 ms / 128 MiB job budget.

With a 64 MiB committed-memory limit, the allocation probe reached 56 MiB of confirmed payload and then printed `allocation_denied`. The aggregate probe printed `aggregate_allocation_denied` when two 35 MiB requests would exceed the shared cap. Windows' raw peak job-commit counter can include an over-limit attempted charge; it was higher than the configured cap in these tests. It is therefore preserved as reported and is **not** presented as a successful allocation measurement or compared to the optimizer's peak resident-memory counter.

An interrupted run sets `fallback_used=true` and supplies an empty action plan with `simulation_completed=false`. It does not claim a successful simulation, satisfied demands or an intermediate high-quality checkpoint. Supervisor/compiler overhead is outside the child-process budget.

## Experimental artifacts

The [final evaluation](final-summary.md) contains 65 process runs, 168 convergence points and three inspected PNG/SVG figures. Inputs, source snapshot and executable are identified by SHA-256. Source hashes describe raw bytes of the tested working tree; Git/platform newline conversion can change a raw source hash without changing its meaning. Synthetic input regeneration uses the documented .NET runtime and seeds.

The plots were rendered with Python 3.12 and matplotlib 3.11.2. Python is required only for plotting, not for running the C++ optimizer.

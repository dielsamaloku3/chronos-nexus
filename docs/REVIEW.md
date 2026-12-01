# Review and Extreme verification — 1 December 2026

## What was wrong

The local server was no longer running when checked. The interface defaulted to
selective planning, which can deliberately retain no-action, and it exposed only
500 mission rows and a 120-location overview. It did not expose construction,
forecasts, fleet state, population, or repair assignments, although these outputs
already existed in C++. Therefore an empty or incomplete-looking page was not a
reliable picture of implementation coverage.

Initial shortage-mission generation also exhaustively searched all donors. That
was inappropriate for large inputs. Auto used eight nearby ships for every large
queue; with the same finite budget this spent too much search on early missions.

## Changes and limits

- Auto still uses hybrid on small inputs. For other inputs it uses greedy with
  eight nearby ships below 10,000 missions and one from 10,000 missions onward,
  unless `--candidate-ships` explicitly overrides it. This is a transparent
  empirical policy, not an optimal threshold or a guarantee on hidden graphs.
- Above 1,000 planets, initial shortage planning uses a reverse adjacency index,
  up to 16 stocked nearby donors, at most 2,048 reverse-BFS expansions per stock,
  and a separate shared budget of 200,000 search pops, 10,000 donor candidates and
  a cooperative two-second deadline. Valid missions found before exhaustion stay.
  Forecasts themselves remain available for every stock. The new report columns
  `forecast_search_nodes`, `forecast_candidates`, `forecast_stop` disclose this
  work independently of scheduler counters. Full all-donor search remains the
  default API behavior and the CLI behavior for at most 1,000 planets.
- Nearby donor filtering can miss a better or uniquely feasible distant donor.
  BFS proximity counts edges; it is not weighted distance. Full route/deadline,
  cargo and donor-stock checks still apply. Budget exhaustion does not certify
  infeasibility. Index setup, sorting and input/output are outside the cooperative
  inner search timer; the process supervisor remains necessary for strict limits.
- UI defaults to Auto and never supplies an overriding all-ships flag for it.
  Quick mode uses 2,000,000 search pops / 10,000 ship checks; extended mode uses
  8,000,000 / 400,000, both with 20-second cooperative scheduling and 60-second
  whole-child timeout. **Extended versus quick is not an equal-budget comparison.**
- The UI has 50-row pages, exact primary-ID search, mission-status filters, full
  CSV downloads, and a route view reconstructed from the entire source graph.
  It no longer implies that the first 120 planets are the simulated universe.
  Mission paths include the ship's approach leg as well as the loaded delivery.
- Construction, resources, fleet, forecasts, population, replanning and performance
  are accessible. Empty outputs say why they may be empty. Scaling datasets have
  no construction/events by design; use the integrated example for those features.
- The UI measures resident memory; it does **not** impose the Windows committed-
  memory cap. `Run-Budgeted.ps1` remains the tested entry point for that requirement.
  Uncertainty stress testing remains available through the documented C++ CLI.

## New measurements

Input: seed-42 synthetic Extreme, 100,000 planets, 1,000,000 routes, 10,000 ships,
50,000 missions; horizon 240 hours; forecasting off; event response enabled;
unchanged score formula. All three runs use the same rebuilt executable.

| Method | Completed | Failed | Unassigned | Q | Compute s | Peak MiB | Stop |
|---|---:|---:|---:|---:|---:|---:|---|
| Nearby 8, quick | 41067 | 3474 | 5459 | 63.904 | 8.41 | 498.1 | complete |
| Auto (nearby 1), quick | 8145 | 251 | 41604 | 55.481 | 3.77 | 470.7 | candidates |
| Auto (nearby 1), extended | 1112 | 23 | 48865 | 53.761 | 3.64 | 464.9 | candidates |

Raw results: [extreme-review.csv](experiments/extreme-review.csv).
These are single development runs with uncontrolled background activity, not
confidence intervals or a universal speedup claim. The fair quick comparison
improves completion from 1,112 to 8,145 and Q from 53.761 to 55.481. Extended Auto
completes 41,067 (82.134%), with 3,474 failures and 5,459 unassigned; it does not
solve every mission. The browser also completed this case, including exports,
in 8.85 seconds in a separate observed run. Timing varies across runs.

A separate Extreme test with two-day forecasting returned in about 5.1 seconds
compute time, identified 1,304 threatened stocks and generated 23 preventive
missions before the donor-search budget stopped. This is partial prevention,
not proof that every shortage is preventable or handled.

Reproduce from the repository root, using a current build:

```powershell
./tools/Run-ExtremeReview.ps1 -Executable ./build/chronos_nexus.exe -Dataset ../dataset-extreme
```

The preceding 65-run matrix and selective ablation remain historical snapshots;
they have not been silently relabelled as measurements of this revision.

## Complexity of bounded donor search

Let H be threatened stocks, D the donor cap (16 in the large CLI policy), and
Dg the weighted route-search bound `(V+E) log(V+E)`. Preparing sorted stock/planet
lists and the reverse index costs `O(H log H + V log V + E)`. Each stock can scan
`O(V+E)` in reverse BFS in the worst case (the expansion cap does not cap the
degree of an expanded vertex), then at most D route searches. An unbudgeted upper
bound is `O(H log H + V log V + E + H*(V+E+D*Dg))`, with `O(V+E+H+M)` extra space
including retained mission IDs/reservations. Actual cooperative budgets often
stop much earlier. No-shortage and no-usable-ship cases return early. There is no
distribution-free average-case improvement claim.

## Verification and requirement audit

All **21 groups** passed on this revision: 16 C++ suites (including new bounded
forecast checks), four CLI integration suites and the Windows process-supervisor
suite. Three Python integration groups passed: actual C++ output plus every
export table, invalid input, and origin/path restrictions. Additional Extreme
checks reached mission 50,000 and resource row 100,000, loaded the last pages,
and resolved the complete path for mission 50,000 beyond the old overview.
The browser was checked for construction decisions, Extreme execution, ID search,
and mission explanation/path. JavaScript syntax and Git whitespace checks passed.

The [18-requirement matrix](../REQUIREMENTS_CHECKLIST.md) still maps each mechanism
to its code and tests. Required graph/routing, allocation/scheduling, construction,
events/repair, forecasting, uncertainty, three technique families, modified
heuristics, complexity, scaling and budget controls are present within their
stated assumptions. UI visibility was a real gap and is now addressed; supporting
a feature is distinct from proving strong quality on every hidden case.

Remaining limitations: synthetic score/model calibration; no global optimality;
possible lost opportunities from K=1 or donor filtering; initial unassigned jobs
are not universally retried after every restoration; large-scale full-event and
uncertainty combinations are not exhaustively benchmarked. The official hidden
input adapter and competition coefficients remain externally unspecified.

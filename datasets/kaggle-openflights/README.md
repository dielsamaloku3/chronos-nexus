# Kaggle / OpenFlights scenario (100 airports)

Sources, both published by OpenFlights on Kaggle and retrieved 7 December 2026:

- Routes: https://www.kaggle.com/datasets/open-flights/flight-route-database
  (`routes.csv`, SHA-256 `6D6B30CB…4BEDB`, identical to the 19 November 2026 snapshot)
- Airports: https://www.kaggle.com/datasets/open-flights/airports-train-stations-and-ferry-terminals
  (`airports-extended.csv`, coordinates of every airport)
- Original database and schema: https://openflights.org/data.php

This is a historical route network, not current flight schedules.

## Attribution and database license

Contains information from OpenFlights, obtained through its Kaggle datasets.
This derived database is made available under the Open Database License (ODbL) 1.0:
https://opendatacommons.org/licenses/odbl/1-0/
Individual contents are subject to the Database Contents License (DbCL) 1.0:
https://opendatacommons.org/licenses/dbcl/1-0/
This notice applies to this dataset; it does not relicense the project source code.

## Transformation

The routes CSV has 67,663 rows. Missing/nonpositive endpoint IDs and self-loops
remove 424 rows; collapsing repeated directed airport pairs removes 29,966 rows,
leaving 37,273 unique directed pairs (every endpoint has coordinates). The number
of distinct airlines on each pair is kept. The 100 airports with the highest total
unique degree (ties by numeric ID) and their induced subgraph, 3,940 routes, are
selected. No connectivity guarantee is imposed. `airport-mapping.csv` keeps the
original IDs, codes, names, cities, countries and coordinates; `provenance.json`
records both source SHA-256 checksums.

| Value | Origin |
|---|---|
| Airports, directed connections, names, coordinates (`location-details.csv`: x = longitude, y = latitude) | Observed |
| Route distance (km) | Observed: great-circle (haversine, R = 6371 km) distance between the real airports |
| Route capacity | Observed: 100 cargo units per airline flying the pair |
| Travel time, fuel, risk, reliability | Derived from distance: 0.5 h + km/800; km/100; risk 0.005 + km/200,000 (at most 0.2); reliability 0.999 − km/1,000,000 (at least 0.9) |
| Population, food production and consumption, importance | Derived from connectivity d: population 1,000·d, consumption 3·d/day, production d/day, importance 1 + log10(d) |
| Initial food stock | Simulated: 2–8 days of consumption, varied by airport ID; storage at least 30·d |
| Missions, ships | Simulated: the first 50 routes in endpoint order define 20-unit food missions (deadline 120 h); 10 ships at the first ten mission origins, capacity 100, fuel 1,000, speed 1, cost 2/h |
| Disruptions | Simulated, deterministic: the busiest airport (1%) loses every route from hour 24 to 48 (`route-events.csv`), the longest 1% of routes get risk 0.2 from hour 72, every 20th airport loses 60% of its food production at hour 36 (`events.csv`) |

With a 5-day forecast the program finds 38 predicted shortages and plans 241
supply missions in addition to the 50 given ones.

## Reproduce from the repository root

Requires Node.js 18+ for downloading, PowerShell for conversion, and the built C++ executable.

```powershell
node ./tools/Download-KaggleRoutes.mjs ./work/kaggle
Expand-Archive ./work/kaggle/routes.zip ./work/kaggle/raw -Force
Expand-Archive ./work/kaggle/airports.zip ./work/kaggle/raw -Force
./tools/Import-KaggleRoutes.ps1 -RoutesCsv ./work/kaggle/raw/routes.csv -AirportsCsv ./work/kaggle/raw/airports-extended.csv -OutputDirectory ./work/kaggle/converted -Events
```

Without `-AirportsCsv` the importer produces the older fixture, in which every route
has the same fictional values. The API may change or require authentication in
future; compare `provenance.json`'s checksums before claiming exact reproduction.
The converted snapshot is included, so no network access is needed to run it:

```powershell
./Run-Chronos.ps1 -Scenario Kaggle
```

Verified run (launcher settings, `auto` chooses the hybrid): Q 62.84, 214 missions
completed, 32 failed, 368 events handled, 0.26 s, 8.9 MiB. The older run with uniform
route values is retained in `docs/experiments/kaggle-openflights.csv` as history.

# Full Kaggle / OpenFlights network

Contains information from OpenFlights, obtained through the Kaggle datasets
[Flight Route Database](https://www.kaggle.com/datasets/open-flights/flight-route-database)
and [Airports, Train Stations, and Ferry Terminals](https://www.kaggle.com/datasets/open-flights/airports-train-stations-and-ferry-terminals).
[Original database](https://openflights.org/data.php). Retrieved 7 December 2026;
this is a historical network, not current flight schedules.

This derived database is available under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
Individual contents use [DbCL 1.0](https://opendatacommons.org/licenses/dbcl/1-0/).
This notice applies to the dataset, not the project source code.

All **3,330 valid airports and 37,273 unique directed connections** are retained.
Of 67,663 source rows, 424 invalid/self rows are removed and 29,966 duplicate
directed pairs are collapsed (their airline count is kept). Every endpoint has
coordinates. The source SHA-256 checksums, cleaning counts and transformation are
recorded in `provenance.json`; `airport-mapping.csv` preserves original IDs, codes,
names and coordinates.

The values are built exactly as in the [100-airport scenario](../kaggle-openflights/README.md):
real great-circle distances (1 km to 16,082 km, median 1,146 km), capacity from
the airlines per connection, time/fuel/risk/reliability derived from distance,
demand derived from connectivity, and simulated food stocks. With a 5-day
forecast the program plans 1,098 supply missions.

There are 5,000 simulated 20-unit food missions with deadline 120 hours. Mission
`i` (zero-based) takes edge `floor(i * 37273 / 5000)` from the directed edges
sorted by original endpoint IDs, a deterministic spread over the network. The
1,000 ships start at origins of evenly spaced missions, with capacity 100, fuel
1,000, speed 1 and operating cost 2/hour.

Disruptions (deterministic): the 33 busiest airports (1%) are closed from hour 24
to hour 48, which blocks and later restores 10,595 routes; the 372 longest routes
get risk 0.2 from hour 72; every 20th airport loses 60% of its food production at
hour 36; every 50th ship is grounded from hour 12 to hour 60. In total 21,748
events.

## Run and reproduce

```powershell
./Run-Chronos.ps1 -Scenario KaggleFull
```

Verified run (launcher settings): Q 64.64, 5,788 missions completed, 257 failed,
2,182 plans invalidated by the closures and 1,948 repaired, 3.2 s, 49 MiB.

No network access is needed to run the included CSV files. To reproduce conversion
(download instructions in the [100-airport scenario](../kaggle-openflights/README.md)):

```powershell
./tools/Import-KaggleRoutes.ps1 -RoutesCsv ./work/kaggle/raw/routes.csv -AirportsCsv ./work/kaggle/raw/airports-extended.csv -OutputDirectory ./work/kaggle/full -PlanetCount 0 -MissionCount 5000 -ShipCount 1000 -MissionSelection spread -Events
```

`-PlanetCount 0` includes all valid airports. Requests exceeding the observed
airport count are rejected instead of inventing real observations.

This complements the 100-airport scenario. The separate Extreme benchmark uses
**100,000 synthetic planets**, 1,500,000 routes, 20,000 ships and 100,000 missions;
it is not a 100,000-airport Kaggle dataset.

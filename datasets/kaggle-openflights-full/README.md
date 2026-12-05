# Full Kaggle / OpenFlights network

Contains information from OpenFlights, obtained through the
[Kaggle Flight Route Database](https://www.kaggle.com/datasets/open-flights/flight-route-database).
[Original database](https://openflights.org/data.php). Source snapshot retrieved
19 November 2026; this is a historical network, not current flight schedules.

This derived database is available under [ODbL 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
Individual contents use [DbCL 1.0](https://opendatacommons.org/licenses/dbcl/1-0/).
This notice applies to the dataset, not the project source code.

All **3,330 valid airports and 37,273 unique directed connections** are retained.
Of 67,663 source rows, 424 invalid/self rows are removed and 29,966 duplicate
directed pairs are collapsed. Airline-specific parallel connections are merged;
direction is preserved. No connectivity guarantee is imposed. The source SHA-256,
cleaning counts and transformation are recorded in `provenance.json`.
`airport-mapping.csv` preserves original IDs and codes.

Only identity and connectivity are observed. Route distance 10, travel time
2 hours, fuel 5, risk 0.01, capacity 500 and reliability 0.99 are fictional.
Every planet has population 1,000, food 1,000/storage 2,000, production 20/day and
consumption 30/day. These values are not inferred from airport traffic.

There are 5,000 simulated 20-unit food missions with deadline 120 hours. Mission
`i` (zero-based) takes edge `floor(i * 37273 / 5000)` from the directed edges
sorted by original endpoint IDs. This deterministic spread covers the sorted
network more widely than taking its first 5,000 edges; it is not random sampling.
The 1,000 ships start at origins of evenly spaced missions, with capacity 100,
fuel 1,000, speed 1 and operating cost 2/hour. Operational characteristics remain
simplified, so results do not establish performance on measured flight demand.

## Run and reproduce

From the repository root in PowerShell 7:

```powershell
./Run-Chronos.ps1 -Scenario KaggleFull
```

No network access is needed to run the included CSV files. To reproduce conversion
from the original `routes.csv` (download instructions in the smaller
[Kaggle fixture](../kaggle-openflights/README.md)):

```powershell
./tools/Import-KaggleRoutes.ps1 -RoutesCsv ./work/kaggle/raw/routes.csv -OutputDirectory ./work/kaggle/full -PlanetCount 0 -MissionCount 5000 -ShipCount 1000 -MissionSelection spread
```

`-PlanetCount 0` includes all valid airports. Requests exceeding the observed
airport count are rejected instead of inventing real observations. A changed
source download may yield different counts; compare the SHA-256 first.

This complements the 100-airport integration fixture. The separate Extreme
benchmark uses **100,000 synthetic planets**, 1,500,000 routes, 20,000 ships and
100,000 missions; it is not a 100,000-airport Kaggle dataset.

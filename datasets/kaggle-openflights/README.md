# Kaggle / OpenFlights scenario

Source: https://www.kaggle.com/datasets/open-flights/flight-route-database
Original database and schema: https://openflights.org/data.php
Retrieved 19 November 2026. This is a historical route network, not current flight schedules.

## Attribution and database license

Contains information from OpenFlights, obtained through its Kaggle dataset.
This derived database is made available under the Open Database License (ODbL) 1.0:
https://opendatacommons.org/licenses/odbl/1-0/
Individual contents are subject to the Database Contents License (DbCL) 1.0:
https://opendatacommons.org/licenses/dbcl/1-0/
This notice applies to this dataset; it does not relicense the project source code.

## Transformation

The original CSV has 67,663 rows. Missing/nonpositive endpoint IDs and self-loops
remove 424 rows; collapsing repeated directed airport pairs removes 29,966 rows.
There are 37,273 unique directed pairs before selection. Airline-specific parallel
connections become one edge; direction is preserved. Select 100 airports by total
unique incoming/outgoing degree, breaking ties by numeric ID. Keep their induced
subgraph: 3,940 routes. No connectivity guarantee is imposed. airport-mapping.csv
preserves original IDs/codes; provenance.json records the source SHA-256 checksum.

Only airport identity and connectivity come from Kaggle. Every edge has fictional
simulation distance 10, travel time 2 hours, fuel 5, risk 0.01, capacity 500 and
reliability 0.99. These are not measured flight characteristics. Planets have
population 1,000, food 1,000/storage 2,000, production 20/day, consumption 30/day.
The first 50 edges in numeric endpoint order define 20-unit food missions, deadline
120 hours. Ten ships start at the first ten mission origins, capacity 100, fuel
1,000, speed 1 and operating cost 2/hour. The selection biases toward hubs and
missions are deliberately simple; this is an integration fixture, not a random
sample or evidence of general algorithm quality. It does not replace the required
Small/Medium/Large/Extreme benchmark dimensions.

## Reproduce from the repository root

Requires Node.js 18+ for downloading, PowerShell for conversion, and the built C++ executable.

```powershell
node ./tools/Download-KaggleRoutes.mjs ./work/kaggle
Expand-Archive ./work/kaggle/routes.zip ./work/kaggle/raw -Force
./tools/Import-KaggleRoutes.ps1 -RoutesCsv ./work/kaggle/raw/routes.csv -OutputDirectory ./work/kaggle/converted
./build/chronos_nexus.exe --dataset ./work/kaggle/converted --until-hours 240 --summary --report ./work/kaggle/report.csv
```

The API may change or require authentication in future. Current downloads can
change; compare provenance.json's input SHA-256 with the committed snapshot before
claiming exact reproduction. The converted CSV snapshot is included here so it
can be run without network access:

```powershell
./build/chronos_nexus.exe --dataset ./datasets/kaggle-openflights --until-hours 240 --summary
```

Verified run: 50 completed, 0 failed, 1,000 delivered, 450 fuel consumed, 900 modeled
distance units, 180 flight hours, 360 operating cost. Raw timing is retained in
`docs/experiments/kaggle-openflights.csv`; one run is not a performance comparison.

# Input and output format

`chronos_nexus --dataset DIRECTORY` reads a directory of UTF-8 CSV files. The four
base files are required, even when a table has no data rows. All other files are
optional. Headers below must match exactly, including column order and case.
Quoted single-line fields, doubled quotes, UTF-8 BOM, CRLF/LF and empty lines are
supported. Embedded newlines and comments are not supported.

IDs and integer quantities are unsigned 64-bit integers. Other numeric fields
must be finite and nonnegative, except coordinates, which may be negative.
Probabilities are in `[0,1]`; Boolean fields are exactly `0` or `1`. Duplicate
IDs, unknown references, invalid probabilities, excess stored quantities/fuel,
and malformed CSV fail with a diagnostic and nonzero exit code. Resource names
are `Food`, `Water`, `Energy`, `Fuel`, `Medicine`, `RareMinerals`, and
`ConstructionMaterials`. Time is simulation hours; resource rates and facility
construction time use days. Distance, cargo, fuel and money use abstract units.

## Required files

### planets.csv

```csv
id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day
```

Creates initial locations and their Food stock. `food <= storage`. Kind defaults
to planet, coordinates/technology/defense to zero. Population is an integer.

### routes.csv

```csv
id,from,to,distance,travel_hours,fuel,risk,capacity,reliability
```

Directed edges; both endpoints must exist initially. Parallel edges with distinct
IDs are permitted. Routes default to available, non-wormhole. Capacity is total
loaded cargo reserved over the planning window, not throughput per hour.

### spacecraft.csv

```csv
id,location,cargo_capacity,fuel_capacity,fuel,speed,available_at,reliability,operating_cost_per_hour
```

Location must exist; `fuel <= fuel_capacity`; `speed > 0`. Speed is a multiplier:
2 halves route travel time without halving fuel or distance. Capabilities and
fleet ID default to zero. Operating cost is charged per flight hour.

### missions.csv

```csv
id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability
```

Initial missions are known at time zero. Endpoints must exist. Priority and
importance may be real numbers. Reliability is a minimum accepted product of
ship, empty approach and loaded route reliabilities. Required capabilities
default to zero. These are indivisible cargo jobs; a generated supply job may
contain a smaller amount than the entire predicted shortage.

## Additional initial state

### resources.csv

```csv
planet,resource,stored,capacity,production_per_day,consumption_per_day
```

Adds a resource or replaces the initial Food definition. At most one row per
planet/resource; `stored <= capacity`. Resources absent from a location are not
implicitly created by deliveries. An initial Food definition exists even if all
its quantities are zero.

### location-details.csv

```csv
id,kind,x,y,technology,defense
```

`kind` is `planet`, `colony` or `station`. Metadata references an existing initial
location and occurs at most once per ID. Kind and coordinates describe the
location; routing follows the explicit weighted edges rather than geometry.

### ship-details.csv

```csv
id,capabilities,fleet
```

Capabilities are a bitmask. A mission requiring mask 3 needs both bits 1 and 2;
a ship with mask 7 qualifies. The condition is
`(ship.capabilities & mission.requiredCapabilities) == mission.requiredCapabilities`.
Fleet ID groups ships descriptively; ships are scheduled individually.

### mission-details.csv

```csv
id,required_capabilities
```

Adds a bitmask to an existing initial mission. Released missions carry it in
their own event row.

### route-details.csv

```csv
id,wormhole,available
```

Adds Boolean metadata to an existing route. Wormholes use the same route model;
collapse is represented by a timed block event.

### route-uncertainty.csv

```csv
id,max_delay_fraction,max_early_fraction
```

Travel-time range of an existing route: it takes between
`travel_hours*(1-max_early_fraction)` and `travel_hours*(1+max_delay_fraction)`,
with `travel_hours` the expected (nominal) time. For example 10 h with
`0.5,0.2` means "expected 10 h, possible 8-15 h"; the route's `reliability`
gives its failure chance. `max_delay_fraction` is in [0,10] and
`max_early_fraction` in [0,0.9]. The early column is optional: the older
two-column file `id,max_delay_fraction` still loads (no early arrivals).
Planning uses the late bound for robust deadlines; the stress test samples
each route's time uniformly in the whole range.

### resource-details.csv

```csv
planet,resource,importance
```

Importance defaults to 1 and must be finite/nonnegative. It scales the priority
and importance of initial forecast-generated supply missions. Full-score
resource security still aggregates raw resource units, as documented in README.

### facilities.csv

```csv
id,planet,type,cost,construction_days,resource,production_gain,population_gain,energy_gain,strategic_gain
```

`cost`, `construction_days` and `population_gain` are integers. Population gain
must not exceed `2^53-1` because the utility model stores it as a double.
`type` is a descriptive label. Positive production gain requires existing storage
for `resource`; positive energy gain requires Energy storage. Gain is added per
day at completion. Buildings start at hour zero; candidates beyond an explicit
simulation horizon are excluded. Selection requires `--construction-budget`.

### facility-details.csv

```csv
id,technology_gain,defense_gain
```

Nonnegative gains for an existing facility; applied at its completion time.

## Timed events

Use an explicit `--until-hours` covering every supplied event and planned arrival.
Rows need not be sorted. New objects remain absent from the initial planning
graph until release. References to new locations/routes are valid only at or
after their release. IDs of future missions are reserved to avoid collisions
with generated jobs; their operational contents are not given to the planner.

Event severity is carried by each event's value rather than a separate column:
the new rate or production factor (`events.csv`, e.g. `0.4` for a 60% drop), the
new risk in `[0,1]` (`route-events.csv`), the failure duration
(`ship-events.csv`), the new population, or the released mission's priority and
importance. Each row names its time, type and affected object.

### events.csv

```csv
time_hours,type,planet,resource,value
```

Types: `set_production`, `set_consumption`, `scale_production`. The first two set
the daily rate; scaling multiplies current production. A 60% reduction uses
`scale_production` with value `0.4`. Rates changed while a resource is unavailable
are preserved for reopening. Targets must already have that resource.

### route-events.csv

```csv
time_hours,type,route,value
```

Types: `block`, `restore`, `risk`. Value must be in `[0,1]`; only `risk` uses it.
Use zero for block/restore. Collapse and pirate blockade are both modeled as
unavailability; they do not have separate combat mechanics.

### ship-events.csv

```csv
time_hours,type,ship,until_hours
```

Types: `destroy`, `fail_until`, `restore`. `fail_until` requires an until time no
earlier than failure and makes the ship unavailable until then. `restore` sets
availability to its event time; destroyed ships cannot be repaired/restored.
The until field is ignored for destroy/restore but must still be numeric.

### population-events.csv

```csv
time_hours,planet,population
```

Sets absolute population. Existing demand is scaled by new/previous expected
population when the previous value is positive; no per-capita rate is inferred
from a zero population. Life-support exposure is settled before replacement.

### colony-events.csv

```csv
time_hours,id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day
```

Adds a new colony with Food storage. The CSV format initializes its other
metadata to defaults; the C++ API accepts a full Planet. Population/resource
events can target the colony after release. Routes must be added separately.

### route-additions.csv

```csv
time_hours,id,from,to,distance,travel_hours,fuel,risk,capacity,reliability
```

Adds a new available directed route. Both endpoints must be released by that
time; a colony and its connecting route may be released simultaneously.

### mission-events.csv

```csv
time_hours,id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability,required_capabilities
```

Releases an urgent or ordinary mission. Deadline must be no earlier than release.
ID must differ from all initial and other released mission IDs. The executor
tries to insert it using free ships and current reservations.

### resource-availability.csv

```csv
time_hours,planet,resource,available
```

Zero quarantines the stock: stored units are held aside, production/access stop,
and consumption continues as unmet demand. One restores held stock and current
production. Pickups and arrivals cannot use unavailable stock. Reopening can
trigger a preventive supply response.

At equal time, processing order is: colony additions, route additions,
population changes, resource availability, ship changes, mission releases,
route changes, rate changes, construction, mission stages, then supply responses.
This makes event ordering explicit; a newly released job does not assume a
same-time arrival has already freed its ship.

## Output files

`--report FILE` writes one header and one statistics row. `--plan-output DIR`
writes these tables, including empty headers where no corresponding decision
exists. Output resource types use codes 0–6 in the resource-name order above.

| File | Meaning |
|---|---|
| missions.csv | One row per initial/generated/released job; latest assignment, full route IDs separated by semicolons, completed/failed/unscheduled status and failure reason |
| resources.csv | Final stocks/rates and days until depletion at those final rates; `inf` means no depletion under constant rates |
| population.csv | Expected survivors, floored integer population, technology and defense |
| spacecraft.csv | Final location, fuel, availability, destruction flag, capability mask and fleet ID |
| construction.csv | Selected facilities, cost, completion hours and completed flag |
| forecasts.csv | Initial forecast rows when `--forecast-days` is enabled |
| replanning.csv | Successful event replacement/response assignments; mission failures are also explained in missions.csv |
| score.csv | Full civilization score, quality and six positive component values |
| convergence.csv | Incumbent score per hybrid evaluation; empty for greedy |

A failed mission can retain an earlier planned assignment in the export. Its
status determines execution success; a listed route alone is not proof of a
delivery. `assigned` in the summary counts distinct missions ever assigned;
`unscheduled` counts never-assigned jobs, some of which can also have a failed
event-insertion outcome.

The Windows supervisor additionally writes `budget-status.json`, captured stdout
and stderr, and an explicitly empty `fallback-plan.json`. On an interrupted or
failed run, inspect status before using any partial CSVs from the child.


### Initial forecast search counters

The report appends `forecast_search_nodes`, `forecast_candidates` and
`forecast_stop`. Above 1,000 planets these describe the separately bounded
initial shortage donor search. `disabled` means no forecast option was supplied;
`complete` means no shared cap stopped it (nearby-donor pruning still applies);
`nodes`, `candidates`, `time` identify exhaustion. These counters are separate
from scheduler and reactive-repair counters.

### Competition score columns

The report ends with `competition_score`, `score_alpha`, `score_beta`,
`score_gamma`, `score_delta` and `operational_cost_index`. With
`--score-weights A,B,G,D` the score is `A*Q - B*T - G*M - D*R`: Q is
`civilization_quality`, T the total run time in seconds, M the peak resident
memory in MiB and R `operational_cost_index` (0-100, the mean of the bounded
transport-cost, fuel and risk terms). The default weights `1,0,0,0` give
`competition_score = civilization_quality`. Weights must be four finite
nonnegative numbers.

`mission_success` (J, the completed share of mission utility) and
`quality_penalty` (the sum of the cost, fuel, energy, waste, risk and failure
penalty terms) complete the civilization components, so
`civilization_quality = 30*survival_rate + 25*resource_security +
10*economic_growth + 10*scientific_progress + 10*territorial_expansion +
15*mission_success - quality_penalty`. The weight-sensitivity experiment
re-weights these columns.

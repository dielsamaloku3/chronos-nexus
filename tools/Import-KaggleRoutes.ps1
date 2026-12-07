param(
    [Parameter(Mandatory=$true)][string]$RoutesCsv,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    # OpenFlights airports-extended.csv (Kaggle "Airports, Train Stations, and
    # Ferry Terminals"). With it, routes get real great-circle distances and the
    # values derived from them; without it, every route gets the same fictional
    # values (the original integration fixture).
    [string]$AirportsCsv = '',
    [ValidateRange(0,100000)][int]$PlanetCount=100,
    [ValidateRange(1,50000)][int]$MissionCount=50,
    [ValidateRange(1,10000)][int]$ShipCount=10,
    [ValidateSet('first','spread')][string]$MissionSelection='first',
    # Adds deterministic disruptions on the real network (needs -AirportsCsv):
    # hub closures, food production drops and ship failures.
    [switch]$Events
)
$ErrorActionPreference='Stop'
$invariant=[Globalization.CultureInfo]::InvariantCulture
function Format-Number([double]$value){$value.ToString('0.####',$invariant)}
function Format-Field([string]$text){'"'+$text.Replace('"','""')+'"'}
if($Events -and !$AirportsCsv){throw '-Events needs -AirportsCsv: disruptions are placed on the real network'}

# Airport coordinates (no header row; "\N" marks a missing value).
$airports=@{}
if($AirportsCsv){
    $header='id','name','city','country','iata','icao','latitude','longitude','altitude','timezone','dst','tz','type','source'
    foreach($row in Import-Csv -LiteralPath $AirportsCsv -Header $header){
        $id=0; $lat=0.0; $lon=0.0
        if(-not [int]::TryParse($row.id,[ref]$id) -or $id -le 0) {continue}
        if(-not [double]::TryParse($row.latitude,[Globalization.NumberStyles]::Float,$invariant,[ref]$lat) -or
           -not [double]::TryParse($row.longitude,[Globalization.NumberStyles]::Float,$invariant,[ref]$lon) -or
           [Math]::Abs($lat) -gt 90 -or [Math]::Abs($lon) -gt 180) {continue}
        $airports[$id]=[pscustomobject]@{latitude=$lat;longitude=$lon;name=$row.name;city=$row.city;country=$row.country}
    }
    if($airports.Count -eq 0){throw 'No airport coordinates found'}
}
# Great-circle distance in km (haversine, mean Earth radius 6371 km).
function Get-Kilometres($from,$to){
    $rad=[Math]::PI/180
    $dLat=($to.latitude-$from.latitude)*$rad; $dLon=($to.longitude-$from.longitude)*$rad
    $h=[Math]::Pow([Math]::Sin($dLat/2),2)+[Math]::Cos($from.latitude*$rad)*[Math]::Cos($to.latitude*$rad)*[Math]::Pow([Math]::Sin($dLon/2),2)
    2*6371*[Math]::Asin([Math]::Min(1.0,[Math]::Sqrt($h)))
}

$rows=Import-Csv -LiteralPath $RoutesCsv
if(-not $rows){throw 'Empty route dataset'}
foreach($column in @('source airport id','destination airport id','source airport','destination apirport')){
    if($rows[0].PSObject.Properties.Name -notcontains $column){throw "Missing Kaggle column: $column"}
}
$edges=@{}; $codes=@{}; $degree=@{}; $invalid=0; $duplicates=0; $missingCoordinates=0
foreach($row in $rows){
    $a=0; $b=0
    if(-not [int]::TryParse($row.'source airport id',[ref]$a) -or -not [int]::TryParse($row.'destination airport id',[ref]$b) -or $a -le 0 -or $b -le 0 -or $a -eq $b){$invalid++; continue}
    if($AirportsCsv -and (-not $airports.ContainsKey($a) -or -not $airports.ContainsKey($b))){$missingCoordinates++; continue}
    $key="$a/$b"
    if($edges.ContainsKey($key)){
        $duplicates++
        # Parallel connections are merged; the number of airlines flying the
        # pair is kept as an observed measure of its size.
        [void]$edges[$key].airlines.Add($row.'airline ID')
        continue
    }
    $airlines=[Collections.Generic.HashSet[string]]::new(); [void]$airlines.Add($row.'airline ID')
    $edges[$key]=[pscustomobject]@{a=$a;b=$b;airlines=$airlines}
    $codes[$a]=$row.'source airport'; $codes[$b]=$row.'destination apirport'
    foreach($id in @($a,$b)){if(-not $degree.ContainsKey($id)){$degree[$id]=0}; $degree[$id]++}
}
if($PlanetCount -eq 0){$PlanetCount=$degree.Count}
if($PlanetCount -lt 2 -or $degree.Count -lt $PlanetCount){throw "Requested $PlanetCount airports, but the source contains $($degree.Count) valid connected airports. Use -PlanetCount 0 for all; synthetic Extreme data is generated separately."}
# Fixed degree ranking, then numeric ID, makes selection deterministic.
$ids=@($degree.Keys | Sort-Object @{Expression={$degree[$_]};Descending=$true}, @{Expression={[int]$_}} | Select-Object -First $PlanetCount)
$map=@{}; for($i=0;$i -lt $ids.Count;$i++){$map[$ids[$i]]=$i+1}
$selected=@($edges.Values | Where-Object {$map.ContainsKey($_.a) -and $map.ContainsKey($_.b)} | Sort-Object a,b)
if($selected.Count -lt $MissionCount){throw 'Not enough selected routes for distinct missions'}
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$utf8=New-Object System.Text.UTF8Encoding($false)
function Write-Lines($name,$lines){[IO.File]::WriteAllLines((Join-Path $OutputDirectory $name),[string[]]$lines,$utf8)}

$planets=@('id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day')
$details=@('id,kind,x,y,technology,defense')
foreach($id in $ids){
    $n=$map[$id]
    if(!$AirportsCsv){$planets+="$n,Airport-$id,1000,1,1000,2000,20,30"; continue}
    # Simulated demand scaled by the observed connectivity d: busier airports
    # serve larger populations (1,000 per connection) that eat 3 food per
    # connection per day and produce a third of it. Initial stock covers
    # 2-8 days, varied deterministically by airport ID, so the 5-day forecast
    # finds real shortages to supply.
    $d=$degree[$id]; $airport=$airports[$id]
    $consumption=3*$d; $production=$d; $stored=$consumption*(2+($id % 7)); $storage=[Math]::Max($stored,30*$d)
    $name="$($codes[$id]) $($airport.city)"
    $importance=Format-Number (1+[Math]::Log10($d))
    $planets+="$n,$(Format-Field $name),$(1000*$d),$importance,$stored,$storage,$production,$consumption"
    # x = longitude, y = latitude, in degrees.
    $details+="$n,planet,$(Format-Number $airport.longitude),$(Format-Number $airport.latitude),0,0"
}
$mapping=@('planet_id,openflights_airport_id,airport_code')
if($AirportsCsv){$mapping=@('planet_id,openflights_airport_id,airport_code,name,city,country,latitude,longitude')}
foreach($id in $ids){
    $line="$($map[$id]),$id,$($codes[$id])"
    if($AirportsCsv){
        $airport=$airports[$id]
        $line+=",$(Format-Field $airport.name),$(Format-Field $airport.city),$(Format-Field $airport.country),$(Format-Number $airport.latitude),$(Format-Number $airport.longitude)"
    }
    $mapping+=$line
}

$routes=[Collections.Generic.List[string]]::new()
$routes.Add('id,from,to,distance,travel_hours,fuel,risk,capacity,reliability')
$kilometres=@{}
for($i=0;$i -lt $selected.Count;$i++){
    $edge=$selected[$i]; $n=$i+1; $a=$map[$edge.a]; $b=$map[$edge.b]
    if(!$AirportsCsv){
        # All weights are fictional simulation values; topology alone is observed.
        $routes.Add("$n,$a,$b,10,2,5,0.01,500,0.99")
        continue
    }
    # Distance is observed (great circle between the real airports); the rest
    # follows from it: 0.5 h ground time plus 800 km/h cruise, 1 fuel unit per
    # 100 km, risk growing and reliability falling with flight length, and
    # capacity 100 cargo units per airline that flies the pair.
    $km=Get-Kilometres $airports[$edge.a] $airports[$edge.b]
    $kilometres[$n]=$km
    $hours=0.5+$km/800; $fuel=$km/100
    $risk=[Math]::Min(0.2,0.005+$km/200000.0); $reliability=[Math]::Max(0.9,0.999-$km/1000000.0)
    $capacity=100*$edge.airlines.Count
    $routes.Add("$n,$a,$b,$(Format-Number $km),$(Format-Number $hours),$(Format-Number $fuel),$(Format-Number $risk),$capacity,$(Format-Number $reliability)")
}
$missions=@('id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability')
$ships=@('id,location,cargo_capacity,fuel_capacity,fuel,speed,available_at,reliability,operating_cost_per_hour')
$missionOrigins=[Collections.Generic.List[int]]::new()
for($i=0;$i -lt $MissionCount;$i++){
    $index=$i
    if($MissionSelection -eq 'spread'){$index=[int][Math]::Floor([double]$i*$selected.Count/$MissionCount)}
    $edge=$selected[$index]; $n=$i+1; $a=$map[$edge.a]; $b=$map[$edge.b]
    $missions+="$n,$a,$b,Food,20,120,1,1,0"
    $missionOrigins.Add($a)
}
$actualShips=[Math]::Min($ShipCount,$MissionCount)
for($i=0;$i -lt $actualShips;$i++){
    $index=$i
    if($MissionSelection -eq 'spread'){$index=[int][Math]::Floor([double]$i*$MissionCount/$actualShips)}
    $n=$i+1;$a=$missionOrigins[$index]
    $ships+="$n,$a,100,1000,1000,1,0,1,2"
}
Write-Lines 'planets.csv' $planets; Write-Lines 'routes.csv' $routes
Write-Lines 'missions.csv' $missions; Write-Lines 'spacecraft.csv' $ships
Write-Lines 'airport-mapping.csv' $mapping
if($AirportsCsv){Write-Lines 'location-details.csv' $details}

$eventCounts=[ordered]@{}
if($Events){
    # Weather closure: the busiest 1% of airports (at least one) lose every
    # route touching them from hour 24 to hour 48.
    $hubs=[Math]::Max(1,[int][Math]::Floor($ids.Count/100))
    $closed=@{}; for($i=1;$i -le $hubs;$i++){$closed[$i]=$true}
    $routeEvents=@('time_hours,type,route,value')
    for($i=0;$i -lt $selected.Count;$i++){
        $edge=$selected[$i]
        if($closed.ContainsKey($map[$edge.a]) -or $closed.ContainsKey($map[$edge.b])){
            $routeEvents+="24,block,$($i+1),0"; $routeEvents+="48,restore,$($i+1),0"
        }
    }
    # Storm risk on the longest 1% of routes from hour 72.
    $longest=@($kilometres.Keys | Sort-Object @{Expression={$kilometres[$_]};Descending=$true}, @{Expression={$_}} |
        Select-Object -First ([Math]::Max(1,[int][Math]::Floor($selected.Count/100))))
    foreach($route in $longest){$routeEvents+="72,risk,$route,0.2"}
    # Harvest failure: every 20th airport by rank loses 60% of its food production at hour 36.
    $resourceEvents=@('time_hours,type,planet,resource,value')
    for($n=20;$n -le $ids.Count;$n+=20){$resourceEvents+="36,scale_production,$n,Food,0.4"}
    # Breakdowns: every 50th ship is grounded from hour 12 to hour 60.
    $shipEvents=@('time_hours,type,ship,until_hours')
    for($n=50;$n -le $actualShips;$n+=50){$shipEvents+="12,fail_until,$n,60"}
    Write-Lines 'route-events.csv' $routeEvents; Write-Lines 'events.csv' $resourceEvents; Write-Lines 'ship-events.csv' $shipEvents
    $eventCounts=[ordered]@{closed_hubs=$hubs;route_events=$routeEvents.Count-1;resource_events=$resourceEvents.Count-1;ship_events=$shipEvents.Count-1}
}

$manifest=[ordered]@{
    source='https://www.kaggle.com/datasets/open-flights/flight-route-database'
    upstream='https://openflights.org/data.php'
    license='ODbL 1.0; individual contents DbCL 1.0'
    sha256=(Get-FileHash -LiteralPath $RoutesCsv -Algorithm SHA256).Hash
    input_rows=$rows.Count; invalid_or_self_rows=$invalid; duplicate_directed_pairs=$duplicates
    unique_directed_pairs=$edges.Count; selected_planets=$ids.Count; selected_routes=$selected.Count
    missions=$MissionCount; spacecraft=$actualShips; mission_selection=$MissionSelection
    selection='Top airports by total unique directed degree; ties by numeric airport ID; induced directed subgraph'
}
if($AirportsCsv){
    $manifest.airports_source='https://www.kaggle.com/datasets/open-flights/airports-train-stations-and-ferry-terminals'
    $manifest.airports_sha256=(Get-FileHash -LiteralPath $AirportsCsv -Algorithm SHA256).Hash
    $manifest.routes_without_coordinates=$missingCoordinates
    $manifest.observed='Airport IDs, codes, names and coordinates; directed connectivity; great-circle distance; airlines per connection'
    $manifest.derived='Travel time (0.5 h + km/800), fuel (km/100), risk and reliability (from distance), capacity (100 per airline), population and food rates (from connectivity)'
    $manifest.simulated='Food stocks (2-8 days, by airport ID), spacecraft, missions and disruptions'
    foreach($key in $eventCounts.Keys){$manifest[$key]=$eventCounts[$key]}
} else {
    $manifest.observed='Airport IDs/codes and directed connectivity only; historical network'
    $manifest.simulated='Population, food stocks/rates, importance, distance, time, fuel, risk, reliability, capacities, spacecraft and missions'
}
$manifest | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $OutputDirectory 'provenance.json') -Encoding UTF8
$manifest | ConvertTo-Json

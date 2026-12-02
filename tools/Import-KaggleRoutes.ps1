param(
    [Parameter(Mandatory=$true)][string]$RoutesCsv,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [ValidateRange(0,100000)][int]$PlanetCount=100,
    [ValidateRange(1,50000)][int]$MissionCount=50,
    [ValidateRange(1,10000)][int]$ShipCount=10,
    [ValidateSet('first','spread')][string]$MissionSelection='first'
)
$ErrorActionPreference='Stop'
$rows=Import-Csv -LiteralPath $RoutesCsv
if(-not $rows){throw 'Empty route dataset'}
foreach($column in @('source airport id','destination airport id','source airport','destination apirport')){
    if($rows[0].PSObject.Properties.Name -notcontains $column){throw "Missing Kaggle column: $column"}
}
$edges=@{}; $codes=@{}; $degree=@{}; $invalid=0; $duplicates=0
foreach($row in $rows){
    $a=0; $b=0
    if(-not [int]::TryParse($row.'source airport id',[ref]$a) -or -not [int]::TryParse($row.'destination airport id',[ref]$b) -or $a -le 0 -or $b -le 0 -or $a -eq $b){$invalid++; continue}
    $key="$a/$b"
    if($edges.ContainsKey($key)){$duplicates++; continue}
    $edges[$key]=[pscustomobject]@{a=$a;b=$b}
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
$mapping=@('planet_id,openflights_airport_id,airport_code')
foreach($id in $ids){$n=$map[$id]; $planets+="$n,Airport-$id,1000,1,1000,2000,20,30"; $mapping+="$n,$id,$($codes[$id])"}
$routes=[Collections.Generic.List[string]]::new()
$routes.Add('id,from,to,distance,travel_hours,fuel,risk,capacity,reliability')
$missions=@('id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability')
$ships=@('id,location,cargo_capacity,fuel_capacity,fuel,speed,available_at,reliability,operating_cost_per_hour')
for($i=0;$i -lt $selected.Count;$i++){
    $edge=$selected[$i]; $n=$i+1; $a=$map[$edge.a]; $b=$map[$edge.b]
    # All weights are fictional simulation values; topology alone is observed.
    $routes.Add("$n,$a,$b,10,2,5,0.01,500,0.99")
}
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
$manifest=[ordered]@{
    source='https://www.kaggle.com/datasets/open-flights/flight-route-database'
    upstream='https://openflights.org/data.php'
    license='ODbL 1.0; individual contents DbCL 1.0'
    sha256=(Get-FileHash -LiteralPath $RoutesCsv -Algorithm SHA256).Hash
    input_rows=$rows.Count; invalid_or_self_rows=$invalid; duplicate_directed_pairs=$duplicates
    unique_directed_pairs=$edges.Count; selected_planets=$ids.Count; selected_routes=$selected.Count
    missions=$MissionCount; spacecraft=$actualShips; mission_selection=$MissionSelection
    selection='Top airports by total unique directed degree; ties by numeric airport ID; induced directed subgraph'
    observed='Airport IDs/codes and directed connectivity only; historical network'
    simulated='Population, food stocks/rates, importance, distance, time, fuel, risk, reliability, capacities, spacecraft and missions'
}
$manifest | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $OutputDirectory 'provenance.json') -Encoding UTF8
$manifest | ConvertTo-Json

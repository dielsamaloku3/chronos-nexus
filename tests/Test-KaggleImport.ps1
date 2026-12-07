param([Parameter(Mandatory=$true)][string]$Executable)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$temp=Join-Path ([IO.Path]::GetTempPath()) ('chronos-kaggle-'+[Guid]::NewGuid())
New-Item -ItemType Directory $temp | Out-Null
@"
airline,airline ID, source airport, source airport id, destination apirport, destination airport id, codeshare, stops, equipment
XX,1,AAA,1,BBB,2,,0,X
XX,1,AAA,1,BBB,2,,0,X
XX,1,BBB,2,AAA,1,,0,X
XX,1,AAA,\N,BBB,2,,0,X
XX,1,AAA,1,AAA,1,,0,X
"@ | Set-Content "$temp/input.csv"
& "$root/tools/Import-KaggleRoutes.ps1" -RoutesCsv "$temp/input.csv" -OutputDirectory "$temp/a" -PlanetCount 2 -MissionCount 1 | Out-Null
& "$root/tools/Import-KaggleRoutes.ps1" -RoutesCsv "$temp/input.csv" -OutputDirectory "$temp/b" -PlanetCount 2 -MissionCount 1 | Out-Null
$m=Get-Content "$temp/a/provenance.json" -Raw | ConvertFrom-Json
if($m.selected_routes -ne 2 -or $m.invalid_or_self_rows -ne 2 -or $m.duplicate_directed_pairs -ne 1){throw 'Cleaning counts incorrect'}
foreach($file in Get-ChildItem "$temp/a"){
    if((Get-FileHash $file.FullName).Hash -ne (Get-FileHash "$temp/b/$($file.Name)").Hash){throw 'Import not deterministic'}
}
& $Executable --dataset "$temp/a" --until-hours 24 --summary --report "$temp/report.csv" | Out-Null
if($LASTEXITCODE -ne 0){throw 'Converted fixture rejected by application'}
$r=Import-Csv "$temp/report.csv"
if($r.completed -ne 1 -or $r.delivered -ne 20){throw 'Converted mission failed'}
@"
airline,airline ID, source airport, source airport id, destination apirport, destination airport id, codeshare, stops, equipment
XX,1,AAA,1,BBB,2,,0,X
XX,1,AAA,1,CCC,3,,0,X
XX,1,BBB,2,CCC,3,,0,X
XX,1,BBB,2,DDD,4,,0,X
XX,1,CCC,3,DDD,4,,0,X
XX,1,DDD,4,AAA,1,,0,X
"@ | Set-Content "$temp/full.csv"
foreach($folder in @('full-a','full-b')){
    & "$root/tools/Import-KaggleRoutes.ps1" -RoutesCsv "$temp/full.csv" -OutputDirectory "$temp/$folder" -PlanetCount 0 -MissionCount 3 -ShipCount 2 -MissionSelection spread | Out-Null
}
$full=Get-Content "$temp/full-a/provenance.json" -Raw | ConvertFrom-Json
if($full.selected_planets -ne 4 -or $full.selected_routes -ne 6 -or $full.missions -ne 3 -or $full.spacecraft -ne 2){throw 'Full-network dimensions incorrect'}
foreach($file in Get-ChildItem "$temp/full-a"){
    if((Get-FileHash $file.FullName).Hash -ne (Get-FileHash "$temp/full-b/$($file.Name)").Hash){throw 'Full-network import not deterministic'}
}
$missions=@(Import-Csv "$temp/full-a/missions.csv")
if(@($missions.origin | Sort-Object -Unique).Count -ne 3){throw 'Spread missions did not cover multiple origins'}
& $Executable --dataset "$temp/full-a" --until-hours 240 --summary --report "$temp/full-report.csv" | Out-Null
if($LASTEXITCODE -ne 0){throw 'Full-network fixture rejected by application'}
$fullReport=Import-Csv "$temp/full-report.csv"
if($fullReport.completed -ne 3){throw 'Full-network fixture missions failed'}
$rejected=$false
try{
    & "$root/tools/Import-KaggleRoutes.ps1" -RoutesCsv "$temp/full.csv" -OutputDirectory "$temp/oversized" -PlanetCount 100000 -MissionCount 1 | Out-Null
}catch{
    if($_.Exception.Message -notlike '*source contains 4*'){throw}
    $rejected=$true
}
if(!$rejected -or (Test-Path "$temp/oversized/planets.csv")){throw 'Oversized request must fail before writing a dataset'}
# Real coordinates: AAA (0,0), BBB (0,1), CCC (1,0); DDD has no coordinates,
# so its routes are dropped. One degree of arc is 111.19 km.
@"
1,"Alpha Airport","Alpha","Testland","AAA","XAAA",0,0,0,0,"U","UTC","airport","OurAirports"
2,"Beta Airport","Beta","Testland","BBB","XBBB",0,1,0,0,"U","UTC","airport","OurAirports"
3,"Gamma Airport","Gamma","Testland","CCC","XCCC",1,0,0,0,"U","UTC","airport","OurAirports"
4,"Delta Airport","Delta","Testland","DDD","XDDD",\N,\N,0,0,"U","UTC","airport","OurAirports"
"@ | Set-Content "$temp/airports.csv"
@"
airline,airline ID, source airport, source airport id, destination apirport, destination airport id, codeshare, stops, equipment
XX,1,AAA,1,BBB,2,,0,X
YY,2,AAA,1,BBB,2,,0,X
XX,1,BBB,2,CCC,3,,0,X
XX,1,CCC,3,AAA,1,,0,X
XX,1,AAA,1,DDD,4,,0,X
"@ | Set-Content "$temp/geo.csv"
foreach($folder in @('geo-a','geo-b')){
    & "$root/tools/Import-KaggleRoutes.ps1" -RoutesCsv "$temp/geo.csv" -AirportsCsv "$temp/airports.csv" -OutputDirectory "$temp/$folder" -PlanetCount 0 -MissionCount 3 -ShipCount 2 -Events | Out-Null
}
$geo=Get-Content "$temp/geo-a/provenance.json" -Raw | ConvertFrom-Json
if($geo.selected_planets -ne 3 -or $geo.selected_routes -ne 3 -or $geo.routes_without_coordinates -ne 1){throw 'Coordinate filtering incorrect'}
foreach($file in Get-ChildItem "$temp/geo-a"){
    if((Get-FileHash $file.FullName).Hash -ne (Get-FileHash "$temp/geo-b/$($file.Name)").Hash){throw 'Coordinate import not deterministic'}
}
$names=@{}; foreach($p in Import-Csv "$temp/geo-a/planets.csv"){$names[$p.id]=$p.name}
foreach($route in Import-Csv "$temp/geo-a/routes.csv"){
    $pair="$($names[$route.from])>$($names[$route.to])"
    $km=[double]$route.distance
    $expected=@{'AAA Alpha>BBB Beta'=111.1949;'BBB Beta>CCC Gamma'=157.2494;'CCC Gamma>AAA Alpha'=111.1949}[$pair]
    if($null -eq $expected -or [Math]::Abs($km-$expected) -gt 0.01){throw "Wrong great-circle distance for ${pair}: $km"}
    if([Math]::Abs([double]$route.travel_hours-(0.5+$km/800)) -gt 1e-3 -or [Math]::Abs([double]$route.fuel-$km/100) -gt 1e-3){throw "Time or fuel not derived from distance for $pair"}
    $airlines=if($pair -eq 'AAA Alpha>BBB Beta'){2}else{1}
    if([int]$route.capacity -ne 100*$airlines){throw "Capacity does not count airlines for $pair"}
}
if(@(Import-Csv "$temp/geo-a/location-details.csv").Count -ne 3 -or @(Import-Csv "$temp/geo-a/route-events.csv").Count -ne 5){throw 'Coordinates or hub closure events missing'}
& $Executable --dataset "$temp/geo-a" --until-hours 240 --forecast-days 5 --react-to-events --summary --report "$temp/geo-report.csv" | Out-Null
if($LASTEXITCODE -ne 0){throw 'Coordinate fixture rejected by application'}
Write-Output 'Kaggle import checks passed: cleaning, deterministic subset/full network, execution, oversized rejection, great-circle distances, airline capacity and events'

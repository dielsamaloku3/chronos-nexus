param([Parameter(Mandatory=$true)][string]$Executable)
$ErrorActionPreference = 'Stop'
# Windows PowerShell 5.1 turns native stderr captured with 2>&1 into
# terminating errors under 'Stop'; these checks rely on exit codes instead.
if ($PSVersionTable.PSVersion.Major -lt 7) { $ErrorActionPreference = 'Continue' }
$Executable = (Resolve-Path $Executable).Path
$testDirectory = Join-Path ([IO.Path]::GetTempPath()) ("chronos-test-" + [Guid]::NewGuid())
New-Item -ItemType Directory $testDirectory | Out-Null
@"
id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day
1,Donor,100,1,1000,2000,0,0
2,Recipient,100,10,25,600,0,25
"@ | Set-Content (Join-Path $testDirectory 'planets.csv')
@"
id,from,to,distance,travel_hours,fuel,risk,capacity,reliability
1,1,2,10,11,12,0,100,1
"@ | Set-Content (Join-Path $testDirectory 'routes.csv')
@"
id,location,cargo_capacity,fuel_capacity,fuel,speed,available_at,reliability,operating_cost_per_hour
1,1,100,100,100,1,0,1,1
"@ | Set-Content (Join-Path $testDirectory 'spacecraft.csv')
'id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability' |
    Set-Content (Join-Path $testDirectory 'missions.csv')
$output = & $Executable --dataset $testDirectory --forecast-days 5 2>&1
if ($LASTEXITCODE -ne 0 -or
    ($output -join "`n") -notmatch 'generated supply missions: 1' -or
    ($output -join "`n") -notmatch 'Assigned: 1 | unscheduled: 0' -or
    ($output -join "`n") -notmatch 'arrival 11 h | cargo 100') {
    throw "Forecast delivery regression: $output"
}
$output = & $Executable --dataset $testDirectory 2>&1
if ($LASTEXITCODE -ne 0 -or ($output -join "`n") -notmatch 'Assigned: 0 | unscheduled: 0') {
    throw "Baseline mode changed: $output"
}
$output = & $Executable --dataset $testDirectory --forecast-days -1 2>&1
if ($LASTEXITCODE -ne 1) { throw 'Negative horizon accepted' }
Write-Output "Forecast integration checks passed. Fixture directory: $testDirectory"

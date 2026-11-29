param([Parameter(Mandatory=$true)][string]$Executable)
$ErrorActionPreference='Stop'
$Executable=(Resolve-Path -LiteralPath $Executable).Path
$example=Join-Path (Split-Path $PSScriptRoot) 'examples/civilization'
$output=Join-Path ([IO.Path]::GetTempPath()) ('chronos-civilization-'+[Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $output | Out-Null
$result=& $Executable --dataset $example --until-hours 48 --forecast-days 2 --react-to-events --construction-budget 20 --plan-output "$output/plan" --report "$output/report.csv" --summary 2>&1
if($LASTEXITCODE -ne 0){throw "Civilization integration failed: $result"}
$r=Import-Csv "$output/report.csv"
if($r.completed -ne 3 -or $r.failed -ne 1 -or $r.events -ne 17 -or $r.event_missions -ne 3 -or $r.completed_facilities -ne 1){throw 'Incorrect civilization event outcomes'}
if([double]$r.survival_rate -ge 1 -or [double]$r.survival_rate -le 0 -or [double]$r.scientific_progress -le 0 -or [double]$r.territorial_expansion -le 0){throw 'Missing survival/science/expansion effects'}
$missions=@(Import-Csv "$output/plan/missions.csv")
if($missions.Count -ne 4 -or ($missions | Where-Object mission -eq 2).status -ne 'failed' -or ($missions | Where-Object mission -eq 4).status -ne 'completed'){throw 'Exported mission outcomes are inconsistent'}
$population=Import-Csv "$output/plan/population.csv"
$haven=$population | Where-Object planet -eq 2
if($haven.technology -ne 4 -or $haven.defense -ne 3 -or @($population).Count -ne 4){throw 'Export lost colony or construction metadata'}
$fleet=Import-Csv "$output/plan/spacecraft.csv"
if(($fleet | Where-Object ship -eq 1).destroyed -ne 1){throw 'Destroyed ship was revived'}
$resources=Import-Csv "$output/plan/resources.csv"
if(($resources | Where-Object {$_.planet -eq 2 -and $_.resource -eq 0}).production_per_day -ne 22){throw 'Quarantine lost the construction production gain'}
if(@(Import-Csv "$output/plan/replanning.csv").Count -lt 3 -or @(Import-Csv "$output/plan/forecasts.csv").Count -eq 0){throw 'Missing planning decisions or forecasts'}
$score=Import-Csv "$output/plan/score.csv"
if([math]::Abs([double]$score.score-[double]$r.civilization_score) -gt 1e-8){throw 'Score export does not match report'}
# Force an initial forecast-generated mission; released IDs 2,3,4 must remain reserved.
$copy=Join-Path $output 'forecast-input'
Copy-Item -LiteralPath $example -Destination $copy -Recurse
$path=Join-Path $copy 'planets.csv'
$text=[IO.File]::ReadAllText($path).Replace('2,Haven,100,5,20,200,5,5','2,Haven,100,5,1,200,0,20')
[IO.File]::WriteAllText($path,$text)
$result=& $Executable --dataset $copy --until-hours 48 --forecast-days 2 --report "$output/forecast.csv" --summary 2>&1
if($LASTEXITCODE -ne 0){throw "Forecast/release ID collision: $result"}
$r=Import-Csv "$output/forecast.csv"
if([int]$r.generated_missions -eq 0 -or $r.event_missions -ne 3){throw 'Forecast ID reservation was not exercised'}
Write-Output 'Civilization integration checks passed: full events, output plans, score, quarantine, capabilities, future mission IDs.'

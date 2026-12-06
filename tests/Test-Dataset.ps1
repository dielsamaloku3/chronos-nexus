param([Parameter(Mandatory=$true)][string]$Executable)
$ErrorActionPreference = 'Stop'
# Windows PowerShell 5.1 turns native stderr captured with 2>&1 into
# terminating errors under 'Stop'; these checks rely on exit codes instead.
if ($PSVersionTable.PSVersion.Major -lt 7) { $ErrorActionPreference = 'Continue' }
$Executable = (Resolve-Path $Executable).Path
$directory = Join-Path ([IO.Path]::GetTempPath()) ("chronos-dataset-" + [Guid]::NewGuid())
New-Item -ItemType Directory $directory | Out-Null
@"
id,name,population,strategic_importance,food,storage,production_per_day,consumption_per_day
1,"Donor, A",100,1,100,200,0,0
2,Recipient,100,2,100,200,0,0
"@ | Set-Content "$directory/planets.csv"
@"
id,from,to,distance,travel_hours,fuel,risk,capacity,reliability
1,1,2,10,2,5,0,100,1
"@ | Set-Content "$directory/routes.csv"
@"
id,location,cargo_capacity,fuel_capacity,fuel,speed,available_at,reliability,operating_cost_per_hour
1,1,100,100,100,1,0,1,0
"@ | Set-Content "$directory/spacecraft.csv"
@"
id,origin,destination,cargo_type,amount,deadline_hours,priority,importance,required_reliability
1,1,2,Medicine,20,24,1,1,0
"@ | Set-Content "$directory/missions.csv"
@"
planet,resource,stored,capacity,production_per_day,consumption_per_day
1,Medicine,50,100,0,0
2,Medicine,0,100,0,0
"@ | Set-Content "$directory/resources.csv"
@"
time_hours,type,planet,resource,value
12,set_consumption,2,Medicine,24
"@ | Set-Content "$directory/events.csv"
$output = & $Executable --dataset $directory --until-hours 24 --summary --report "$directory/report.csv" 2>&1
if ($LASTEXITCODE -ne 0) { throw "Dataset integration failed: $output" }
$report = Import-Csv "$directory/report.csv"
if ($report.completed -ne 1 -or $report.delivered -ne 20 -or
    $report.events -ne 1 -or $report.simulated_hours -ne 24) {
    throw 'Unexpected structured report'
}
$output = & $Executable --dataset $directory --until-hours 1 2>&1
if ($LASTEXITCODE -ne 1) { throw 'Invalid horizon accepted' }
Add-Content "$directory/resources.csv" '1,Medicine,50,100,0,0'
$output = & $Executable --dataset $directory 2>&1
if ($LASTEXITCODE -ne 1 -or ($output -join "`n") -notmatch 'Duplicate planet/resource row') {
    throw 'Duplicate stock accepted'
}
$reactiveExample = Join-Path (Split-Path $PSScriptRoot) 'examples/reactive-supply'
$output = & $Executable --dataset $reactiveExample --until-hours 60 --react-to-events --summary --report "$directory/reactive.csv" 2>&1
if ($LASTEXITCODE -ne 0) { throw "Reactive CLI failed: $output" }
$report = Import-Csv "$directory/reactive.csv"
if ($report.completed -ne 1 -or $report.unmet_consumption -ne 0 -or
    $report.response_missions -ne 1 -or $report.response_attempts -ne 2) {
    throw "Reactive report does not match execution: completed $($report.completed), unmet $($report.unmet_consumption), response missions $($report.response_missions), attempts $($report.response_attempts), failed $($report.failed). Output: $output"
}
$output = & $Executable --dataset $reactiveExample --react-to-events 2>&1
if ($LASTEXITCODE -ne 1) { throw 'Reactive mode accepted missing horizon' }
Write-Output "Dataset integration checks passed. Fixtures: $directory"
$constructionExample = Join-Path (Split-Path $PSScriptRoot) 'examples/construction'
foreach ($budget in @(0,20)) {
    $output = & $Executable --dataset $constructionExample --until-hours 48 --construction-budget $budget --summary --report "$directory/construction-$budget.csv" 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Construction CLI failed: $output" }
    $report = Import-Csv "$directory/construction-$budget.csv"
    if ($budget -eq 0) {
        if ($report.unmet_consumption -ne 10 -or $report.facility_count -ne 0) { throw 'Construction baseline incorrect' }
    } elseif ($report.unmet_consumption -ne 0 -or $report.facility_count -ne 1 -or $report.construction_cost -ne 20 -or $report.completed_facilities -ne 1) {
        throw 'Construction budget or completion report incorrect'
    }
}
Write-Output 'Construction CLI checks passed'
$output = & $Executable --dataset $reactiveExample --until-hours 60 --react-to-events --summary --report "$directory/transport.csv" 2>&1
if ($LASTEXITCODE -ne 0) { throw "Transport report failed: $output" }
$report = Import-Csv "$directory/transport.csv"
if ($report.distance_travelled -ne 10 -or $report.flight_hours -ne 2 -or $report.transportation_cost -ne 0 -or $report.accumulated_risk -ne 0) {
    throw 'Transport report does not match reactive trip'
}
Write-Output 'Transport report checks passed'
foreach($planner in @('greedy','hybrid','auto')) {
    $output=& $Executable --dataset $reactiveExample --until-hours 60 --planner $planner --search-evaluations 2 --summary --report "$directory/planner-$planner.csv" 2>&1
    if($LASTEXITCODE -ne 0){throw "Planner CLI failed: $output"}
    $r=Import-Csv "$directory/planner-$planner.csv"
    if([double]$r.peak_memory_bytes -le 0){throw 'Missing peak memory'}
    if($planner -ne 'greedy' -and $r.search_evaluations -ne 1){throw 'Empty mission hybrid should evaluate once'}
}
$output=& $Executable --dataset $reactiveExample --planner hybrid --summary 2>&1
if($LASTEXITCODE -ne 1){throw 'Hybrid accepted missing horizon'}
$output=& $Executable --dataset $reactiveExample --planner invalid --summary 2>&1
if($LASTEXITCODE -ne 1){throw 'Invalid planner accepted'}
# Exact Branch and Bound: proven optimum on a one-mission example, chosen by
# auto for tiny instances, and also run with the civilization objective.
$routeRepair = Join-Path (Split-Path $PSScriptRoot) 'examples/route-repair'
foreach($planner in @('exact','auto')) {
    $output=& $Executable --dataset $routeRepair --until-hours 48 --planner $planner --objective operational --summary --report "$directory/exact-$planner.csv" 2>&1
    if($LASTEXITCODE -ne 0){throw "Exact planner CLI failed: $output"}
    $r=Import-Csv "$directory/exact-$planner.csv"
    if($r.planner -ne 'exact' -or $r.search_time_limit -ne 0 -or [double]$r.search_best_score -lt [double]$r.search_baseline_score){throw "Exact planner report incorrect ($planner)"}
}
$output=& $Executable --dataset $routeRepair --until-hours 48 --planner exact --summary --report "$directory/exact-civilization.csv" 2>&1
if($LASTEXITCODE -ne 0){throw "Exact planner failed with the civilization objective: $output"}
if((Import-Csv "$directory/exact-civilization.csv").objective -ne 'civilization'){throw 'Exact planner ignored the civilization objective'}
$output=& $Executable --dataset $routeRepair --until-hours 48 --replan sideways --summary 2>&1
if($LASTEXITCODE -ne 1){throw 'Invalid replan mode accepted'}
# Competition score: default weights (1,0,0,0) give Score = Q; given weights
# give alpha*Q - beta*T - gamma*M - delta*R; malformed weights are rejected.
$output=& $Executable --dataset $routeRepair --until-hours 48 --summary --report "$directory/score-default.csv" 2>&1
if($LASTEXITCODE -ne 0){throw "Default competition score failed: $output"}
$r=Import-Csv "$directory/score-default.csv"
if([math]::Abs([double]$r.competition_score-[double]$r.civilization_quality) -gt 1e-9){throw 'Default competition score differs from Q'}
$output=& $Executable --dataset $routeRepair --until-hours 48 --score-weights 2,0,0,0.5 --summary --report "$directory/score-weighted.csv" 2>&1
if($LASTEXITCODE -ne 0){throw "Weighted competition score failed: $output"}
$r=Import-Csv "$directory/score-weighted.csv"
$expected=2*[double]$r.civilization_quality-0.5*[double]$r.operational_cost_index
if([math]::Abs([double]$r.competition_score-$expected) -gt 1e-6 -or $r.score_alpha -ne 2 -or $r.score_delta -ne 0.5){throw 'Weighted competition score incorrect'}
$rebuilt=30*[double]$r.survival_rate+25*[double]$r.resource_security+10*[double]$r.economic_growth+10*[double]$r.scientific_progress+10*[double]$r.territorial_expansion+15*[double]$r.mission_success-[double]$r.quality_penalty
if([math]::Abs($rebuilt-[double]$r.civilization_quality) -gt 1e-9){throw 'Reported components do not rebuild Q'}
foreach($bad in @('1,2,3','1,-1,0,0','1,x,0,0')) {
    $output=& $Executable --dataset $routeRepair --until-hours 48 --score-weights $bad --summary 2>&1
    if($LASTEXITCODE -ne 1){throw "Invalid score weights accepted: $bad"}
}
Write-Output 'Planner CLI checks passed'
$routeExample=Join-Path (Split-Path $PSScriptRoot) 'examples/route-repair'
$output=& $Executable --dataset $routeExample --until-hours 24 --summary --report "$directory/route-repair.csv" 2>&1
if($LASTEXITCODE -ne 0){throw "Route repair CLI failed: $output"}
$r=Import-Csv "$directory/route-repair.csv"
if($r.completed -ne 1 -or $r.repaired_assignments -ne 1 -or $r.invalidated_plans -ne 1 -or $r.fuel -ne 2){throw 'Route repair report incorrect'}
$output=& $Executable --dataset $routeExample --until-hours 24 --max-candidates 0 --summary --report "$directory/limited.csv" 2>&1
if($LASTEXITCODE -ne 0){throw "Budget CLI failed: $output"}
$r=Import-Csv "$directory/limited.csv"
if($r.assigned -ne 0 -or $r.budget_stop -ne 'candidates'){throw 'Candidate budget ignored'}
$output=& $Executable --dataset $constructionExample --until-hours 48 --uncertainty-samples 3 --uncertainty-report "$directory/stress.csv" --summary 2>&1
if($LASTEXITCODE -ne 0){throw "Uncertainty CLI failed: $output"}
if(@(Import-Csv "$directory/stress.csv").Count -ne 3){throw 'Uncertainty sample count wrong'}
Write-Output 'Route repair, budget and uncertainty CLI checks passed'

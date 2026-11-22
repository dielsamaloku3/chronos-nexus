param(
    [Parameter(Mandatory=$true)][string]$Executable,
    [Parameter(Mandatory=$true)][string]$Dataset,
    [ValidateRange(1,100)][int]$Runs = 3,
    [string]$OutputDirectory = '',
    [double]$UntilHours = 240,
    [double]$ForecastDays = 0,
    [ValidateSet('greedy','hybrid','auto')][string]$Planner='greedy',
    [ValidateRange(1,1000)][int]$SearchEvaluations=12,
    [double]$SearchMilliseconds=10000,
    [long]$MaxSearchNodes=-1,
    [long]$MaxCandidates=-1,
    [ValidateRange(0,10000)][int]$CandidateShips=0,
    [switch]$NoRouteCache
)
$ErrorActionPreference = 'Stop'
$Executable = (Resolve-Path $Executable).Path
$Dataset = (Resolve-Path $Dataset).Path
if (!$OutputDirectory) { $OutputDirectory = Join-Path (Split-Path $PSScriptRoot) 'results' }
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$outputRoot = (Resolve-Path $OutputDirectory).Path
$records = @()
for ($run=1; $run -le $Runs; $run++) {
    $reportPath = Join-Path $outputRoot "run-$run.csv"
    $arguments = @('--dataset',$Dataset,'--summary','--until-hours',
        $UntilHours.ToString([Globalization.CultureInfo]::InvariantCulture),'--report',$reportPath)
    $arguments += @('--planner',$Planner,'--search-evaluations',$SearchEvaluations,
        '--search-ms',$SearchMilliseconds.ToString([Globalization.CultureInfo]::InvariantCulture))
    $arguments+=@('--candidate-ships',$CandidateShips)
    if($MaxSearchNodes -ge 0){$arguments+=@('--max-search-nodes',$MaxSearchNodes)}
    if($MaxCandidates -ge 0){$arguments+=@('--max-candidates',$MaxCandidates)}
    if ($ForecastDays -gt 0) {
        $arguments += @('--forecast-days',$ForecastDays.ToString([Globalization.CultureInfo]::InvariantCulture))
    }
    if ($NoRouteCache) { $arguments += '--no-route-cache' }
    $output = & $Executable @arguments 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Run $run failed: $output" }
    $record = Import-Csv $reportPath
    $record | Add-Member -NotePropertyName run -NotePropertyValue $run
    $record | Add-Member -NotePropertyName candidate_ship_limit -NotePropertyValue $CandidateShips
    $record | Add-Member -NotePropertyName max_search_nodes -NotePropertyValue $MaxSearchNodes
    $record | Add-Member -NotePropertyName max_candidates -NotePropertyValue $MaxCandidates
    $records += $record
    Write-Output "Run $run completed in $($record.total_ms) ms"
}
$records | Export-Csv (Join-Path $outputRoot 'runs.csv') -NoTypeInformation
Write-Output "Results saved under $outputRoot"

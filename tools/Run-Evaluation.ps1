param(
    [Parameter(Mandatory=$true)][string]$Executable,
    [Parameter(Mandatory=$true)][string]$DatasetRoot,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [ValidateRange(1,100)][int]$Runs=3
)
$ErrorActionPreference='Stop'
foreach($size in @('small','medium','large','extreme')) {
    foreach($local in @(0,8)) {
        $method=if($local -eq 0){'greedy'}else{'nearby'}
        & "$PSScriptRoot/Measure-Runs.ps1" -Executable $Executable -Dataset "$DatasetRoot/dataset-$size" -Runs $Runs -Planner greedy -CandidateShips $local -MaxSearchNodes 2000000 -MaxCandidates 10000 -OutputDirectory "$OutputDirectory/$size-$method"
    }
}
& "$PSScriptRoot/Measure-Runs.ps1" -Executable $Executable -Dataset "$DatasetRoot/dataset-small" -Runs $Runs -Planner hybrid -SearchEvaluations 12 -SearchMilliseconds 60000 -MaxSearchNodes 2000000 -MaxCandidates 10000 -OutputDirectory "$OutputDirectory/small-hybrid"

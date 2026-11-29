param(
    [Parameter(Mandatory=$true)][string]$Executable,
    [Parameter(Mandatory=$true)][string]$WorkDirectory,
    [string]$OutputDirectory=(Join-Path (Split-Path $PSScriptRoot) 'docs/experiments'),
    [ValidateRange(1,20)][int]$Runs=3,
    [int[]]$Seeds=@(42,43,44)
)
$ErrorActionPreference='Stop'
$Executable=(Resolve-Path -LiteralPath $Executable).Path
$repo=Split-Path $PSScriptRoot
New-Item -ItemType Directory -Force $WorkDirectory,$OutputDirectory | Out-Null
$work=(Resolve-Path -LiteralPath $WorkDirectory).Path
$outputRoot=(Resolve-Path -LiteralPath $OutputDirectory).Path
$records=[Collections.Generic.List[object]]::new()
$traces=[Collections.Generic.List[object]]::new()
$hashes=[Collections.Generic.List[object]]::new()
$hashed=[Collections.Generic.HashSet[string]]::new()

function Record-Input([string]$Label,[string]$Directory) {
    if(!$hashed.Add($Label)){return}
    foreach($file in Get-ChildItem -LiteralPath $Directory -Filter '*.csv' -File | Sort-Object Name) {
        $hashes.Add([pscustomobject]@{dataset=$Label;file=$file.Name;bytes=$file.Length;sha256=(Get-FileHash -LiteralPath $file.FullName -Algorithm SHA256).Hash.ToLowerInvariant()})
    }
    $hashes | Export-Csv (Join-Path $outputRoot 'final-input-checksums.csv') -NoTypeInformation
}
function Get-Input([string]$Size,[string]$Topology,[int]$Seed) {
    $path=Join-Path $work "inputs/$($Size.ToLowerInvariant())-$Topology-$Seed"
    & "$PSScriptRoot/New-Dataset.ps1" -Size $Size -Seed $Seed -Topology $Topology -OutputDirectory $path | Out-Null
    return $path
}
function Invoke-Case([string]$Suite,[string]$Label,[string]$Dataset,[string]$Size,[string]$Topology,[int]$Seed,[string]$Method,[int]$Run,[string[]]$Extra=@()) {
    $caseId="$Suite-$Label-$Method-$Run"
    $caseDirectory=Join-Path $work "runs/$caseId"
    New-Item -ItemType Directory -Force $caseDirectory | Out-Null
    Record-Input $Label $Dataset
    $report=Join-Path $caseDirectory 'report.csv'
    $planner=if($Method -eq 'hybrid'){'hybrid'}else{'greedy'}
    $nearby=if($Method -eq 'nearby'){8}else{0}
    $arguments=@('--dataset',$Dataset,'--until-hours','240','--summary','--report',$report,
        '--objective','civilization','--planner',$planner,'--candidate-ships',"$nearby",
        '--max-search-nodes','2000000','--max-candidates','10000',
        '--search-evaluations','12','--search-ms','60000','--seed',"$Seed")
    if($Method -eq 'hybrid'){$arguments+=@('--plan-output',(Join-Path $caseDirectory 'plan'))}
    $arguments+=$Extra
    $messages=& $Executable @arguments 2>&1
    $exitCode=$LASTEXITCODE
    $messages | Set-Content -LiteralPath (Join-Path $caseDirectory 'stdout.txt')
    if($exitCode -ne 0){throw "$caseId failed ($exitCode): $messages"}
    $row=Import-Csv -LiteralPath $report
    foreach($property in @{
        suite=$Suite;dataset=$Label;size=$Size.ToLowerInvariant();topology=$Topology;dataset_seed=$Seed;
        method=$Method;run=$Run;candidate_ship_limit=$nearby;max_search_nodes=2000000;max_candidates=10000
    }.GetEnumerator()){$row | Add-Member -NotePropertyName $property.Key -NotePropertyValue $property.Value}
    $records.Add($row)
    $records | Export-Csv (Join-Path $outputRoot 'final-runs.csv') -NoTypeInformation
    if($Method -eq 'hybrid') {
        foreach($point in Import-Csv -LiteralPath (Join-Path $caseDirectory 'plan/convergence.csv')) {
            $traces.Add([pscustomobject]@{suite=$Suite;dataset=$Label;topology=$Topology;dataset_seed=$Seed;evaluation=$point.evaluation;best_score=$point.best_score})
        }
        $traces | Export-Csv (Join-Path $outputRoot 'final-convergence.csv') -NoTypeInformation
    }
    Write-Output "$caseId : completed $($row.completed)/$($row.input_missions), Q=$($row.civilization_quality), ms=$($row.total_ms)"
}

# Size scaling: same seed/input, three sequential independent process runs per method.
foreach($size in @('Small','Medium','Large','Extreme')) {
    $dataset=Get-Input $size 'ring' 42
    for($run=1;$run -le $Runs;$run++) {
        foreach($method in @('greedy','nearby')) {
            Invoke-Case 'scale' "$($size.ToLowerInvariant())-ring-42" $dataset $size 'ring' 42 $method $run
        }
    }
}
# Generalization: one process per independent seed/topology/method. These are NOT timing repetitions.
foreach($topology in @('ring','random','hub','disconnected')) {
    foreach($seed in $Seeds) {
        $dataset=Get-Input 'Small' $topology $seed
        foreach($method in @('greedy','nearby','hybrid')) {
            Invoke-Case 'diversity' "small-$topology-$seed" $dataset 'Small' $topology $seed $method 1
        }
    }
}
foreach($method in @('greedy','nearby','hybrid')) {
    Invoke-Case 'observed' 'kaggle-openflights' (Join-Path $repo 'datasets/kaggle-openflights') 'Small' 'observed' 42 $method 1
}
$uncertainInput=Join-Path $work 'inputs/small-ring-42'
foreach($method in @('greedy','hybrid')) {
    Invoke-Case 'uncertainty' 'small-ring-42' $uncertainInput 'Small' 'ring' 42 $method 1 @(
        '--uncertainty-samples','100','--max-delay-fraction','0.3',
        '--uncertainty-report',(Join-Path $outputRoot "final-uncertainty-$method.csv"))
}
$environment=[ordered]@{
    compiler='GCC 15.2.0';flags='-std=c++20 -O2 -Wall -Wextra -Wpedantic';
    os=[Environment]::OSVersion.VersionString;logical_processors=[Environment]::ProcessorCount;
    processor_identifier=$env:PROCESSOR_IDENTIFIER;powershell=$PSVersionTable.PSVersion.ToString();
    dotnet=[Environment]::Version.ToString();executable_sha256=(Get-FileHash -LiteralPath $Executable -Algorithm SHA256).Hash.ToLowerInvariant();
    horizon_hours=240;queue_pop_limit=2000000;ship_candidate_limit=10000;hybrid_evaluations=12;
    hybrid_milliseconds=60000;scale_repetitions=$Runs;diversity_seeds=$Seeds;
    score='civilization_quality excludes runtime/memory penalties; civilization_score includes them';
    memory='Process-lifetime peak resident working set; not supervisor committed-memory limit';
    protocol='Sequential process runs after compilation. No warm-up excluded; OS background load and cache state uncontrolled. Scale repeats estimate timing variation. Diversity runs vary data seeds, not repeated timing.'
}
$environment | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $outputRoot 'final-environment.json')
$sources=Get-ChildItem -LiteralPath (Join-Path $repo 'include'),(Join-Path $repo 'src') -Recurse -File
$sources+=Get-Item -LiteralPath "$PSScriptRoot/DatasetGenerator.cs","$PSScriptRoot/New-Dataset.ps1","$PSScriptRoot/Run-FinalEvaluation.ps1"
$sources | Sort-Object FullName | ForEach-Object {
    [pscustomobject]@{file=[IO.Path]::GetRelativePath($repo,$_.FullName).Replace('\','/');sha256=(Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash.ToLowerInvariant()}
} | Export-Csv (Join-Path $outputRoot 'final-source-checksums.csv') -NoTypeInformation
Write-Output "Saved $($records.Count) reports and $($traces.Count) convergence points under $outputRoot"

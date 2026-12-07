param(
    [ValidateSet('Small','Medium','Large','Extreme','Kaggle','KaggleFull','Civilization')]
    [string]$Scenario='Extreme',
    [ValidateSet('auto','greedy','hybrid','selective')][string]$Planner='auto',
    [ValidateSet('quick','extended')][string]$Budget='extended',
    # Synthetic scenarios only. full: seven resources, fast/heavy/medical ships,
    # wormholes, facilities and all event kinds; basic: Food only, one ship class.
    [ValidateSet('full','basic')][string]$Content='full',
    [string]$Compiler='g++',
    [switch]$Rebuild
)
$ErrorActionPreference='Stop'
# Works in Windows PowerShell 5.1 and PowerShell 7.
$root=$PSScriptRoot
$build=Join-Path $root 'build'
$program=Join-Path $build 'chronos_nexus.exe'
$compilerCommand=Get-Command $Compiler -ErrorAction SilentlyContinue
if(!$compilerCommand -and $Compiler -eq 'g++' -and (Test-Path -LiteralPath 'C:/msys64/ucrt64/bin/g++.exe')){
    $Compiler='C:/msys64/ucrt64/bin/g++.exe'
    $compilerCommand=Get-Command $Compiler
}
if($compilerCommand){$env:Path=(Split-Path $compilerCommand.Source)+';'+$env:Path}
$needsBuild=$Rebuild -or !(Test-Path -LiteralPath $program)
if(!$needsBuild){
    $builtAt=(Get-Item -LiteralPath $program).LastWriteTimeUtc
    $newer=Get-ChildItem -Path (Join-Path $root 'src'),(Join-Path $root 'include') -File -Recurse |
        Where-Object {$_.LastWriteTimeUtc -gt $builtAt} | Select-Object -First 1
    $needsBuild=$null -ne $newer
}
if($needsBuild){
    if(!$compilerCommand){throw 'C++ compiler missing. Install a C++20 compiler or supply -Compiler PATH. See README.'}
    Write-Host 'Po ndertohet programi C++ (vetem heren e pare ose pas ndryshimeve)...'
    & (Join-Path $root 'tools/Build-And-Test.ps1') -Compiler $Compiler -BuildDirectory $build -SkipTests
}

switch($Scenario){
    'Kaggle' {$dataset=Join-Path $root 'datasets/kaggle-openflights'}
    'KaggleFull' {$dataset=Join-Path $root 'datasets/kaggle-openflights-full'}
    'Civilization' {$dataset=Join-Path $root 'examples/civilization'}
    default {
        $folder=$Scenario
        if($Content -eq 'full'){$folder="$Scenario-full"}
        $dataset=Join-Path $root "work/datasets/$folder"
        $marker=Join-Path $dataset 'generation.json'
        $generatorHash=((@('DatasetGenerator.cs','New-Dataset.ps1') | ForEach-Object {
            (Get-FileHash -LiteralPath (Join-Path $root "tools/$_") -Algorithm SHA256).Hash
        }) -join ':')
        $ready=$false
        if(Test-Path -LiteralPath $marker){
            try{$stamp=Get-Content -LiteralPath $marker -Raw | ConvertFrom-Json;$ready=$stamp.hash -eq $generatorHash -and $stamp.seed -eq 42 -and $stamp.size -eq $Scenario -and $stamp.content -eq $Content}catch{}
        }
        foreach($name in @('planets','routes','missions','spacecraft')){
            if(!(Test-Path -LiteralPath (Join-Path $dataset "$name.csv"))){$ready=$false}
        }
        if(!$ready){
            Write-Host "Po krijohet dataset-i $Scenario ($Content) brenda projektit..."
            & (Join-Path $root 'tools/New-Dataset.ps1') -Size $Scenario -Seed 42 -Content $Content -OutputDirectory $dataset
            @{size=$Scenario;seed=42;content=$Content;hash=$generatorHash} | ConvertTo-Json | Set-Content -LiteralPath $marker -Encoding utf8
        }
    }
}
if(!(Test-Path -LiteralPath (Join-Path $dataset 'planets.csv'))){throw "Dataset missing: $dataset"}
$result=Join-Path $root ("work/results/$Scenario-"+[Guid]::NewGuid().ToString('N').Substring(0,8))
New-Item -ItemType Directory -Force $result | Out-Null
$horizon=240
if($Scenario -eq 'Civilization'){$horizon=48}
$nodes=16000000;$candidates=800000
if($Budget -eq 'quick'){$nodes=2000000;$candidates=10000}
$arguments=@('--dataset',$dataset,'--until-hours',"$horizon",'--planner',$Planner,
    '--max-search-nodes',"$nodes",'--max-candidates',"$candidates",'--planner-ms','20000',
    '--search-ms','5000','--search-evaluations','12','--react-to-events','--summary',
    '--report',(Join-Path $result 'report.csv'),'--plan-output',(Join-Path $result 'plan'))
if($Scenario -eq 'Civilization'){$arguments+=@('--forecast-days','2','--construction-budget','20')}
elseif($Content -eq 'full' -and $Scenario -in @('Small','Medium','Large','Extreme')){
    $arguments+=@('--forecast-days','5','--construction-budget','2000')
}
# Kaggle: real airport network with forecast shortages and disruptions.
elseif($Scenario -in @('Kaggle','KaggleFull')){$arguments+=@('--forecast-days','5')}
if($Planner -eq 'selective'){$arguments+=@('--candidate-ships','8')}
Write-Host "Po ekzekutohet $Scenario me $Planner. Prit rezultatet..."
$watch=[Diagnostics.Stopwatch]::StartNew()
# Windows PowerShell 5.1 turns native stderr into errors under 'Stop';
# rely on the exit code instead.
$ErrorActionPreference='Continue'
$console=& $program @arguments 2>&1 | ForEach-Object { "$_" }
$exitCode=$LASTEXITCODE
$ErrorActionPreference='Stop'
$watch.Stop()
$console | Set-Content -LiteralPath (Join-Path $result 'console.txt') -Encoding utf8
if($exitCode -ne 0){$console | Write-Output;throw "Programi nuk perfundoi. Shih $result/console.txt"}
$r=Import-Csv -LiteralPath (Join-Path $result 'report.csv')
Write-Host "`nREZULTATET - $Scenario"
[pscustomobject][ordered]@{
    Planete=$r.planets;Rruge=$r.routes;Anije=$r.ships
    'Misione fillestare'=$r.input_missions
    'Ngjarje dinamike'=$r.events
    'Misione nga parashikimi'=$r.generated_missions;'Misione nga ngjarjet'=$r.event_missions
    'Misione te kryera'=$r.completed;'Misione te deshtuara'=$r.failed;'Pa caktim'=$r.unscheduled
    'Cilesia Q'=[Math]::Round([double]$r.civilization_quality,3)
    'Koha e llogaritjes (s)'=[Math]::Round([double]$r.total_ms/1000,2)
    'Koha me shkrimin e rezultateve (s)'=[Math]::Round($watch.Elapsed.TotalSeconds,2)
    'Memoria maksimale (MiB)'=[Math]::Round([double]$r.peak_memory_bytes/1MB,1)
    'Ndalja e kerkimit'=$r.budget_stop
} | Format-List | Out-Host
Write-Host "Statistikat: $(Join-Path $result 'report.csv')"
Write-Host "Planet e detajuara: $(Join-Path $result 'plan')"
Write-Host 'Koha e kufizuar vlen per kerkimin; per kufi te plote kohe/memorie perdor tools/Run-Budgeted.ps1.'

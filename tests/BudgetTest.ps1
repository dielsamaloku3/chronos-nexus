param(
    [string]$Compiler='g++',
    [string]$BuildDirectory=(Join-Path ([IO.Path]::GetTempPath()) ('chronos-budget-test-'+[Guid]::NewGuid().ToString('N')))
)
$ErrorActionPreference='Stop'
$PSNativeCommandUseErrorActionPreference=$false
function Assert($Condition,[string]$Message){if(!$Condition){throw $Message}}
$repo=Split-Path $PSScriptRoot
New-Item -ItemType Directory -Force $BuildDirectory | Out-Null
$BuildDirectory=(Resolve-Path -LiteralPath $BuildDirectory).Path
$runner=Join-Path $BuildDirectory 'chronos_budget.exe'
$probe=Join-Path $BuildDirectory 'budget_probe.exe'
& $Compiler -std=c++20 -O2 -Wall -Wextra -Wpedantic -municode (Join-Path $repo 'tools/BudgetRunner.cpp') -o $runner
Assert ($LASTEXITCODE -eq 0) 'Supervisor compilation failed'
& $Compiler -std=c++20 -O2 -Wall -Wextra -Wpedantic -municode (Join-Path $PSScriptRoot 'budget_probe.cpp') -o $probe
Assert ($LASTEXITCODE -eq 0) 'Probe compilation failed'
function Invoke-Probe([string]$Name,[int]$TimeLimit,[int]$MemoryLimit,[string[]]$ProbeArguments,[string]$Program=$probe){
    $directory=Join-Path $BuildDirectory $Name
    New-Item -ItemType Directory -Force $directory | Out-Null
    & $runner --milliseconds $TimeLimit --memory-mb $MemoryLimit --status "$directory/status.json" --fallback "$directory/fallback.json" --stdout "$directory/stdout.txt" --stderr "$directory/stderr.txt" -- $Program @ProbeArguments | Out-Null
    $code=$LASTEXITCODE
    $status=Get-Content -LiteralPath "$directory/status.json" -Raw | ConvertFrom-Json
    $fallback=Get-Content -LiteralPath "$directory/fallback.json" -Raw | ConvertFrom-Json
    Assert ($fallback.kind -eq 'empty_planning_fallback' -and !$fallback.simulation_completed -and $fallback.all_missions_unassigned) 'Fallback falsely claims a completed simulation'
    return [pscustomobject]@{Code=$code;Status=$status;Directory=$directory}
}
$argumentsToCheck=@('space in value','embedded"quote','C:\with space\','', 'colon:and;punctuation', [string][char]0x00E7)
$success=Invoke-Probe 'success' 3000 128 (@('ok')+$argumentsToCheck)
Assert ($success.Code -eq 0 -and $success.Status.status -eq 'completed' -and !$success.Status.fallback_used) 'Successful child misclassified'
$expected=($argumentsToCheck | ForEach-Object { (($_.ToCharArray() | ForEach-Object { [string][int]$_ }) -join ',')+$(if($_.Length -gt 0){','}) }) -join "`n"
$actual=([IO.File]::ReadAllText((Join-Path $success.Directory 'stdout.txt'))).Replace("`r`n","`n").TrimEnd("`n")
Assert ($actual -ceq $expected) 'Command-line argument quoting did not round-trip'
$failed=Invoke-Probe 'child-failure' 3000 128 @('failure')
Assert ($failed.Code -eq 126 -and $failed.Status.status -eq 'child_failed' -and $failed.Status.child_exit_code -eq 7 -and $failed.Status.fallback_used) 'Child failure misclassified'
$timed=Invoke-Probe 'time-limit' 200 128 @('wait')
Assert ($timed.Code -eq 124 -and $timed.Status.status -eq 'time_limit' -and $timed.Status.fallback_used) 'Wall time limit not enforced'
Assert ($timed.Status.elapsed_ms -lt 3000) 'Timeout cleanup took unexpectedly long'
$memory=Invoke-Probe 'memory-limit' 3000 64 @('memory')
Assert ($memory.Status.status -in @('memory_limit','time_limit') -and $memory.Status.fallback_used) 'Memory-limited workload did not stop safely'
$allocations=Get-Content -LiteralPath (Join-Path $memory.Directory 'stdout.txt') | Where-Object {$_ -match '^\d+$'} | ForEach-Object {[long]$_}
Assert ($allocations.Count -gt 0 -and ($allocations | Measure-Object -Maximum).Maximum -le 64MB) 'Workload committed more memory than its cap'
$pidPath=Join-Path $BuildDirectory 'descendant-pid.txt'
$tree=Invoke-Probe 'process-tree' 500 128 @('tree',$pidPath)
Assert ($tree.Code -eq 124 -and $tree.Status.status -eq 'time_limit') 'Escaped descendant outlived the budget after its parent exited'
$descendantId=[int](Get-Content -LiteralPath $pidPath)
Assert (!(Get-Process -Id $descendantId -ErrorAction SilentlyContinue)) 'Descendant is still running after supervisor returned'
$memoryMarker=Join-Path $BuildDirectory ('memory-ready-'+[Guid]::NewGuid().ToString('N')+'.txt')
$treeMemory=Invoke-Probe 'aggregate-memory' 4000 64 @('tree-memory',$memoryMarker)
Assert ($treeMemory.Status.status -in @('memory_limit','time_limit') -and $treeMemory.Status.fallback_used) 'Aggregate memory workload was not stopped'
$treeMemoryOutput=[IO.File]::ReadAllText((Join-Path $treeMemory.Directory 'stdout.txt'))
Assert (!$treeMemoryOutput.Contains('aggregate_cap_failed')) 'Each child stayed under its own cap but the process tree exceeded the aggregate cap'
Assert ((Test-Path -LiteralPath $memoryMarker)) 'Aggregate test did not reach the second allocation'
# Reuse a successful status path deliberately: setup failure must invalidate it.
$missing=Invoke-Probe 'success' 1000 128 @('ok') (Join-Path $BuildDirectory 'does-not-exist.exe')
Assert ($missing.Code -eq 127 -and $missing.Status.status -eq 'setup_failed' -and !$missing.Status.simulation_completed) 'Setup failure left a stale successful status'
$wrapperOutput=Join-Path $BuildDirectory 'wrapper'
& (Join-Path $repo 'tools/Run-Budgeted.ps1') -Executable $probe -OutputDirectory $wrapperOutput -Milliseconds 2000 -MemoryMiB 128 -Arguments @('ok','wrapper value') -Supervisor $runner | Out-Null
Assert ($LASTEXITCODE -eq 0) 'Wrapper lost the successful return code'
Assert ((Get-Content -LiteralPath (Join-Path $wrapperOutput 'budget-status.json') -Raw | ConvertFrom-Json).status -eq 'completed') 'Wrapper did not persist status'
Write-Output 'Budget supervisor tests passed: arguments, success, failure, wall time, committed memory, process tree, stale status and wrapper.'

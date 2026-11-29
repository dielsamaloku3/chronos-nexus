param(
    [Parameter(Mandatory=$true)][string]$Executable,
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [ValidateRange(1,86400000)][long]$Milliseconds=5000,
    [ValidateRange(1,1048576)][long]$MemoryMiB=512,
    [string[]]$Arguments=@(),
    [string]$Compiler='g++',
    [string]$Supervisor=''
)
$ErrorActionPreference='Stop'
if(-not [Environment]::OSVersion.Platform.ToString().StartsWith('Win')){throw 'The hard-budget supervisor requires Windows Job Objects'}
$Executable=(Resolve-Path -LiteralPath $Executable).Path
$destination=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
New-Item -ItemType Directory -Force $destination | Out-Null
if(!$Supervisor){
    $build=Join-Path (Split-Path $PSScriptRoot) 'build'
    New-Item -ItemType Directory -Force $build | Out-Null
    $Supervisor=Join-Path $build 'chronos_budget.exe'
    $source=Join-Path $PSScriptRoot 'BudgetRunner.cpp'
    if(!(Test-Path -LiteralPath $Supervisor) -or (Get-Item -LiteralPath $source).LastWriteTimeUtc -gt (Get-Item -LiteralPath $Supervisor).LastWriteTimeUtc){
        & $Compiler -std=c++20 -O2 -Wall -Wextra -Wpedantic -municode $source -o $Supervisor
        if($LASTEXITCODE -ne 0){throw 'Budget supervisor build failed'}
    }
}
$Supervisor=(Resolve-Path -LiteralPath $Supervisor).Path
& $Supervisor --milliseconds $Milliseconds --memory-mb $MemoryMiB --status (Join-Path $destination 'budget-status.json') --fallback (Join-Path $destination 'fallback-plan.json') --stdout (Join-Path $destination 'stdout.txt') --stderr (Join-Path $destination 'stderr.txt') -- $Executable @Arguments
$result=$LASTEXITCODE
if($result -eq 127){throw 'Budget supervisor setup failed; inspect the error above'}
Write-Output "Budget status saved under $destination"
# Keep the native return code available to callers; do not terminate their shell.
$global:LASTEXITCODE=$result

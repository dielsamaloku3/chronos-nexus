param(
    [string]$Compiler = 'g++',
    [string]$BuildDirectory = '',
    [switch]$SkipTests
)
$ErrorActionPreference = 'Stop'
$projectDirectory = Split-Path $PSScriptRoot
if (!$BuildDirectory) { $BuildDirectory = Join-Path $projectDirectory 'build' }
New-Item -ItemType Directory -Force $BuildDirectory | Out-Null
$common = @('-std=c++20','-O2','-Wall','-Wextra','-Wpedantic', "-I$projectDirectory/include")
$program = Join-Path $BuildDirectory 'chronos_nexus.exe'
& $Compiler @common "$projectDirectory/src/main.cpp" "$projectDirectory/src/galaxy.cpp" "$projectDirectory/src/optimization.cpp" -o $program
if ($LASTEXITCODE -ne 0) { throw 'Application build failed' }
if (!$SkipTests) {
    foreach ($name in @('inventory','fleet','repair','resource_event','simulation','reactive','construction','hybrid','uncertainty','optimization','route_event')) {
        $test = Join-Path $BuildDirectory "$name-test.exe"
        & $Compiler @common "$projectDirectory/tests/${name}_test.cpp" "$projectDirectory/src/galaxy.cpp" "$projectDirectory/src/optimization.cpp" -o $test
        if ($LASTEXITCODE -ne 0) { throw "$name build failed" }
        & $test
        if ($LASTEXITCODE -ne 0) { throw "$name test failed" }
    }
    & "$projectDirectory/tests/Test-Forecast.ps1" -Executable $program
    & "$projectDirectory/tests/Test-Dataset.ps1" -Executable $program
    & "$projectDirectory/tests/Test-KaggleImport.ps1" -Executable $program
}
Write-Output "Built $program"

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
$objects = @()
foreach ($name in @('galaxy','optimization')) {
    $object = Join-Path $BuildDirectory "$name.o"
    & $Compiler @common -c "$projectDirectory/src/$name.cpp" -o $object
    if ($LASTEXITCODE -ne 0) { throw "$name build failed" }
    $objects += $object
}
& $Compiler @common "$projectDirectory/src/main.cpp" @objects -o $program
if ($LASTEXITCODE -ne 0) { throw 'Application build failed' }
Write-Output 'Application compiled'
if (!$SkipTests) {
    foreach ($name in @('inventory','fleet','repair','resource_event','simulation','reactive','construction','hybrid','uncertainty','optimization','route_event','metadata','score','world_event','selective','forecast_budget')) {
        $test = Join-Path $BuildDirectory "$name-test.exe"
        & $Compiler @common "$projectDirectory/tests/${name}_test.cpp" @objects -o $test
        if ($LASTEXITCODE -ne 0) { throw "$name build failed" }
        & $test
        if ($LASTEXITCODE -ne 0) { throw "$name test failed" }
    }
    & "$projectDirectory/tests/Test-Forecast.ps1" -Executable $program
    & "$projectDirectory/tests/Test-Dataset.ps1" -Executable $program
    & "$projectDirectory/tests/Test-KaggleImport.ps1" -Executable $program
    & "$projectDirectory/tests/Test-Civilization.ps1" -Executable $program
    if ($env:OS -eq 'Windows_NT') {
        & "$projectDirectory/tests/BudgetTest.ps1" -Compiler $Compiler -BuildDirectory (Join-Path $BuildDirectory 'budget-tests')
    }
}
Write-Output "Built $program"

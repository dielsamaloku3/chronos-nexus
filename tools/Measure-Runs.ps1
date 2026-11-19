param(
    [Parameter(Mandatory=$true)][string]$Executable,
    [Parameter(Mandatory=$true)][string]$Dataset,
    [ValidateRange(1,100)][int]$Runs = 3,
    [string]$OutputDirectory = '',
    [double]$UntilHours = 240,
    [double]$ForecastDays = 0,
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
    if ($ForecastDays -gt 0) {
        $arguments += @('--forecast-days',$ForecastDays.ToString([Globalization.CultureInfo]::InvariantCulture))
    }
    if ($NoRouteCache) { $arguments += '--no-route-cache' }
    $output = & $Executable @arguments 2>&1
    if ($LASTEXITCODE -ne 0) { throw "Run $run failed: $output" }
    $record = Import-Csv $reportPath
    $record | Add-Member -NotePropertyName run -NotePropertyValue $run
    $records += $record
    Write-Output "Run $run completed in $($record.total_ms) ms"
}
$records | Export-Csv (Join-Path $outputRoot 'runs.csv') -NoTypeInformation
Write-Output "Results saved under $outputRoot"

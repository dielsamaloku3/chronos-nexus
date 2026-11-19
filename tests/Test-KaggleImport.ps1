param([Parameter(Mandatory=$true)][string]$Executable)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
$temp=Join-Path ([IO.Path]::GetTempPath()) ('chronos-kaggle-'+[Guid]::NewGuid())
New-Item -ItemType Directory $temp | Out-Null
@"
airline,airline ID, source airport, source airport id, destination apirport, destination airport id, codeshare, stops, equipment
XX,1,AAA,1,BBB,2,,0,X
XX,1,AAA,1,BBB,2,,0,X
XX,1,BBB,2,AAA,1,,0,X
XX,1,AAA,\N,BBB,2,,0,X
XX,1,AAA,1,AAA,1,,0,X
"@ | Set-Content "$temp/input.csv"
& "$root/tools/Import-KaggleRoutes.ps1" -RoutesCsv "$temp/input.csv" -OutputDirectory "$temp/a" -PlanetCount 2 -MissionCount 1 | Out-Null
& "$root/tools/Import-KaggleRoutes.ps1" -RoutesCsv "$temp/input.csv" -OutputDirectory "$temp/b" -PlanetCount 2 -MissionCount 1 | Out-Null
$m=Get-Content "$temp/a/provenance.json" -Raw | ConvertFrom-Json
if($m.selected_routes -ne 2 -or $m.invalid_or_self_rows -ne 2 -or $m.duplicate_directed_pairs -ne 1){throw 'Cleaning counts incorrect'}
foreach($file in Get-ChildItem "$temp/a"){
    if((Get-FileHash $file.FullName).Hash -ne (Get-FileHash "$temp/b/$($file.Name)").Hash){throw 'Import not deterministic'}
}
& $Executable --dataset "$temp/a" --until-hours 24 --summary --report "$temp/report.csv" | Out-Null
if($LASTEXITCODE -ne 0){throw 'Converted fixture rejected by application'}
$r=Import-Csv "$temp/report.csv"
if($r.completed -ne 1 -or $r.delivered -ne 20){throw 'Converted mission failed'}
Write-Output 'Kaggle import checks passed: cleaning, reproducibility and execution'

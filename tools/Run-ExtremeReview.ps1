param([Parameter(Mandatory=$true)][string]$Executable,[Parameter(Mandatory=$true)][string]$Dataset,[string]$OutputDirectory='./work/extreme-review')
$ErrorActionPreference='Stop'
New-Item -ItemType Directory -Force $OutputDirectory | Out-Null
$cases=@(
 @{Name='nearby8-quick';Planner='greedy';K=8;Nodes=2000000;Candidates=10000},
 @{Name='auto-quick';Planner='auto';K=-1;Nodes=2000000;Candidates=10000},
 @{Name='auto-extended';Planner='auto';K=-1;Nodes=8000000;Candidates=400000}
)
foreach($case in $cases){
 $arguments=@('--dataset',$Dataset,'--until-hours','240','--planner',$case.Planner,'--max-search-nodes',"$($case.Nodes)",'--max-candidates',"$($case.Candidates)",'--planner-ms','20000','--react-to-events','--summary','--report',(Join-Path $OutputDirectory ($case.Name+'.csv')))
 if($case.K -ge 0){$arguments+=@('--candidate-ships',"$($case.K)")}
 & $Executable @arguments
 if($LASTEXITCODE -ne 0){throw "Experiment failed: $($case.Name)"}
}
$cases | ForEach-Object {Import-Csv -LiteralPath (Join-Path $OutputDirectory ($_.Name+'.csv'))} | Export-Csv -NoTypeInformation -LiteralPath (Join-Path $OutputDirectory 'combined.csv')

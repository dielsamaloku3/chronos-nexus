param(
    [Parameter(Mandatory=$true)][string]$Executable,
    # Planning budget given to every run; the check allows scheduling noise on top.
    [int]$PlannerMs = 3000
)
# Robustness on galaxies the program has never seen: seeds that no experiment,
# test or tuning step uses, every topology (ring, random, hub, disconnected)
# and both content levels, plus two Medium galaxies. Each run must exit
# cleanly, stay within its planning budget and report a consistent result.
$ErrorActionPreference = 'Stop'
$Executable = (Resolve-Path -LiteralPath $Executable).Path
$generator = Join-Path (Split-Path $PSScriptRoot) 'tools/New-Dataset.ps1'
$root = Join-Path ([IO.Path]::GetTempPath()) ('chronos-unseen-' + [Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force $root | Out-Null
$cases = @()
foreach ($topology in @('ring','random','hub','disconnected')) {
    foreach ($content in @('basic','full')) {
        foreach ($seed in @(1009, 7919)) { $cases += ,@('Small', $topology, $content, $seed) }
    }
}
$cases += ,@('Medium', 'random', 'full', 2027)
$cases += ,@('Medium', 'hub', 'basic', 3571)
$slackMs = 1500
$checked = 0
$qualities = @()
$slowest = 0.0
try {
    foreach ($case in $cases) {
        $size, $topology, $content, $seed = $case
        $name = "$size-$topology-$content-$seed"
        $dataset = Join-Path $root $name
        & $generator -Size $size -Seed $seed -Topology $topology -Content $content -OutputDirectory $dataset | Out-Null
        $arguments = @('--dataset', $dataset, '--until-hours', '240', '--planner', 'auto',
            '--planner-ms', "$PlannerMs", '--search-ms', '1000', '--search-evaluations', '12',
            '--report', "$root/$name.csv", '--plan-output', "$root/$name-plan", '--summary')
        if ($content -eq 'full') { $arguments += @('--react-to-events', '--forecast-days', '5', '--construction-budget', '2000') }
        $output = & $Executable @arguments 2>&1
        if ($LASTEXITCODE -ne 0) { throw "$name failed with exit code ${LASTEXITCODE}: $output" }
        $r = Import-Csv "$root/$name.csv"
        $missions = [int]$r.input_missions + [int]$r.generated_missions + [int]$r.event_missions
        $components = @($r.survival_rate, $r.resource_security, $r.economic_growth, $r.scientific_progress,
            $r.territorial_expansion, $r.mission_success) | ForEach-Object { [double]$_ }
        $q = [double]$r.civilization_quality
        if ([double]$r.schedule_ms -gt $PlannerMs + $slackMs) { throw "$name planning took $($r.schedule_ms) ms, budget $PlannerMs ms" }
        if ([double]::IsNaN($q) -or $q -lt 0 -or $q -gt 100) { throw "$name quality out of range: $q" }
        if (@($components | Where-Object { [double]::IsNaN($_) -or $_ -lt 0 -or $_ -gt 1 }).Count) { throw "$name has a score component outside [0,1]" }
        if ([int]$r.completed + [int]$r.failed -gt $missions) { throw "$name finished more missions than it had" }
        if ([double]$r.simulated_hours -ne 240) { throw "$name did not simulate the whole horizon" }
        if (!(Test-Path "$root/$name-plan/missions.csv")) { throw "$name wrote no plan" }
        $checked++
        $qualities += $q
        $slowest = [math]::Max($slowest, [double]$r.schedule_ms)
    }
} finally {
    Remove-Item -Recurse -Force $root -ErrorAction SilentlyContinue
}
Write-Output "Unseen galaxy checks passed: $checked galaxies (4 topologies x 2 content levels x 2 new seeds, plus 2 Medium), no failure, planning within $PlannerMs ms."
Write-Output ("Q from {0:N2} to {1:N2}; slowest planning {2:N0} ms." -f ($qualities | Measure-Object -Minimum).Minimum, ($qualities | Measure-Object -Maximum).Maximum, $slowest)

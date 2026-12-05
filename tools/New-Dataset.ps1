param(
    [ValidateSet('Small', 'Medium', 'Large', 'Extreme')]
    [string]$Size = 'Small',
    [int]$Seed = 42,
    [ValidateSet('ring','random','hub','disconnected')][string]$Topology = 'ring',
    # basic: Food only, identical ships, no events (inputs of the documented
    # experiments). full: seven resources, mixed fleet, wormholes, facilities
    # and all twelve dynamic event families.
    [ValidateSet('basic','full')][string]$Content = 'basic',
    [string]$OutputDirectory = ''
)
$ErrorActionPreference = 'Stop'
if (!$OutputDirectory) { $OutputDirectory = Join-Path $PSScriptRoot "../datasets/$Size" }
$dimensions = @{
    Small = @(100, 500, 50)
    Medium = @(1000, 10000, 500)
    Large = @(10000, 100000, 5000)
    Extreme = @(100000, 1500000, 100000) # Specification: 100,000+ / 1,000,000+ / 50,000+
}
if (-not ('ChronosDatasets' -as [type])) {
    Add-Type -Path (Join-Path $PSScriptRoot 'DatasetGenerator.cs')
}
$counts = $dimensions[$Size]
$destination = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($OutputDirectory)
[ChronosDatasets]::Write($destination, $counts[0], $counts[1], $counts[2], $Seed, $Topology, $Content)
Write-Output "$Size ($Content) dataset written to $destination"

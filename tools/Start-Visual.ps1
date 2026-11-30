param([string]$Python='python',[string]$Executable='', [int]$Port=8765)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
if(!$Executable){$Executable=Join-Path $root 'build/chronos_nexus.exe'}
if(!(Test-Path -LiteralPath $Executable)){throw 'Build the current C++ program first, or supply -Executable.'}
& $Python (Join-Path $PSScriptRoot 'visual_server.py') --executable $Executable --port $Port

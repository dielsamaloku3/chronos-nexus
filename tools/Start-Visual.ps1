param([string]$Python='python',[string]$Executable='', [int]$Port=8765,[switch]$Background,[switch]$OpenBrowser)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot
if(!$Executable){$Executable=Join-Path $root 'build/chronos_nexus.exe'}
if(!(Test-Path -LiteralPath $Executable)){throw 'Build the current C++ program first, or supply -Executable.'}
$Executable=(Resolve-Path -LiteralPath $Executable).Path
if(Test-Path -LiteralPath 'C:/msys64/ucrt64/bin'){$env:Path='C:/msys64/ucrt64/bin;'+$env:Path}
$url="http://127.0.0.1:$Port"
$ready=$false
try{$p=Invoke-RestMethod "$url/api/presets" -TimeoutSec 2;$ready=$p.presets -contains 'civilization'}catch{}
if($ready){Write-Host "Chronos Nexus eshte hapur: $url";if($OpenBrowser){Start-Process $url};return}
if($Background){
 $logs=Join-Path $root 'work/visual-server';New-Item -ItemType Directory -Force $logs | Out-Null
 $script=Join-Path $PSScriptRoot 'visual_server.py'
 $process=Start-Process -FilePath $Python -ArgumentList @('"'+$script+'"','--executable','"'+$Executable+'"','--port',"$Port") -WindowStyle Hidden -PassThru -RedirectStandardOutput (Join-Path $logs 'output.log') -RedirectStandardError (Join-Path $logs 'error.log')
 for($i=0;$i -lt 20;$i++){
  Start-Sleep -Milliseconds 250
  try{$p=Invoke-RestMethod "$url/api/presets" -TimeoutSec 1;if($p.presets -contains 'civilization'){$ready=$true;break}}catch{}
  if($process.HasExited){break}
 }
 if(!$ready){throw "Serveri nuk u nis. Shih $logs/error.log"}
 Write-Host "Chronos Nexus: $url (PID $($process.Id))"
 if($OpenBrowser){Start-Process $url}
}else{
 Write-Host "Chronos Nexus: $url. Mbaje kete dritare hapur; Ctrl+C e ndal."
 & $Python (Join-Path $PSScriptRoot 'visual_server.py') --executable $Executable --port $Port
}

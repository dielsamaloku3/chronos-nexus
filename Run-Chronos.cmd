@echo off
where pwsh.exe >nul 2>nul
if errorlevel 1 (
    echo PowerShell 7 mungon. Instalo PowerShell 7 dhe provo perseri.
    pause
    exit /b 1
)
pwsh.exe -NoProfile -File "%~dp0Run-Chronos.ps1" %*
set "chronosExit=%errorlevel%"
pause
exit /b %chronosExit%

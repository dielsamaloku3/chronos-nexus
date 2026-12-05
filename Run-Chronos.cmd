@echo off
rem Prefer PowerShell 7; fall back to Windows PowerShell 5.1, which ships with Windows.
where pwsh.exe >nul 2>nul
if errorlevel 1 (
    powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Run-Chronos.ps1" %*
) else (
    pwsh.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0Run-Chronos.ps1" %*
)
set "chronosExit=%errorlevel%"
pause
exit /b %chronosExit%

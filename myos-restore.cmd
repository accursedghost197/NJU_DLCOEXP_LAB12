@echo off
setlocal
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0host\network.ps1" -Action Restore
set "rc=%errorlevel%"

pause
exit /b %rc%

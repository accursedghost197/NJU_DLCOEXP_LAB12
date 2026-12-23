@echo off
setlocal
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoProfile -ExecutionPolicy Bypass -File "%~dp0host\network.ps1" -Action Start
set "rc=%errorlevel%"
echo After the demo, run myos-restore.cmd to restore DHCP.
pause
exit /b %rc%

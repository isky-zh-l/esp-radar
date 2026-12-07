@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0radar.ps1" -Action Monitor %*
exit /b %ERRORLEVEL%

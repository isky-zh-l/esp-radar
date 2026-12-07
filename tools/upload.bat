@echo off
setlocal
powershell.exe -NoProfile -ExecutionPolicy Bypass -File "%~dp0radar.ps1" -Action Upload %*
exit /b %ERRORLEVEL%

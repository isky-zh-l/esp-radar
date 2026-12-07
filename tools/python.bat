@echo off
setlocal
set "PYTHONHOME=%~dp0python"
set "PYTHONPATH="
"%~dp0python\python.exe" %*
exit /b %ERRORLEVEL%

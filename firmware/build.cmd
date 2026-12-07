@echo off
chcp 65001 >nul
setlocal
call "%~dp0..\tools\build.bat" %*
exit /b %ERRORLEVEL%

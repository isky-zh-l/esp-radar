@echo off
rem Optional: regenerate the Chinese font subsets in firmware/radar01_demo/src.
rem Needs tools\font-converter (Node + Noto Sans SC + lv_font_conv) and tools\python.
rem Neither is committed; both are only required for this step.
setlocal
if not exist "%~dp0font-converter\NotoSansSC.otf" (
  echo [gen-fonts] tools\font-converter is missing. See README "Regenerating assets".
  exit /b 1
)
if not exist "%~dp0python\python.exe" (
  echo [gen-fonts] tools\python is missing. See README "Build".
  exit /b 1
)
set "PATH=%~dp0font-converter;%PATH%"
call "%~dp0python.bat" "%~dp0gen-ui-fonts.py" "%~dp0font-converter\NotoSansSC.otf" "%~dp0font-converter\node_modules\.bin\lv_font_conv.cmd"
exit /b %errorlevel%

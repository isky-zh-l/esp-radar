# Build the same vendored LVGL used by the firmware.
#   .\build.ps1          -> 480x480 (the real panel), files lvgl_*.bmp/png
#   .\build.ps1 -Size 240 -> 240x320 (small panel), files lvgl_*_small.bmp/png
param([int]$Size = 480)
$ErrorActionPreference = 'Stop'
Import-Module Microsoft.PowerShell.Utility
$projectTools = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$gcc = Join-Path $projectTools 'mingw\bin\gcc.exe'
$gpp = Join-Path $projectTools 'mingw\bin\g++.exe'
$env:PATH = (Join-Path $projectTools 'mingw\bin') + ';' + $env:PATH
$build = Join-Path $PSScriptRoot '.preview-build'
New-Item -ItemType Directory -Force -Path $build | Out-Null
$screenshots = Join-Path (Split-Path $projectTools -Parent) 'screenshots'
$previewShots = Join-Path $screenshots 'preview'
New-Item -ItemType Directory -Force -Path $previewShots | Out-Null
$env:RADAR_SCREENSHOT_DIR = $previewShots

$defs = @()
$suffix = ''
if ($Size -eq 240) {
  $defs = @('-DPREVIEW_W=240', '-DPREVIEW_H=320')
  $suffix = '_small'
} elseif ($Size -ne 480) {
  throw "unsupported size: $Size (use 480 or 240)"
}
$exe = "lvglpreview$suffix.exe"
$names = @('lvgl_radar', 'lvgl_list', 'lvgl_detail', 'lvgl_detail_info', 'lvgl_destination', 'lvgl_recent', 'lvgl_cloud',
           'lvgl_wind', 'lvgl_settings', 'lvgl_airport', 'lvgl_airport_zh', 'lvgl_airport_metar_zh', 'lvgl_settings_zh',
           'lvgl_settings_metric', 'lvgl_detail_metric', 'lvgl_wind_metric') |
  ForEach-Object { $_ + $suffix }

Push-Location $build
try {
  $firmware = '../../../firmware/radar01_demo'
  $lvgl = "$firmware/src/lvgl"
  $sources = @(Get-ChildItem "$lvgl/src" -Recurse -Filter '*.c') +
             @(Get-ChildItem "$firmware/src" -Filter 'radar_zh_*.c')
  $objects = @($sources | ForEach-Object { $_.BaseName + '.o' })
  $rebuild = !(Test-Path -LiteralPath 'lvgl.stamp')
  if (!$rebuild) {
    $stamp = (Get-Item -LiteralPath 'lvgl.stamp').LastWriteTime
    $rebuild = (Get-Item '../lv_conf.h').LastWriteTime -gt $stamp -or
      @($sources | Where-Object { $_.LastWriteTime -gt $stamp }).Count -gt 0 -or
      @($objects | Where-Object { !(Test-Path -LiteralPath $_) }).Count -gt 0
  }
  Set-Content -Encoding ascii -LiteralPath 'objects.rsp' -Value $objects
  if ($rebuild) {
    $sources | ForEach-Object { (Resolve-Path -LiteralPath $_.FullName -Relative).Replace('\','/') } |
      Set-Content -Encoding ascii -LiteralPath 'sources.rsp'
    & $gcc -c -O2 -DLV_CONF_INCLUDE_SIMPLE -I.. "-I$lvgl" '@sources.rsp'
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    Set-Content -LiteralPath 'lvgl.stamp' -Value 'LVGL preview objects'
  }
  & $gpp -std=c++17 -O2 -DLV_CONF_INCLUDE_SIMPLE @defs -I.. "-I$lvgl" "-I$firmware" ../main.cpp '@objects.rsp' -o $exe
  if ($LASTEXITCODE) { exit $LASTEXITCODE }
} finally {
  Pop-Location
}

Push-Location $PSScriptRoot
try {
  & ".\.preview-build\$exe"
  if ($LASTEXITCODE) { exit $LASTEXITCODE }
  $pythonPath = Join-Path $projectTools 'python\python.exe'
  $env:PYTHONHOME = Join-Path $projectTools 'python'
  $env:PYTHONPATH = ''
  $list = ($names | ForEach-Object { "'$_'" }) -join ','
  & $pythonPath -c "import os; from pathlib import Path; from PIL import Image; p=Path(os.environ['RADAR_SCREENSHOT_DIR']); [Image.open(p/(n+'.bmp')).save(p/(n+'.png')) for n in [$list]]"
  if ($LASTEXITCODE) { exit $LASTEXITCODE }
  if ($Size -eq 480) {
    & $pythonPath -c "import os; from pathlib import Path; from PIL import Image; p=Path(os.environ['RADAR_SCREENSHOT_DIR']); files=sorted((p/'motion').glob('frame_*.bmp')); frames=[Image.open(f).convert('RGB') for f in files]; durations=[100 if i%18 in (0,17) else 20 for i in range(len(frames))]; frames[0].save(p/'ui-transitions.gif',save_all=True,append_images=frames[1:],duration=durations,loop=0,optimize=True)"
    if ($LASTEXITCODE) { exit $LASTEXITCODE }
    Copy-Item -LiteralPath (Join-Path $previewShots 'ui-transitions.gif') -Destination (Join-Path $screenshots 'ui-transitions.gif')
    foreach ($name in $names) {
      $targetName = if ($name -eq 'lvgl_detail') { 'lvgl_detail2' } else { $name }
      Copy-Item -LiteralPath (Join-Path $previewShots ($name + '.png')) -Destination (Join-Path $screenshots ($targetName + '.png'))
    }
  } else {
    foreach ($name in @('radar', 'list', 'cloud')) {
      Copy-Item -LiteralPath (Join-Path $previewShots ('lvgl_' + $name + '_small.png')) -Destination (Join-Path $screenshots ('lvgl_' + $name + '_240.png'))
    }
  }
  exit 0
} finally {
  Pop-Location
}

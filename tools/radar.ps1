[CmdletBinding()]
param(
    [ValidateSet('Build', 'Upload', 'Monitor', 'Check', 'Preview')]
    [string]$Action = 'Check',
    [ValidateSet('radar', 'selftest')]
    [string]$Target = 'radar',
    [string]$Port,
    [ValidateSet(240, 480)]
    [int]$Size = 480
)

$ErrorActionPreference = 'Stop'
Import-Module Microsoft.PowerShell.Utility
$root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..')).Path
$settings = Import-PowerShellDataFile -LiteralPath (Join-Path $PSScriptRoot 'config.psd1')
$data = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot $settings.ArduinoData))
$mutex = [Threading.Mutex]::new($false, 'Local\Esp32RadarToolchain')
$locked = $false
$drive = $null
$runtimeConfig = $null
$exitCode = 0

function Invoke-RadarCli {
    param([string[]]$CliArguments)
    & $script:cli --config-file $script:runtimeConfig @CliArguments
    if ($LASTEXITCODE -ne 0) { throw "Arduino CLI exited with code $LASTEXITCODE" }
}

function Get-RadarPort {
    if ($script:Port) { return $script:Port }
    $json = & $script:cli --config-file $script:runtimeConfig board list --format json
    if ($LASTEXITCODE -ne 0) { throw 'USB device discovery failed.' }
    $devices = ($json -join "`n") | ConvertFrom-Json
    $ports = @($devices.detected_ports | Where-Object {
        $_.port.properties.vid -in @('0x303A', '0x2886')
    })
    if ($ports.Count -ne 1) { throw 'Specify the board port, for example -Port COM7.' }
    return $ports[0].port.address
}

try {
    $locked = $mutex.WaitOne(0)
    if (!$locked) { throw 'Another radar tool command is running. Close it before continuing.' }
    if (!(Test-Path -LiteralPath (Join-Path $data 'packages\esp32'))) {
        throw "ESP32 development package is missing from $data"
    }

    # Give GCC and the linker an ASCII path while keeping all project files together.
    foreach ($letter in @('R', 'S', 'T', 'U', 'V', 'W', 'X', 'Y', 'Z')) {
        $candidate = $letter + ':'
        if (Test-Path -LiteralPath ($candidate + '\')) { continue }
        & "$env:SystemRoot\System32\subst.exe" $candidate $root 2>$null | Out-Null
        if ($LASTEXITCODE -eq 0) { $drive = $candidate; break }
    }
    if (!$drive) { throw 'No unused drive letter is available for the build.' }

    $script:cli = $drive + '\tools\arduino-cli\arduino-cli.exe'
    $mappedData = $drive + '\tools\' + $settings.ArduinoData
    $runtime = Join-Path $PSScriptRoot '.runtime'
    New-Item -ItemType Directory -Force -Path $runtime | Out-Null
    $script:runtimeConfig = Join-Path $runtime ('cli-' + $drive[0] + '.yaml')
    $yaml = @(
        'board_manager:'
        '  additional_urls:'
        ('    - ' + $settings.PackageIndex)
        'directories:'
        ("  data: '" + $mappedData + "'")
        ("  downloads: '" + $mappedData + "\staging'")
        ("  user: '" + $drive + "\tools\sketchbook'")
    )
    $yaml | Set-Content -Encoding utf8 -LiteralPath $runtimeConfig
    $sketchName = if ($Target -eq 'selftest') { 'board_selftest' } else { 'radar01_demo' }
    $sketch = $drive + '\firmware\' + $sketchName
    $build = $drive + '\tools\build\' + $Target

    Write-Host ("Project  " + $root)
    Write-Host ("ESP32    " + $data)
    Write-Host ("Target   " + $Target + ' / ' + $settings.Fqbn)

    if ($Action -eq 'Check') {
        Invoke-RadarCli -CliArguments @('core', 'list')
        Invoke-RadarCli -CliArguments @('board', 'list')
    }
    if ($Action -in @('Build', 'Upload')) {
        Invoke-RadarCli -CliArguments @(
            'compile', '--fqbn', $settings.Fqbn, '--build-path', $build, $sketch
        )
    }
    if ($Action -eq 'Upload') {
        $selectedPort = Get-RadarPort
        Invoke-RadarCli -CliArguments @(
            'upload', '--fqbn', $settings.Fqbn, '--port', $selectedPort,
            '--input-dir', $build, $sketch
        )
    }
    if ($Action -eq 'Monitor') {
        $selectedPort = Get-RadarPort
        Invoke-RadarCli -CliArguments @(
            'monitor', '--port', $selectedPort, '--config', 'baudrate=115200'
        )
    }
    if ($Action -eq 'Preview') {
        $fixtures = $drive + '\tools\lvgl-preview\fixtures'
        if (!$env:RADAR_CLOUD_FIXTURE) { $env:RADAR_CLOUD_FIXTURE = $fixtures + '\current' }
        if (!$env:RADAR_CLOUD_HISTORY_FIXTURE) { $env:RADAR_CLOUD_HISTORY_FIXTURE = $fixtures + '\past' }
        if (!$env:RADAR_METAR_FIXTURE) { $env:RADAR_METAR_FIXTURE = $fixtures + '\metar.json' }
        if (!$env:RADAR_DESTINATION_METAR_FIXTURE) { $env:RADAR_DESTINATION_METAR_FIXTURE = $fixtures + '\destination-metar.json' }
        $preview = $drive + '\tools\lvgl-preview\build.ps1'
        & powershell.exe -NoProfile -ExecutionPolicy Bypass -File $preview -Size $Size
        if ($LASTEXITCODE -ne 0) { throw "Preview build exited with code $LASTEXITCODE" }
    }
} catch {
    [Console]::Error.WriteLine($_.Exception.Message)
    $exitCode = 1
} finally {
    if ($runtimeConfig -and (Test-Path -LiteralPath $runtimeConfig)) {
        Remove-Item -LiteralPath $runtimeConfig
    }
    if ($drive) {
        & "$env:SystemRoot\System32\subst.exe" $drive /D | Out-Null
    }
    if ($locked) { $mutex.ReleaseMutex() }
    $mutex.Dispose()
}
exit $exitCode

<#
.SYNOPSIS
  Build and flash the firmware to the ESP32 over USB/serial.
.EXAMPLE
  ./scripts/flash-usb.ps1                 # auto-detect port
  ./scripts/flash-usb.ps1 -Port COM4
  ./scripts/flash-usb.ps1 -NoBuild        # flash only the last app build
  ./scripts/flash-usb.ps1 -Monitor        # open serial monitor afterwards (interactive)
#>
param(
  [string]$Port,
  [switch]$NoBuild,
  [switch]$Monitor
)

. "$PSScriptRoot\_common.ps1"
Push-Location $RepoRoot
try {
  if (-not $NoBuild) {
    & "$PSScriptRoot\build.ps1"
    if ($LASTEXITCODE -ne 0) { exit 1 }
  }

  if (-not (Test-Path $FirmwareBin)) {
    Write-Fail 'No firmware.bin found. Run scripts/build.ps1 first.'
    exit 1
  }

  Write-Step 'Detected serial devices'
  Invoke-Pio @('device', 'list') | Out-Null

  Write-Step "Flashing firmware $(Get-FirmwareVersion) via USB"
  # A normal upload includes the bootloader, partition table and initial OTA metadata.
  # PlatformIO's nobuild target uploads only the application (see the OTA reset below).
  $pioArgs = @('run', '-e', $PioEnv)
  if ($NoBuild) {
    $pioArgs += @('-t', 'nobuild')
  }
  $pioArgs += @('-t', 'upload')
  if ($Port) { $pioArgs += @('--upload-port', $Port) }
  if ((Invoke-Pio $pioArgs) -ne 0) {
    Write-Fail 'USB upload failed (port busy? hold BOOT button? wrong port?)'
    exit 1
  }
  if ($NoBuild) {
    # The app goes to ota_0. After an OTA update the OTA metadata still selects ota_1, so the
    # device would keep running the old firmware: erase it to boot ota_0.
    Write-Step 'Resetting OTA boot selection to ota_0'
    $esptoolArgs = @('pkg', 'exec', '-p', 'tool-esptoolpy', '--', 'esptool.py')
    if ($Port) { $esptoolArgs += @('--port', $Port) }
    $esptoolArgs += @('erase_region', '0xe000', '0x2000')
    if ((Invoke-Pio $esptoolArgs) -ne 0) {
      Write-Fail 'Could not reset the OTA boot selection: the device may still run the old firmware'
      exit 1
    }
  }
  Write-Ok 'Firmware flashed via USB'

  if ($Monitor) {
    $monitorArgs = @()
    if ($Port) { $monitorArgs += @('-Port', $Port) }
    & "$PSScriptRoot\monitor.ps1" @monitorArgs
  }
  exit 0
}
finally {
  Pop-Location
}

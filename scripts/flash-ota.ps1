<#
.SYNOPSIS
  Build and flash the firmware over WiFi (OTA) using the device's POST /update endpoint.
.DESCRIPTION
  Connect to the scooter WiFi (access point, default http://4.3.2.1) or use the
  STA IP of the scooter in your own network via -Target.
  The device reboots after flashing; the script waits until /api/version answers again.
.EXAMPLE
  ./scripts/flash-ota.ps1
  ./scripts/flash-ota.ps1 -Target 192.168.1.50
  ./scripts/flash-ota.ps1 -NoBuild
#>
param(
  [string]$Target = '4.3.2.1',
  [switch]$NoBuild,
  [int]$RebootTimeoutSec = 90
)

. "$PSScriptRoot\_common.ps1"

function Get-DeviceVersion([string]$BaseUrl) {
  try {
    $response = Invoke-RestMethod -Uri "$BaseUrl/api/version" -TimeoutSec 3
    return $response.version
  }
  catch {
    return $null
  }
}

Push-Location $RepoRoot
try {
  $baseUrl = "http://$Target"

  if (-not $NoBuild) {
    & "$PSScriptRoot\build.ps1"
    if ($LASTEXITCODE -ne 0) { exit 1 }
  }

  if (-not (Test-Path $FirmwareBin)) {
    Write-Fail 'No firmware.bin found. Run scripts/build.ps1 first.'
    exit 1
  }

  Write-Step "Checking device at $baseUrl"
  $oldVersion = Get-DeviceVersion $baseUrl
  if (-not $oldVersion) {
    Write-Fail "Device not reachable at $baseUrl (connected to the scooter WiFi? correct -Target?)"
    exit 1
  }
  Write-Host "Device version: $oldVersion, new build: $(Get-FirmwareVersion)"

  Write-Step 'Uploading firmware (do not power off the scooter)'
  # "Expect:" disables curl's 100-continue handshake, which the minimal device webserver does not implement.
  # 'Continue' keeps Windows PowerShell from aborting on curl's stderr output.
  $ErrorActionPreference = 'Continue'
  $output = & curl.exe -sS -H 'Expect:' --max-time 300 `
    -F "firmware=@$FirmwareBin;filename=firmware.bin" `
    -w "`nHTTP %{http_code}" "$baseUrl/update" 2>&1
  $curlExit = $LASTEXITCODE
  $outputText = ($output | Out-String).Trim()
  Write-Host $outputText

  if ($curlExit -ne 0 -or $outputText -notmatch 'Update OK') {
    Write-Fail "OTA upload failed (curl exit code $curlExit)"
    exit 1
  }

  Write-Step "Waiting for reboot (max $RebootTimeoutSec s)"
  Start-Sleep -Seconds 5
  $deadline = (Get-Date).AddSeconds($RebootTimeoutSec)
  $newVersion = $null
  while ((Get-Date) -lt $deadline) {
    $newVersion = Get-DeviceVersion $baseUrl
    if ($newVersion) { break }
    Start-Sleep -Seconds 2
  }

  if (-not $newVersion) {
    Write-Fail 'Device did not come back in time. Reconnect to its WiFi and check /api/version manually.'
    exit 1
  }

  Write-Ok "Device is back online, version $newVersion"
  exit 0
}
finally {
  Pop-Location
}

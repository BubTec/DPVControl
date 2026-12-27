<#
.SYNOPSIS
  Build the ESP32 firmware. Web files from upload/ are embedded by extra_script.py.
.EXAMPLE
  ./scripts/build.ps1
  ./scripts/build.ps1 -Clean
#>
param(
  [switch]$Clean
)

. "$PSScriptRoot\_common.ps1"
Push-Location $RepoRoot
try {
  if ($Clean) {
    Write-Step "Cleaning $PioEnv"
    if ((Invoke-Pio @('run', '-e', $PioEnv, '-t', 'clean')) -ne 0) {
      Write-Fail 'Clean failed'
      exit 1
    }
  }

  Write-Step "Building $PioEnv"
  if ((Invoke-Pio @('run', '-e', $PioEnv)) -ne 0) {
    Write-Fail 'Firmware build failed'
    exit 1
  }

  if (-not (Test-Path $FirmwareBin)) {
    Write-Fail "Build reported success but $FirmwareBin is missing"
    exit 1
  }

  $sizeKb = [math]::Round((Get-Item $FirmwareBin).Length / 1KB, 1)
  Write-Ok "Firmware $(Get-FirmwareVersion) built: .pio/build/$PioEnv/firmware.bin ($sizeKb KB)"
  exit 0
}
finally {
  Pop-Location
}

<#
.SYNOPSIS
  Run the native unit tests (no hardware needed).
.DESCRIPTION
  Needs g++ on the host. On Windows run scripts/setup.ps1 once (installs WinLibs).
  Exit codes: 0 = passed, 1 = failed, 2 = toolchain missing.
.EXAMPLE
  ./scripts/test.ps1
  ./scripts/test.ps1 -Filter test_api
#>
param(
  [string]$Filter
)

. "$PSScriptRoot\_common.ps1"
Push-Location $RepoRoot
try {
  if (-not (Initialize-Gpp)) {
    Write-Fail 'g++ not found. Run scripts/setup.ps1 (Linux: apt install g++)'
    exit 2
  }

  Write-Step 'Running native unit tests'
  $pioArgs = @('test', '-e', 'native')
  if ($Filter) { $pioArgs += @('-f', $Filter) }

  if ((Invoke-Pio $pioArgs) -ne 0) {
    Write-Fail 'Unit tests failed'
    exit 1
  }

  Write-Ok 'Unit tests passed'
  exit 0
}
finally {
  Pop-Location
}

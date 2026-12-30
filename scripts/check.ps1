<#
.SYNOPSIS
  Full verification: unit tests + firmware build + static analysis.
  Run this before every commit that touches src/, test/, upload/ or the build setup.
.EXAMPLE
  ./scripts/check.ps1
  ./scripts/check.ps1 -NoLint
#>
param(
  [switch]$NoLint
)

. "$PSScriptRoot\_common.ps1"

$results = [ordered]@{}

& "$PSScriptRoot\test.ps1"
$results['Unit tests'] = $LASTEXITCODE

& "$PSScriptRoot\build.ps1"
$results['Firmware build'] = $LASTEXITCODE

if (-not $NoLint) {
  & "$PSScriptRoot\lint.ps1"
  $results['Lint'] = $LASTEXITCODE
}

Write-Host ''
Write-Step 'Summary'
$failed = 0
foreach ($name in $results.Keys) {
  $code = $results[$name]
  if ($code -eq 0) {
    Write-Ok $name
  }
  elseif ($code -eq 2 -and $name -eq 'Unit tests') {
    Write-Fail "$name (toolchain missing)"
    $failed++
  }
  else {
    Write-Fail "$name (exit code $code)"
    $failed++
  }
}

if ($failed -gt 0) { exit 1 }
exit 0

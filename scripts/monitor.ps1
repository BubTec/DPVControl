<#
.SYNOPSIS
  Open the serial monitor (interactive, exit with Ctrl+C).
.EXAMPLE
  ./scripts/monitor.ps1
  ./scripts/monitor.ps1 -Port COM4
#>
param(
  [string]$Port,
  [int]$Baud = 115200
)

. "$PSScriptRoot\_common.ps1"
Push-Location $RepoRoot
try {
  $pioArgs = @('device', 'monitor', '-e', $PioEnv, '-b', "$Baud")
  if ($Port) { $pioArgs += @('-p', $Port) }
  exit (Invoke-Pio $pioArgs)
}
finally {
  Pop-Location
}

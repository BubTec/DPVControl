<#
.SYNOPSIS
  Install the git pre-commit hook (runs the native unit tests before each commit).
#>

. "$PSScriptRoot\_common.ps1"

$hooksDir = Join-Path $RepoRoot '.git\hooks'
if (-not (Test-Path $hooksDir)) {
  Write-Fail 'Not a git repository (no .git/hooks).'
  exit 1
}

$source = Join-Path $PSScriptRoot 'hooks\pre-commit'
$target = Join-Path $hooksDir 'pre-commit'
# Write with LF line endings; Git for Windows runs hooks through sh.
$content = (Get-Content $source -Raw) -replace "`r`n", "`n"
[System.IO.File]::WriteAllText($target, $content, (New-Object System.Text.UTF8Encoding($false)))

Write-Ok "Pre-commit hook installed: $target"
exit 0

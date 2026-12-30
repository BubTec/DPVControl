<#
.SYNOPSIS
  Run the same static checks as the GitHub workflow cpp-lint.yml.
.DESCRIPTION
  Missing tools are reported and fail the check.
  -Fix applies clang-format in place instead of only checking.
  -Tidy additionally runs clang-tidy (informational only, as in CI).
.EXAMPLE
  ./scripts/lint.ps1
  ./scripts/lint.ps1 -Fix
#>
param(
  [switch]$Fix,
  [switch]$Tidy
)

. "$PSScriptRoot\_common.ps1"
# The linters write findings to stderr; with 'Stop' Windows PowerShell would abort on them.
$ErrorActionPreference = 'Continue'
Initialize-LintTools
Push-Location $RepoRoot
try {
  $failed = @()
  $missing = @()

  $formatFiles = Get-ChildItem -Recurse -Path src, test -Include *.cpp, *.h, *.hpp |
    Where-Object { $_.FullName -notmatch '[\\/]generated[\\/]' }

  if (Get-Command clang-format -ErrorAction SilentlyContinue) {
    if ($Fix) {
      Write-Step 'clang-format (fix)'
      foreach ($file in $formatFiles) { & clang-format -i --style=file $file.FullName }
    }
    else {
      Write-Step 'clang-format (check)'
      $badFiles = @()
      foreach ($file in $formatFiles) {
        & clang-format --dry-run --Werror --style=file $file.FullName 2>$null | Out-Null
        if ($LASTEXITCODE -ne 0) { $badFiles += $file.Name }
      }
      if ($badFiles.Count -gt 0) {
        Write-Host "Formatting issues in $($badFiles.Count) files: $($badFiles -join ', ')" -ForegroundColor Yellow
        $failed += 'clang-format'
      }
    }
  }
  else { $missing += 'clang-format' }

  # Without the Arduino/ESP-IDF include paths clang-tidy only reports missing headers, so it is opt-in.
  if ($Tidy) {
    if (Get-Command clang-tidy -ErrorAction SilentlyContinue) {
      Write-Step 'clang-tidy (informational)'
      foreach ($file in (Get-ChildItem -Recurse -Path src -Include *.cpp | Where-Object { $_.FullName -notmatch '[\\/]generated[\\/]' })) {
        & clang-tidy --quiet --config-file=.clang-tidy $file.FullName 2>$null | Select-String 'warning:|error:'
      }
    }
    else { $missing += 'clang-tidy' }
  }

  if (Get-Command cppcheck -ErrorAction SilentlyContinue) {
    Write-Step 'cppcheck'
    # check.cppcheck defines the source paths and needs its build dir to exist.
    New-Item -ItemType Directory -Force 'check-cppcheck-build-dir' | Out-Null
    & cppcheck --project=check.cppcheck --error-exitcode=1 --enable=warning,style,performance,portability `
      --suppress=missingIncludeSystem --suppress=unmatchedSuppression --inline-suppr --quiet
    if ($LASTEXITCODE -ne 0) { $failed += 'cppcheck' }
  }
  else { $missing += 'cppcheck' }

  if (Get-Command cpplint -ErrorAction SilentlyContinue) {
    Write-Step 'cpplint'
    $lintFiles = Get-ChildItem -Recurse -Path src -Include *.cpp, *.h |
      Where-Object { $_.FullName -notmatch '[\\/]generated[\\/]' } | ForEach-Object { $_.FullName }
    & cpplint --quiet --config=.cpplint @lintFiles
    if ($LASTEXITCODE -ne 0) { $failed += 'cpplint' }
  }
  else { $missing += 'cpplint' }

  if ($missing.Count -gt 0) {
    Write-Host "Not installed: $($missing -join ', '). See scripts/setup.ps1." -ForegroundColor Yellow
    $failed += $missing
  }
  if ($failed.Count -gt 0) {
    Write-Fail "Lint failed: $($failed -join ', ')"
    exit 1
  }
  Write-Ok 'Lint passed'
  exit 0
}
finally {
  Pop-Location
}

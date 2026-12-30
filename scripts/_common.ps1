# Shared helpers for the scripts in this folder. Dot-source it: . "$PSScriptRoot\_common.ps1"
# Keep this file ASCII-only so Windows PowerShell 5.1 reads it correctly.

$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent $PSScriptRoot
$PioEnv = 'esp32dev'
$BuildDir = Join-Path $RepoRoot ".pio\build\$PioEnv"
$FirmwareBin = Join-Path $BuildDir 'firmware.bin'

# PlatformIO and the build scripts print non-ASCII characters. Without UTF-8 the
# Windows console (cp1252) raises UnicodeEncodeError and the exit code becomes 1.
$env:PYTHONIOENCODING = 'utf-8'
$env:PYTHONUTF8 = '1'
try { [Console]::OutputEncoding = [System.Text.Encoding]::UTF8 } catch { }

function Write-Step([string]$Message) {
  Write-Host "==> $Message" -ForegroundColor Cyan
}

function Write-Ok([string]$Message) {
  Write-Host "OK: $Message" -ForegroundColor Green
}

function Write-Fail([string]$Message) {
  Write-Host "FAIL: $Message" -ForegroundColor Red
}

function Get-PythonCommand {
  foreach ($candidate in @('python', 'python3', 'py')) {
    if (Get-Command $candidate -ErrorAction SilentlyContinue) { return $candidate }
  }
  throw 'Python not found. Install Python 3 and PlatformIO (scripts/setup.ps1).'
}

# Runs PlatformIO with the given arguments and returns its exit code.
function Invoke-Pio([string[]]$Arguments) {
  $python = Get-PythonCommand
  Write-Host "pio $($Arguments -join ' ')" -ForegroundColor DarkGray
  # Out-Host keeps the tool output out of the function's return value.
  # Compiler warnings go to stderr; with 'Stop' a redirected stderr line aborts the build.
  $previous = $ErrorActionPreference
  $ErrorActionPreference = 'Continue'
  try {
    & $python -m platformio @Arguments 2>&1 | ForEach-Object { "$_" } | Out-Host
    return $LASTEXITCODE
  }
  finally {
    $ErrorActionPreference = $previous
  }
}

# Makes g++ available for the native test environment. Returns $true if found.
function Initialize-Gpp {
  if (Get-Command g++ -ErrorAction SilentlyContinue) { return $true }

  # A fresh winget install only updates PATH for new shells; reload it.
  $machinePath = [Environment]::GetEnvironmentVariable('Path', 'Machine')
  $userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
  $env:Path = "$machinePath;$userPath;$env:Path"
  if (Get-Command g++ -ErrorAction SilentlyContinue) { return $true }

  $candidates = @(Join-Path $env:LOCALAPPDATA 'Programs\winlibs\mingw64\bin')
  $wingetPackages = Join-Path $env:LOCALAPPDATA 'Microsoft\WinGet\Packages'
  if (Test-Path $wingetPackages) {
    $candidates += Get-ChildItem $wingetPackages -Directory -Filter 'BrechtSanders.WinLibs*' |
      ForEach-Object { Join-Path $_.FullName 'mingw64\bin' }
  }
  $candidates += @('C:\msys64\ucrt64\bin', 'C:\msys64\mingw64\bin')

  foreach ($dir in $candidates) {
    if (Test-Path (Join-Path $dir 'g++.exe')) {
      $env:Path = "$dir;$env:Path"
      return $true
    }
  }
  return $false
}

# Adds known LLVM/WinLibs locations to PATH so clang-format/clang-tidy are found.
function Initialize-LintTools {
  [void](Initialize-Gpp)
  $llvm = 'C:\Program Files\LLVM\bin'
  if ((Test-Path $llvm) -and -not (Get-Command clang-format -ErrorAction SilentlyContinue)) {
    $env:Path = "$llvm;$env:Path"
  }
  # The pinned pip versions (lint-requirements.txt) take precedence over the ones above.
  if ($env:OS -eq 'Windows_NT') {
    $python = Get-PythonCommand
    $userScripts = & $python -c "import sysconfig; print(sysconfig.get_path('scripts', 'nt_user'))"
    if ($userScripts -and (Test-Path $userScripts)) { $env:Path = "$userScripts;$env:Path" }
  }
}

function Get-FirmwareVersion {
  $versionFile = Join-Path $RepoRoot 'upload\version.txt'
  if (Test-Path $versionFile) { return (Get-Content $versionFile -Raw).Trim() }
  return 'unknown'
}

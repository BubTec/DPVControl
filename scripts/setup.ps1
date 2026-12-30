<#
.SYNOPSIS
  One-time developer setup on Windows: PlatformIO, lint tools, g++/clang tools, git hook.
.DESCRIPTION
  - pip installs/updates platformio, clang-format and cpplint (user scope)
  - if no g++ is found, downloads the WinLibs GCC+LLVM toolchain from GitHub into
    %LOCALAPPDATA%\Programs\winlibs (no admin rights, PATH is not modified;
    the scripts find it automatically)
  - installs wokwi-cli for the simulator (docs/simulation.md)
  - installs the git pre-commit hook
.EXAMPLE
  ./scripts/setup.ps1
  ./scripts/setup.ps1 -SkipToolchain -SkipHook
#>
param(
  [switch]$SkipToolchain,
  [switch]$SkipWokwi,
  [switch]$SkipHook
)

. "$PSScriptRoot\_common.ps1"

$python = Get-PythonCommand
Write-Step 'Installing/updating PlatformIO and lint tools'
& $python -m pip install --user --upgrade platformio -r "$PSScriptRoot\lint-requirements.txt"
if ($LASTEXITCODE -ne 0) {
  Write-Fail 'pip install failed'
  exit 1
}

if (-not $SkipToolchain) {
  if (Initialize-Gpp) {
    Write-Ok "g++ found: $((Get-Command g++).Source)"
  }
  else {
    Write-Step 'Downloading WinLibs toolchain (GCC + LLVM, ~400 MB)'
    $release = Invoke-RestMethod 'https://api.github.com/repos/brechtsanders/winlibs_mingw/releases/latest'
    $asset = $release.assets |
      Where-Object { $_.name -match '^winlibs-x86_64-posix-seh-gcc-.*-llvm-.*ucrt.*\.zip$' } |
      Select-Object -First 1
    if (-not $asset) {
      Write-Fail 'No matching WinLibs asset found. Install g++ manually.'
      exit 1
    }
    $destination = Join-Path $env:LOCALAPPDATA 'Programs\winlibs'
    $zip = Join-Path $env:TEMP $asset.name
    New-Item -ItemType Directory -Force $destination | Out-Null
    # curl.exe is much faster than Invoke-WebRequest and can resume (-C -) after interruptions.
    & curl.exe -sS -L -C - -o $zip $asset.browser_download_url
    if ($LASTEXITCODE -ne 0) {
      Write-Fail "Download failed (curl exit code $LASTEXITCODE). Run setup again to resume."
      exit 1
    }
    tar -xf $zip -C $destination
    Remove-Item $zip
    if (-not (Initialize-Gpp)) {
      Write-Fail "g++ still not found after extracting to $destination"
      exit 1
    }
    Write-Ok "WinLibs installed: $destination"
  }
}

if (-not $SkipWokwi) {
  $wokwiCli = Join-Path $env:USERPROFILE '.wokwi\bin\wokwi-cli.exe'
  if ((Get-Command wokwi-cli -ErrorAction SilentlyContinue) -or (Test-Path $wokwiCli)) {
    Write-Ok 'wokwi-cli found'
  }
  else {
    Write-Step 'Installing wokwi-cli (simulator, see docs/simulation.md)'
    Invoke-Expression (Invoke-WebRequest 'https://wokwi.com/ci/install.ps1' -UseBasicParsing).Content
  }
}

if (-not $SkipHook) {
  & "$PSScriptRoot\install-hook.ps1"
}

Write-Ok 'Setup complete. Next: ./scripts/check.ps1'
exit 0

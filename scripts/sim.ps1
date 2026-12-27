<#
.SYNOPSIS
  Build the Wokwi simulation firmware (env "wokwi") and run it headless with wokwi-cli.
.DESCRIPTION
  Runs in the Wokwi cloud and needs WOKWI_CLI_TOKEN (user environment variable).
  The free plan allows 50 simulation minutes per 30 days: run only the scenarios you need.
  Scenarios live in sim/scenarios/<name>.yaml. An optional sim/scenarios/<name>.config.json
  overrides part attributes and adds texts that fail the run, e.g.
  { "attrs": { "vesc": { "voltage": "44.2" } }, "failText": ["MOTOR JAMMED!"] }.
  Serial logs are written to .pio/wokwi/<name>.log. With -Vcd the logic analyzer recording
  (lamp, VESC UART, LED bar, beeper) is saved to .pio/wokwi/<name>.vcd; evaluate it with
  python scripts/analyze_vcd.py .pio/wokwi/<name>.vcd.
  A cloud session ends after 5 minutes wall clock; the firmware simulates at roughly
  1/5 of real time, so keep scenarios short (default timeout 40 s simulated time).
  The firmware built here is for the simulator only. Never flash it to real hardware.
.EXAMPLE
  ./scripts/sim.ps1                      # build + boot scenario
  ./scripts/sim.ps1 -Scenario controls   # build + one scenario
  ./scripts/sim.ps1 -All -NoBuild        # all scenarios, no rebuild
  ./scripts/sim.ps1 -Scenario jam -ShowSerial   # also print the serial output
  ./scripts/sim.ps1 -Scenario pwm -Vcd   # record lamp PWM and VESC commands (.pio/wokwi/pwm.vcd)
  ./scripts/sim.ps1 -BuildOnly           # build for the VS Code view (F1 > Wokwi: Start Simulator)
#>
param(
  [string[]]$Scenario = @('boot'),
  [switch]$All,
  [switch]$BuildOnly,
  [switch]$NoBuild,
  [switch]$Clean,
  [switch]$ShowSerial,
  [switch]$Vcd,
  [int]$TimeoutMs = 40000
)

. "$PSScriptRoot\_common.ps1"
$PioEnv = 'wokwi'
$SimDir = Join-Path $RepoRoot 'sim'
$ScenarioDir = Join-Path $SimDir 'scenarios'
$ChipDir = Join-Path $SimDir 'chips'
$MergedBin = Join-Path $RepoRoot ".pio\build\$PioEnv\firmware.merged.bin"
$OutDir = Join-Path $RepoRoot '.pio\wokwi'
$FailTexts = @('Guru Meditation Error', 'Backtrace:', 'abort() was called')

function Get-WokwiCli {
  $cmd = Get-Command wokwi-cli -ErrorAction SilentlyContinue
  if ($cmd) { return $cmd.Source }
  $local = Join-Path $env:USERPROFILE '.wokwi\bin\wokwi-cli.exe'
  if (Test-Path $local) { return $local }
  return $null
}

function Invoke-WokwiCli([string]$Cli, [string[]]$Arguments, [switch]$Filter) {
  # wokwi-cli writes status lines to stderr; keep them as plain output.
  # With -Filter only scenario steps and errors are shown; the serial output is in the log file.
  $previous = $ErrorActionPreference
  $ErrorActionPreference = 'Continue'
  try {
    & $Cli @Arguments 2>&1 | ForEach-Object { "$_" } |
      Where-Object { -not $Filter -or $_ -match '^\[|Error|Timeout|fail|Fail' } |
      Where-Object { $_ -ne 'System.Management.Automation.RemoteException' } | Out-Host
    return $LASTEXITCODE
  }
  finally {
    $ErrorActionPreference = $previous
  }
}

# Writes a diagram copy with attribute overrides and returns its repo-relative path.
function New-ScenarioDiagram([string]$Name, $Overrides) {
  $diagram = Get-Content (Join-Path $RepoRoot 'diagram.json') -Raw | ConvertFrom-Json
  foreach ($partProp in $Overrides.PSObject.Properties) {
    $part = $diagram.parts | Where-Object { $_.id -eq $partProp.Name }
    if (-not $part) { throw "attrs override: part '$($partProp.Name)' not found in diagram.json" }
    foreach ($attr in $partProp.Value.PSObject.Properties) {
      $part.attrs | Add-Member -NotePropertyName $attr.Name -NotePropertyValue "$($attr.Value)" -Force
    }
  }
  $relative = ".pio/wokwi/diagram.$Name.json"
  $json = ConvertTo-Json -InputObject $diagram -Depth 20
  # Wokwi rejects a UTF-8 BOM, which Set-Content -Encoding UTF8 writes on Windows PowerShell.
  [IO.File]::WriteAllText((Join-Path $RepoRoot $relative), $json, (New-Object System.Text.UTF8Encoding $false))
  return $relative
}

Push-Location $RepoRoot
try {
  $cli = Get-WokwiCli
  if (-not $cli) {
    Write-Fail 'wokwi-cli not found. Install: iwr https://wokwi.com/ci/install.ps1 -useb | iex'
    exit 1
  }

  # Rebuild custom chips whose source changed.
  foreach ($source in (Get-ChildItem $ChipDir -Filter '*.chip.c')) {
    $wasmName = $source.Name -replace '\.c$', '.wasm'
    $wasm = Join-Path $ChipDir $wasmName
    if ((Test-Path $wasm) -and $source.LastWriteTime -le (Get-Item $wasm).LastWriteTime) { continue }
    Write-Step "Compiling chip $($source.Name)"
    Push-Location $ChipDir
    try {
      if ((Invoke-WokwiCli $cli @('chip', 'compile', $source.Name, '-o', $wasmName) -Filter) -ne 0) {
        Write-Fail "Chip compile failed: $($source.Name)"
        exit 1
      }
    }
    finally { Pop-Location }
  }

  if (-not $NoBuild) {
    if ($Clean) {
      Write-Step "Cleaning $PioEnv"
      if ((Invoke-Pio @('run', '-e', $PioEnv, '-t', 'clean')) -ne 0) { Write-Fail 'Clean failed'; exit 1 }
    }
    Write-Step "Building $PioEnv (simulation firmware)"
    if ((Invoke-Pio @('run', '-e', $PioEnv)) -ne 0) { Write-Fail 'Simulation build failed'; exit 1 }
  }
  if (-not (Test-Path $MergedBin)) {
    Write-Fail "$MergedBin is missing. Run without -NoBuild."
    exit 1
  }
  if ($BuildOnly) {
    Write-Ok 'Simulation firmware built. VS Code: F1 > Wokwi: Start Simulator, web UI on http://localhost:8180'
    exit 0
  }

  if (-not $env:WOKWI_CLI_TOKEN) {
    $env:WOKWI_CLI_TOKEN = [Environment]::GetEnvironmentVariable('WOKWI_CLI_TOKEN', 'User')
  }
  if (-not $env:WOKWI_CLI_TOKEN) {
    Write-Fail 'WOKWI_CLI_TOKEN is not set (https://wokwi.com/dashboard/ci).'
    exit 1
  }

  if ($All) {
    $Scenario = Get-ChildItem $ScenarioDir -Filter '*.yaml' | Sort-Object Name | ForEach-Object { $_.BaseName }
  }
  New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

  $failed = @()
  foreach ($name in $Scenario) {
    $yaml = Join-Path $ScenarioDir "$name.yaml"
    if (-not (Test-Path $yaml)) { Write-Fail "Scenario not found: sim/scenarios/$name.yaml"; $failed += $name; continue }

    $arguments = @('.', '--scenario', "sim/scenarios/$name.yaml", '--timeout', "$TimeoutMs",
      '--serial-log-file', ".pio/wokwi/$name.log", '--quiet')
    if ($Vcd) { $arguments += @('--vcd-file', ".pio/wokwi/$name.vcd") }
    $failTexts = $FailTexts
    $configFile = Join-Path $ScenarioDir "$name.config.json"
    if (Test-Path $configFile) {
      $config = Get-Content $configFile -Raw | ConvertFrom-Json
      if ($config.attrs) { $arguments += @('--diagram-file', (New-ScenarioDiagram $name $config.attrs)) }
      if ($config.failText) { $failTexts += @($config.failText) }
    }
    foreach ($text in $failTexts) { $arguments += @('--fail-text', $text) }

    Write-Step "Scenario $name"
    $exitCode = Invoke-WokwiCli $cli $arguments -Filter:(-not $ShowSerial)
    if ($exitCode -eq 0) {
      Write-Ok "Scenario $name"
    } else {
      $reason = if ($exitCode -eq 42) { 'timeout, expected output not seen' } else { "exit code $exitCode" }
      Write-Fail "Scenario $name ($reason), log: .pio/wokwi/$name.log"
      $failed += $name
    }
  }

  if ($failed.Count -gt 0) {
    Write-Fail "Failed scenarios: $($failed -join ', ')"
    exit 1
  }
  Write-Ok "All scenarios passed: $($Scenario -join ', ')"
  exit 0
}
finally {
  Pop-Location
}

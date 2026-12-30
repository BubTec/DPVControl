<#
.SYNOPSIS
  Long-run simulation of scooter rides in QEMU (local, Docker, no time limit), also in parallel.
.DESCRIPTION
  Builds the firmware env "qemu-stress" (stress) and/or "qemu" (smoke) and runs every
  combination of -Scenario and -Seed as its own container in the Velxio Docker image, which
  ships the lcgamboa QEMU fork with emulated GPIO, UART, WiFi and DHT22. sim/qemu/run.py drives
  levers, leak sensors, a simulated VESC on UART1 and the web API, and checks crashes, watchdog
  resets, heap and stack reserves and the reactions of the firmware.
  Each run uses about one CPU core; up to -Parallel runs (default: all) run at the same time.
  Minutes are guest time: the emulation runs at about half of real time.
  Results: .pio/qemu/<scenario>-s<seed>/ (console.log, serial.log, health.csv, report.json,
  worker.log). Needs Docker Desktop. The firmware built here is for the simulator only.
.EXAMPLE
  ./scripts/sim-qemu.ps1                              # stress ride, seed 1, 20 guest minutes
  ./scripts/sim-qemu.ps1 -Seed 1,2,3,4,5,6            # six stress rides in parallel
  ./scripts/sim-qemu.ps1 -Scenario smoke -Minutes 1   # quick check (~3 min)
  ./scripts/sim-qemu.ps1 -Seed (1..8) -Minutes 60 -Parallel 8 -NoBuild
  ./scripts/sim-qemu.ps1 -Interactive                 # live panel http://localhost:8190
.NOTES
  -Interactive boots the "qemu" firmware without a scenario and serves the live panel
  (sim/qemu/panel.py) on http://localhost:8190 and the scooter web UI on http://localhost:8180.
  It runs until Ctrl+C or the Shutdown button of the panel; the serial log goes to .pio/qemu/interactive/serial.log.
#>
param(
  [ValidateSet('stress', 'smoke')]
  [string[]]$Scenario = @('stress'),
  [int[]]$Seed = @(1),
  [double]$Minutes = 20,
  [int]$Icount = 5,
  [int]$Parallel = 0,
  [switch]$Interactive,
  [switch]$NoBuild
)

. "$PSScriptRoot\_common.ps1"
# Pinned for reproducible runs; update deliberately (docs/simulation.md)
$Image = 'ghcr.io/davidmonterocrespo24/velxio@sha256:b92c9268f75d57464dd36fedbcd1941f83458c15524f5b5529835f480ba4ee35'
$SimDir = Join-Path $RepoRoot 'sim\qemu'
$QemuRoot = Join-Path $RepoRoot '.pio\qemu'

function Get-PioEnv([string]$Name) {
  if ($Name -eq 'stress') { return 'qemu-stress' }
  return 'qemu'
}

Push-Location $RepoRoot
try {
  $previous = $ErrorActionPreference
  $ErrorActionPreference = 'Continue'
  docker info --format '{{.OSType}}' 2>&1 | Out-Null
  $dockerOk = $LASTEXITCODE -eq 0
  $ErrorActionPreference = $previous
  if (-not $dockerOk) {
    Write-Fail 'Docker is not running. Start Docker Desktop and try again.'
    exit 2
  }

  if ($Interactive) { $Scenario = @('smoke') }
  $envs = @($Scenario | ForEach-Object { Get-PioEnv $_ } | Sort-Object -Unique)
  foreach ($pioEnv in $envs) {
    if (-not $NoBuild) {
      Write-Step "Building $pioEnv (simulation firmware)"
      if ((Invoke-Pio @('run', '-e', $pioEnv)) -ne 0) { Write-Fail "Build of $pioEnv failed"; exit 2 }
    }
    if (-not (Test-Path (Join-Path $RepoRoot ".pio\build\$pioEnv\firmware.merged.bin"))) {
      Write-Fail ".pio/build/$pioEnv/firmware.merged.bin is missing. Run without -NoBuild."
      exit 2
    }
  }

  if ($Interactive) {
    $outDir = Join-Path $QemuRoot 'interactive'
    if (Test-Path $outDir) { Remove-Item -Recurse -Force $outDir }
    New-Item -ItemType Directory -Force -Path $outDir | Out-Null
    $buildDir = Join-Path $RepoRoot '.pio\build\qemu'
    $container = 'dpv-qemu-interactive'
    $ErrorActionPreference = 'Continue'
    docker rm -f $container 2>&1 | Out-Null
    Write-Step 'Live panel: http://localhost:8190   scooter web UI: http://localhost:8180   (Ctrl+C stops)'
    # QEMU writes its messages to stderr; they must not stop the script.
    # The panel ends with exit code 10 (restart, flash data kept) or 11 (clean reset); both start
    # the container again, so the page stays usable.
    while ($true) {
      docker run --rm --name $container -p 8190:8190 -p 8180:8180 `
        -v "${SimDir}:/sim:ro" -v "${buildDir}:/fw:ro" -v "${outDir}:/out" `
        --entrypoint python3 $Image -u /sim/panel.py `
        --firmware /fw/firmware.merged.bin --out /out --icount "$Icount"
      $code = $LASTEXITCODE
      if ($code -eq 10) { Write-Step 'Restart (flash data kept)'; continue }
      if ($code -eq 11) { Write-Step 'Reset (clean flash)'; continue }
      exit $code
    }
  }

  $runs = @()
  foreach ($name in $Scenario) {
    foreach ($s in $Seed) {
      $runs += [pscustomobject]@{ Scenario = $name; Seed = $s; Name = "$name-s$s" }
    }
  }
  $limit = if ($Parallel -gt 0) { $Parallel } else { $runs.Count }
  $wallMin = [math]::Ceiling($Minutes * 2 + 2)
  Write-Step ("{0} run(s), {1} in parallel, {2} guest minutes each (about {3} min per run)" -f `
      $runs.Count, $limit, $Minutes, $wallMin)

  $active = @()
  $done = @()
  $queue = [System.Collections.Queue]::new()
  $runs | ForEach-Object { $queue.Enqueue($_) }
  while ($queue.Count -gt 0 -or $active.Count -gt 0) {
    while ($queue.Count -gt 0 -and $active.Count -lt $limit) {
      $run = $queue.Dequeue()
      $outDir = Join-Path $QemuRoot $run.Name
      if (Test-Path $outDir) { Remove-Item -Recurse -Force $outDir }
      New-Item -ItemType Directory -Force -Path $outDir | Out-Null
      $buildDir = Join-Path $RepoRoot ".pio\build\$(Get-PioEnv $run.Scenario)"
      $container = "dpv-qemu-$($run.Name)"
      $ErrorActionPreference = 'Continue'
      docker rm -f $container 2>&1 | Out-Null
      $ErrorActionPreference = $previous
      $arguments = @('run', '--rm', '--name', $container,
        '-v', "`"${SimDir}:/sim:ro`"", '-v', "`"${buildDir}:/fw:ro`"", '-v', "`"${outDir}:/out`"",
        '--entrypoint', 'python3', $Image, '-u', '/sim/run.py',
        '--firmware', '/fw/firmware.merged.bin', '--out', '/out', '--scenario', $run.Scenario,
        '--minutes', "$Minutes", '--seed', "$($run.Seed)", '--icount', "$Icount")
      $proc = Start-Process -FilePath 'docker' -ArgumentList $arguments -NoNewWindow -PassThru `
        -RedirectStandardOutput (Join-Path $outDir 'console.log') `
        -RedirectStandardError (Join-Path $outDir 'console.err.log')
      $null = $proc.Handle  # Keeps the exit code available after the process ended
      $active += [pscustomobject]@{ Run = $run; Proc = $proc; OutDir = $outDir }
      Write-Host "  started $($run.Name)"
    }
    Start-Sleep -Seconds 5
    foreach ($item in @($active | Where-Object { $_.Proc.HasExited })) {
      $code = $item.Proc.ExitCode
      $result = if ($code -eq 0) { 'PASS' } elseif ($code -eq 1) { 'FAIL' } else { "ERROR ($code)" }
      Write-Host "  finished $($item.Run.Name): $result"
      $done += [pscustomobject]@{ Name = $item.Run.Name; Code = $code; OutDir = $item.OutDir }
      $active = @($active | Where-Object { $_ -ne $item })
    }
  }

  Write-Step 'Summary'
  $worst = 0
  foreach ($d in ($done | Sort-Object Name)) {
    $reportFile = Join-Path $d.OutDir 'report.json'
    $line = '{0,-16}' -f $d.Name
    if (Test-Path $reportFile) {
      $s = (Get-Content $reportFile -Raw | ConvertFrom-Json).summary
      $heap = if ($s.status_last) { $s.status_last.minFreeHeap } else { '?' }
      $line += ' {0,4} checks, {1,3} failed, guest {2,6}s, minFreeHeap {3}' -f $s.checks, $s.failed, $s.guest_s, $heap
      foreach ($f in @($s.failures | Select-Object -First 3)) {
        $line += "`n      - $($f.name) at $($f.guest_s)s: $($f.detail)"
      }
    } else {
      $line += ' no report.json (see console.log / worker.log)'
    }
    if ($d.Code -eq 0) { Write-Ok $line } else { Write-Fail $line }
    if ($d.Code -ne 0) { $worst = [math]::Max($worst, [math]::Min($d.Code, 2)) }
  }
  Write-Host "Results: .pio/qemu/<scenario>-s<seed>/"
  exit $worst
}
finally {
  Pop-Location
}

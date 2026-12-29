<#
.SYNOPSIS
  Interactive simulation in a self-hosted Velxio web UI (local, Docker, no time limit).
.DESCRIPTION
  Starts the Velxio container "velxio-ui" (http://localhost:3080), applies the local patches
  of sim/velxio/patch_velxio.py, builds the firmware env "qemu" and creates the Velxio project
  .pio/velxio/dpvcontrol.vlx from diagram.json (sim/velxio/make_project.py: all Wokwi parts
  incl. the custom chips, Velxio layout from sim/velxio/layout.json, auto-routed wires).
  Project and firmware are also served by the container under /dpv/ for automation.
  Load in the web UI: File > Open project (.vlx), then File > Upload firmware (.bin), then Run.
  The firmware built here is for the simulator only.
.EXAMPLE
  ./scripts/sim-velxio.ps1            # build, create the project, start or update the container
  ./scripts/sim-velxio.ps1 -NoBuild   # reuse the last qemu build
  ./scripts/sim-velxio.ps1 -Stop      # stop the container (toolchains stay in Docker volumes)
#>
param(
  [switch]$NoBuild,
  [switch]$Stop
)

. "$PSScriptRoot\_common.ps1"
# Pinned for reproducible runs; same image as scripts/sim-qemu.ps1
$Image = 'ghcr.io/davidmonterocrespo24/velxio@sha256:b92c9268f75d57464dd36fedbcd1941f83458c15524f5b5529835f480ba4ee35'
$Container = 'velxio-ui'
$Url = 'http://localhost:3080'
$OutDir = Join-Path $RepoRoot '.pio\velxio'

function Invoke-Docker([string[]]$Arguments) {
  $previous = $ErrorActionPreference
  $ErrorActionPreference = 'Continue'
  try {
    $out = & docker @Arguments 2>&1 | ForEach-Object { "$_" }
    return [pscustomobject]@{ Code = $LASTEXITCODE; Out = $out }
  }
  finally {
    $ErrorActionPreference = $previous
  }
}

Push-Location $RepoRoot
try {
  if ((Invoke-Docker @('info', '--format', '{{.OSType}}')).Code -ne 0) {
    Write-Fail 'Docker is not running. Start Docker Desktop and try again.'
    exit 2
  }
  if ($Stop) {
    $null = Invoke-Docker @('stop', $Container)
    Write-Ok "$Container stopped"
    exit 0
  }

  if (-not $NoBuild) {
    Write-Step 'Building qemu (simulation firmware)'
    if ((Invoke-Pio @('run', '-e', 'qemu')) -ne 0) { Write-Fail 'Build of qemu failed'; exit 2 }
  }
  $firmware = Join-Path $RepoRoot '.pio\build\qemu\firmware.merged.bin'
  if (-not (Test-Path $firmware)) {
    Write-Fail '.pio/build/qemu/firmware.merged.bin is missing. Run without -NoBuild.'
    exit 2
  }

  $state = (Invoke-Docker @('inspect', '-f', '{{.State.Running}}', $Container))
  if ($state.Code -ne 0) {
    Write-Step "Starting $Container (first start installs toolchains, a few minutes)"
    $run = Invoke-Docker @('run', '-d', '--name', $Container, '-p', '3080:80',
      '-v', 'velxio-data:/app/data', '-v', 'velxio-arduino-libs:/root/.arduino15',
      '-v', 'velxio-arduino-user-libs:/root/Arduino', '-v', 'velxio-ccache:/var/cache/ccache',
      '-v', 'velxio-build:/var/lib/velxio-build', $Image)
    if ($run.Code -ne 0) { Write-Fail ($run.Out -join "`n"); exit 2 }
  }
  elseif ("$($state.Out)".Trim() -ne 'true') {
    Write-Step "Starting $Container"
    $null = Invoke-Docker @('start', $Container)
  }

  Write-Step 'Waiting for the web UI'
  $ready = $false
  for ($i = 0; $i -lt 60 -and -not $ready; $i++) {
    try { $ready = (Invoke-WebRequest $Url -UseBasicParsing -TimeoutSec 5).StatusCode -eq 200 }
    catch { Start-Sleep -Seconds 5 }
  }
  if (-not $ready) { Write-Fail "$Url does not answer (docker logs $Container)"; exit 2 }

  Write-Step 'Applying local patches and serving the project under /dpv/'
  $null = Invoke-Docker @('cp', (Join-Path $RepoRoot 'sim\velxio\patch_velxio.py'), "${Container}:/tmp/patch_velxio.py")
  $patch = Invoke-Docker @('exec', $Container, 'python3', '/tmp/patch_velxio.py')
  $patch.Out | ForEach-Object { Write-Host "  $_" }
  if ($patch.Code -ne 0) { Write-Fail 'patch_velxio.py failed'; exit 2 }

  Write-Step 'Creating the Velxio project (chips compiled with the Velxio toolchain)'
  New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
  $chipDir = Join-Path $OutDir 'chips'
  if (Test-Path $chipDir) { Remove-Item -Recurse -Force $chipDir }
  $python = Get-PythonCommand
  $makeProject = Join-Path $RepoRoot 'sim\velxio\make_project.py'
  $diagram = Join-Path $RepoRoot 'diagram.json'
  $vlx = Join-Path $OutDir 'dpvcontrol.vlx'
  & $python $makeProject $diagram $vlx --chip-sources $chipDir | Out-Null
  if ($LASTEXITCODE -ne 0) { Write-Fail 'make_project.py failed'; exit 2 }
  $null = Invoke-Docker @('exec', $Container, 'rm', '-rf', '/tmp/dpv-chips')
  $null = Invoke-Docker @('cp', $chipDir, "${Container}:/tmp/dpv-chips")
  $null = Invoke-Docker @('cp', (Join-Path $RepoRoot 'sim\velxio\compile_chips.sh'), "${Container}:/tmp/compile_chips.sh")
  $compile = Invoke-Docker @('exec', $Container, 'sh', '/tmp/compile_chips.sh', '/tmp/dpv-chips')
  $compile.Out | ForEach-Object { Write-Host "  $_" }
  if ($compile.Code -ne 0) { Write-Fail 'Chip compile failed'; exit 2 }
  Remove-Item -Recurse -Force $chipDir
  $null = Invoke-Docker @('cp', "${Container}:/tmp/dpv-chips", $chipDir)
  & $python $makeProject $diagram $vlx --chip-wasm $chipDir
  if ($LASTEXITCODE -ne 0) { Write-Fail 'make_project.py failed'; exit 2 }
  Copy-Item $firmware (Join-Path $OutDir 'firmware.bin') -Force

  $null = Invoke-Docker @('exec', $Container, 'mkdir', '-p', '/usr/share/nginx/html/dpv')
  $null = Invoke-Docker @('cp', $vlx, "${Container}:/usr/share/nginx/html/dpv/project.vlx")
  $null = Invoke-Docker @('cp', (Join-Path $OutDir 'firmware.bin'), "${Container}:/usr/share/nginx/html/dpv/firmware.bin")

  Write-Ok "Velxio: $Url/editor"
  Write-Host '  File > Open project:    .pio/velxio/dpvcontrol.vlx'
  Write-Host '  File > Upload firmware: .pio/velxio/firmware.bin, then Run'
  Write-Host "  Reload the page once so the patched styles apply."
  exit 0
}
finally {
  Pop-Location
}

$ErrorActionPreference = 'Stop'

$repoRoot = $PSScriptRoot
$ps2build = 'C:\Users\natha\AppData\Local\ps2build\ps2build.exe'
$configPath = Join-Path $repoRoot 'ps2.yaml'
$outDir = Join-Path $repoRoot 'build-gcc'
$distDir = Join-Path $repoRoot 'dist'
$packedElf = Join-Path $outDir 'bin\retroplore-packed.elf'
$destElf = Join-Path $distDir 'retrOPLore.elf'
$sdkHome = if ($env:PS2BUILD_HOME) { $env:PS2BUILD_HOME } else { Split-Path -Parent $ps2build }
$moduleDir = Join-Path $distDir 'modules'

if (-not (Test-Path $ps2build)) {
    Write-Error "ps2build executable not found at $ps2build"
    exit 1
}

Write-Host 'Building retrOPLore with ps2build (gcc)...'
& $ps2build build -c $configPath -o $outDir --toolchain gcc
if ($LASTEXITCODE -ne 0) {
    Write-Error "ps2build failed with exit code $LASTEXITCODE"
    exit $LASTEXITCODE
}

if (-not (Test-Path $packedElf)) {
    Write-Error "Expected packed ELF not found: $packedElf"
    exit 1
}

New-Item -ItemType Directory -Force -Path $moduleDir | Out-Null
Copy-Item -Path $packedElf -Destination $destElf -Force
Copy-Item -Path (Join-Path $sdkHome 'packages/core/mx4sio_bd_mini/bin/mx4sio_bd_mini.irx') -Destination $moduleDir -Force
Copy-Item -Path (Join-Path $sdkHome 'licenses/core/LICENSE') -Destination (Join-Path $moduleDir 'PS2SDK-LICENSE.txt') -Force

$size = (Get-Item $destElf).Length
Write-Host "Built $destElf ($size bytes)"
exit 0

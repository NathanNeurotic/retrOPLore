$ErrorActionPreference = 'Stop'

$repoRoot = Split-Path -Parent $PSScriptRoot
$testsDir = $PSScriptRoot
$binDir = Join-Path $testsDir 'bin'
$loaderInc = Join-Path $repoRoot 'loader\include'
$loaderSrcDir = Join-Path $repoRoot 'loader\src'

$cc = Get-Command gcc -ErrorAction SilentlyContinue
if (-not $cc) {
    $cc = Get-Command clang -ErrorAction SilentlyContinue
}
if (-not $cc) {
    Write-Error 'No host C compiler (gcc or clang) found on PATH.'
    exit 1
}

if (-not (Test-Path $loaderInc) -or -not (Test-Path $loaderSrcDir)) {
    Write-Error "Missing loader directories: $loaderInc / $loaderSrcDir"
    exit 1
}

# Host-testable units in loader/src (exclude PS2-only EE runtime units).
$ps2Only = @('main.c', 'coredir.c', 'launch_093.c', 'launch_093plus.c', 'resolve_usb.c', 'resolve_hdd.c', 'resolve_smb.c', 'resolve_vmc.c')
$hostSrcs = Get-ChildItem -Path $loaderSrcDir -Filter '*.c' -ErrorAction SilentlyContinue |
    Where-Object { $ps2Only -notcontains $_.Name } |
    ForEach-Object { $_.FullName }

if (-not $hostSrcs -or $hostSrcs.Count -eq 0) {
    Write-Error "No host-testable C sources found in $loaderSrcDir"
    exit 1
}

$testFiles = Get-ChildItem -Path $testsDir -Filter 'test_*.c' | Sort-Object Name
if (-not $testFiles -or $testFiles.Count -eq 0) {
    Write-Error "No test_*.c files found in $testsDir"
    exit 1
}

New-Item -ItemType Directory -Force -Path $binDir | Out-Null

$exeExt = if ($IsWindows -or $env:OS -eq 'Windows_NT') { '.exe' } else { '' }
$failures = 0

foreach ($testFile in $testFiles) {
    $outExe = Join-Path $binDir ($testFile.BaseName + $exeExt)
    $compileArgs = @('-Wall', '-Wextra', '-Werror', '-std=c99', "-I$loaderInc", $testFile.FullName) + $hostSrcs + @('-o', $outExe)
    Write-Host "Compiling $($testFile.Name) with $($cc.Name)..."
    & $cc.Source @compileArgs
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Compilation failed for $($testFile.Name)"
        exit 1
    }

    Write-Host "Running $($testFile.BaseName)..."
    & $outExe
    if ($LASTEXITCODE -ne 0) {
        Write-Host "FAIL: $($testFile.BaseName) exited with $LASTEXITCODE" -ForegroundColor Red
        $failures++
    } else {
        Write-Host "PASS: $($testFile.BaseName)" -ForegroundColor Green
    }
}

if ($failures -gt 0) {
    Write-Error "$failures test suite(s) failed."
    exit 1
}

Write-Host "All $($testFiles.Count) host test suite(s) passed." -ForegroundColor Green
exit 0

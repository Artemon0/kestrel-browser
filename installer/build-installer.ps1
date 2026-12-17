#!/usr/bin/env pwsh
# Kestrel Browser — Inno Setup installer build script.
# Stages a clean distribution (if needed) and compiles installer/kestrel-installer.iss
# into dist/kestrel-setup.exe.

$ErrorActionPreference = "Stop"

$scriptDir = Split-Path -Parent $MyInvocation.MyCommand.Definition
$repoRoot = Resolve-Path (Join-Path $scriptDir "..")
$issScript = Join-Path $scriptDir "kestrel-installer.iss"

$isccPaths = @(
    "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe",
    "C:\Program Files (x86)\Inno Setup 6\ISCC.exe",
    "C:\Program Files\Inno Setup 6\ISCC.exe"
)
$iscc = $null
foreach ($p in $isccPaths) {
    if (Test-Path $p) { $iscc = $p; break }
}

if (-not $iscc) {
    $cmd = Get-Command ISCC.exe -ErrorAction SilentlyContinue
    if ($cmd) { $iscc = $cmd.Source }
}

if (-not $iscc) {
    Write-Warning "Inno Setup Compiler (ISCC.exe) was not found."
    Write-Host "Install Inno Setup 6: https://jrsoftware.org/isinfo.php"
    Write-Host "Or run: winget install JRSoftware.InnoSetup"
    exit 1
}

Write-Host "=== Kestrel Browser Installer Builder (Inno Setup) ===" -ForegroundColor Cyan
Write-Host "ISCC: $iscc"
Write-Host "Repo root: $repoRoot"

$buildDir = Join-Path $repoRoot "build"
$distDir = Join-Path $repoRoot "dist\kestrel"
if (-not (Test-Path (Join-Path $distDir "kestrel.exe"))) {
    $packager = Join-Path $repoRoot "scripts\package-windows.ps1"
    if (-not (Test-Path (Join-Path $buildDir "kestrel.exe"))) {
        Write-Warning "build\kestrel.exe was not found. Build the browser first:"
        Write-Host "  .\scripts\build.ps1"
        exit 1
    }
    Write-Host "Staging distribution into dist\kestrel ..."
    & $packager
    if ($LASTEXITCODE -ne 0) {
        Write-Error "Failed to stage the distribution (exit code $LASTEXITCODE)."
    }
}

Write-Host "Compiling installer..." -ForegroundColor Cyan
& $iscc $issScript
$exitCode = $LASTEXITCODE

if ($exitCode -eq 0) {
    $out = Join-Path $repoRoot "dist\kestrel-setup.exe"
    Write-Host "Done: $out" -ForegroundColor Green
} else {
    Write-Error "Installer build failed (exit code $exitCode)."
}

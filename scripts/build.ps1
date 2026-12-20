param(
    [ValidateSet("Debug", "Release")]
    [string]$Config = "Release",
    [switch]$Deploy
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
$localEnv = Join-Path $repoRoot ".env.local.ps1"
if (Test-Path $localEnv) {
    . $localEnv
}

$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
if (-not (Test-Path $vswhere)) {
    throw "vswhere.exe not found. Please install Visual Studio with Desktop development with C++."
}

$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsPath) {
    throw "Visual Studio C++ x64 toolchain not found."
}

$vcvars = Join-Path $vsPath "VC\Auxiliary\Build\vcvars64.bat"
$cmakeExe = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $cmakeExe)) {
    $cmakeCmd = Get-Command cmake -ErrorAction SilentlyContinue
    if (-not $cmakeCmd) { throw "cmake.exe not found." }
    $cmakeExe = $cmakeCmd.Source
}

$buildDir = Join-Path $repoRoot "build\$Config"
$ninjaCmd = Get-Command ninja -ErrorAction SilentlyContinue
$genArgs = if ($ninjaCmd) { "-G Ninja -DCMAKE_BUILD_TYPE=$Config" } else { "-A x64" }

$cmd = "`"$vcvars`" && `"$cmakeExe`" -S `"$repoRoot`" -B `"$buildDir`" $genArgs && `"$cmakeExe`" --build `"$buildDir`" --config $Config"
cmd.exe /c $cmd
if ($LASTEXITCODE -ne 0) {
    throw "Build failed with exit code $LASTEXITCODE"
}

$dllPath = Join-Path $buildDir "hid.dll"
if (-not (Test-Path $dllPath)) {
    $dllPath = Join-Path $buildDir "$Config\hid.dll"
}
if (-not (Test-Path $dllPath)) {
    throw "Built hid.dll not found under $buildDir"
}

Write-Host "Built: $dllPath" -ForegroundColor Green

if ($Deploy) {
    if (-not $env:TR123_GAME_DIR) {
        throw "Set `$env:TR123_GAME_DIR (or define it in gitignored .env.local.ps1) to use -Deploy."
    }
    Copy-Item $dllPath (Join-Path $env:TR123_GAME_DIR "hid.dll") -Force
    $cfgDst = Join-Path $env:TR123_GAME_DIR "RemasteredLaraInClassic.ini"
    if (-not (Test-Path $cfgDst)) {
        Copy-Item (Join-Path $repoRoot "config\RemasteredLaraInClassic.ini") $cfgDst
    }
    Write-Host "Deployed to game directory." -ForegroundColor Cyan
}

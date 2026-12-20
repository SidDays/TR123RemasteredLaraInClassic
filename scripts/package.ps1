param(
    [string]$Version = "1.0.0"
)

$ErrorActionPreference = "Stop"

$repoRoot = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot "build.ps1") -Config Release

$buildDir = Join-Path $repoRoot "build\Release"
$dllPath = Join-Path $buildDir "hid.dll"
if (-not (Test-Path $dllPath)) {
    $dllPath = Join-Path $buildDir "Release\hid.dll"
}
if (-not (Test-Path $dllPath)) {
    throw "Built hid.dll not found under $buildDir"
}

$distDir = Join-Path $repoRoot "dist"
$stageDir = Join-Path $distDir "stage_RemasteredLaraInClassic"
$zipPath = Join-Path $distDir "RemasteredLaraInClassic-v$Version.zip"

if (Test-Path $stageDir) { Remove-Item $stageDir -Recurse -Force }
New-Item -ItemType Directory -Path $stageDir -Force | Out-Null

Copy-Item $dllPath (Join-Path $stageDir "hid.dll")
Copy-Item (Join-Path $repoRoot "config\RemasteredLaraInClassic.ini") (Join-Path $stageDir "RemasteredLaraInClassic.ini")
Copy-Item (Join-Path $repoRoot "README.md") (Join-Path $stageDir "README.md")
Copy-Item (Join-Path $repoRoot "LICENSE") (Join-Path $stageDir "LICENSE")

if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
Compress-Archive -Path (Join-Path $stageDir "*") -DestinationPath $zipPath -CompressionLevel Optimal
Remove-Item $stageDir -Recurse -Force

Write-Host "Packaged: $zipPath" -ForegroundColor Green

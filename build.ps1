$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
Set-Location $root

$cmake = (Get-Command cmake -ErrorAction SilentlyContinue).Source
if (-not $cmake) {
    $cmake = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
}
if (-not (Test-Path $cmake)) {
    throw "cmake not found. Install CMake or Visual Studio C++ tools."
}

if (-not (Test-Path (Join-Path $root "third_party\\onnxruntime\\include\\dml_provider_factory.h"))) {
    Write-Host "Dependencies missing; running setup.ps1..."
    & (Join-Path $root "setup.ps1")
}

& $cmake -S . -B build -G "Visual Studio 18 2026" -A x64
if ($LASTEXITCODE -ne 0) { throw "cmake configure failed" }

& $cmake --build build --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw "cmake build failed" }

$exe = Join-Path $root "build\\bin\\Release\\PUBG-AiAim.exe"
Write-Host ""
Write-Host "Built: $exe"
Write-Host "Run from its own directory so models/ and assets/ resolve:"
Write-Host "  cd $(Split-Path -Parent $exe); .\\PUBG-AiAim.exe"

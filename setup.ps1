$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $MyInvocation.MyCommand.Path
$third = Join-Path $root "third_party"
New-Item -ItemType Directory -Force -Path $third, (Join-Path $root "models"), (Join-Path $root "assets") | Out-Null

function Download($url, $out) {
    if (Test-Path $out) { Write-Host "[skip] $out"; return }
    Write-Host "[download] $url"
    Invoke-WebRequest -Uri $url -OutFile $out -UseBasicParsing
}

# Dear ImGui
$imgui = Join-Path $third "imgui"
if (-not (Test-Path (Join-Path $imgui "imgui.cpp"))) {
    $zip = Join-Path $third "imgui.zip"
    Download "https://github.com/ocornut/imgui/archive/refs/tags/v1.91.8.zip" $zip
    Expand-Archive $zip -DestinationPath $third -Force
    if (Test-Path (Join-Path $third "imgui-1.91.8")) {
        Move-Item (Join-Path $third "imgui-1.91.8") $imgui -Force
    }
}

# nlohmann/json single header
$jsonDir = Join-Path $third "nlohmann"
New-Item -ItemType Directory -Force -Path $jsonDir | Out-Null
$json = Join-Path $jsonDir "json.hpp"
if (-not (Test-Path $json)) {
    Download "https://github.com/nlohmann/json/releases/download/v3.11.3/json.hpp" $json
}

# ONNX Runtime C++ (DirectML)
$ort = Join-Path $third "onnxruntime"
if (-not (Test-Path (Join-Path $ort "include\\dml_provider_factory.h"))) {
    $zip = Join-Path $third "onnxruntime-directml.zip"
    Download "https://github.com/microsoft/onnxruntime/releases/download/v1.22.0/Microsoft.ML.OnnxRuntime.DirectML.1.22.0.nupkg" $zip
    $tmp = Join-Path $third "_ortdml_tmp"
    if (Test-Path $tmp) { Remove-Item -Recurse -Force $tmp }
    Expand-Archive $zip -DestinationPath $tmp -Force
    New-Item -ItemType Directory -Force -Path (Join-Path $ort "include"), (Join-Path $ort "lib") | Out-Null
    Copy-Item (Join-Path $tmp "build\\native\\include\\*") (Join-Path $ort "include") -Force
    Copy-Item (Join-Path $tmp "runtimes\\win-x64\\native\\*") (Join-Path $ort "lib") -Force
    Remove-Item -Recurse -Force $tmp
}

if (-not (Test-Path (Join-Path $root "models\\yolo26s.onnx"))) {
    Write-Host "[warn] models\\yolo26s.onnx is missing. Place a 320x320 YOLO26 ONNX model there."
}
if (-not (Test-Path (Join-Path $root "assets\\weapons.json"))) {
    Write-Host "[warn] assets\weapons.json is missing. Place the weapon recoil table there."
}

Write-Host "Dependencies are ready. Run build.ps1."

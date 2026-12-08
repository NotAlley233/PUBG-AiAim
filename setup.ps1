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

# ONNX Runtime C++ (CPU)
$ort = Join-Path $third "onnxruntime"
if (-not (Test-Path (Join-Path $ort "include\\onnxruntime_cxx_api.h"))) {
    $zip = Join-Path $third "onnxruntime.zip"
    Download "https://github.com/microsoft/onnxruntime/releases/download/v1.22.0/onnxruntime-win-x64-1.22.0.zip" $zip
    Expand-Archive $zip -DestinationPath $third -Force
    if (Test-Path (Join-Path $third "onnxruntime-win-x64-1.22.0")) {
        Move-Item (Join-Path $third "onnxruntime-win-x64-1.22.0") $ort -Force
    }
}

if (-not (Test-Path (Join-Path $root "models\\yolo26s.onnx"))) {
    Write-Host "[warn] models\\yolo26s.onnx is missing. Place a 320x320 YOLO26 ONNX model there."
}
if (-not (Test-Path (Join-Path $root "assets\\weapons.json"))) {
    Write-Host "[warn] assets\weapons.json is missing. Place the weapon recoil table there."
}

Write-Host "Dependencies are ready. Run build.ps1."

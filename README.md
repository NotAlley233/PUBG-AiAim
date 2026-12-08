# PUBG-AiAim

C++20 的 PUBG 视觉辅助工具：**DXGI/GDI 屏幕采集 + ONNX Runtime YOLO 推理 + ImGui 叠加层 + 瞄准/压枪控制**。

![screenshot](docs/screenshot.png)

---

## 1. 功能

| 模块 | 实现 |
|---|---|
| 屏幕采集 | DXGI Desktop Duplication，失败自动回退 GDI BitBlt；以游戏窗口为中心截取 320×320 ROI |
| 游戏窗口 | 识别 `TslGame.exe` 进程 + `UnrealWindow` 类；找不到时采集主屏并显示提示 |
| AI 推理 | ONNX Runtime C++（DirectML GPU，失败自动回退 CPU），支持 YOLO26/YOLOv10 end2end `[1,300,6]` 与 YOLOv8/v11 `[1,6,2100]`/`[1,5,2100]` |
| 瞄准 | FOV、头部/身体选择、目标粘滞、IoU 关联、平滑、最大步长、死区、速度预判、人体化抖动 |
| 扳机 | 可选自动点击、触发半径、冷却，默认关闭 |
| 压枪 | 内置 43 把武器弹道表，按射速间隔逐发补偿，支持水平补偿和强度调节 |
| 叠加层 | 全屏透明置顶窗口，ImGui 绘制目标框、FOV、锁定点、状态文字；菜单关闭时鼠标穿透 |
| 鼠标 | SendInput 相对移动；KMBox UDP 文本协议占位（需按盒子固件调整） |
| 配置 | JSON 读写，运行时热切换大部分参数 |
| UI | ImGui + Win32 + D3D11，中文界面，Insert 开关菜单 |

---

## 2. 目录结构

```
PUBG-AiAim/
├─ CMakeLists.txt
├─ setup.ps1                 # 下载 ImGui / nlohmann / ONNX Runtime
├─ build.ps1                 # VS 2026 + CMake 构建
├─ config.example.json
├─ assets/
│  └─ weapons.json           # 武器弹道数据（UTF-8）
├─ models/
│  └─ yolo26s.onnx           # YOLO26s head/body 模型
├─ src/
│  ├─ main.cpp               # wWinMain / DPI / 工作目录
│  ├─ app.h/.cpp             # 线程编排：采集、推理、瞄准/压枪
│  ├─ overlay.h/.cpp         # D3D11 + ImGui 透明叠加层与菜单
│  ├─ capture.h/.cpp         # DXGI / GDI 采集
│  ├─ detector.h/.cpp        # ONNX Runtime + YOLO 后处理
│  ├─ aim.h/.cpp             # 瞄准控制器 + 压枪控制器
│  ├─ mouse.h/.cpp           # SendInput / KMBox
│  ├─ weapons.h/.cpp         # 武器弹道数据库
│  ├─ config.h/.cpp          # JSON 配置
│  └─ common.h/.cpp          # 基础类型与日志
└─ third_party/              # imgui / nlohmann / onnxruntime
```

---

## 3. 构建

### 环境

- Windows 10/11 x64
- Visual Studio 2026（或 2022，修改 `-G` 生成器）
- CMake ≥ 3.20
- 首次运行 `setup.ps1` 会下载：
  - Dear ImGui v1.91.8
  - nlohmann/json v3.11.3
  - ONNX Runtime 1.22.0 Windows x64 DirectML

### 一键

```powershell
cd C:\dev\EclipseX-uefi\PUBG-AiAim
.\setup.ps1
.\build.ps1
```

### 手动

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64
cmake --build build --config Release --parallel
```

输出：

```text
build\bin\Release\PUBG-AiAim.exe
build\bin\Release\onnxruntime.dll
build\bin\Release\models\yolo26s.onnx
build\bin\Release\assets\weapons.json
```

运行：

```powershell
cd build\bin\Release
.\PUBG-AiAim.exe
```

---

## 4. 使用

- `Insert`：开关 ImGui 菜单（关闭时叠加层鼠标穿透）
- `End`：退出
- `F1`：开关 AI 瞄准
- `F2`：开关压枪
- `F3`：开关叠加层
- 菜单内可设置瞄准键（默认鼠标侧键 1）、FOV、平滑、预判、武器、模型路径等
- 第一次启动会自动生成 `config.json`

### 模型

默认使用 `models/yolo26s.onnx`（YOLO26s，320×320，类别 `head/body`，输出 `[1,300,6]`）。也支持：

- `yolov8s.onnx` / `yolov10s.onnx`：`[1,6,2100]` / `[1,300,6]`
- `yolo11n.onnx`：`[1,5,2100]`，单类别 `person`，会自动当作 body 目标

在“采集 / 模型”页修改路径后点“重新加载模型”。

---

## 5. 配置字段（节选）

```json
{
  "capture": { "roi": 320, "center_y_fix": 9, "backend": "dxgi" },
  "model":   { "path": "models/yolo26s.onnx", "conf": 0.5, "input": 320, "threads": 2 },
  "aim":     { "key": 5, "fov": 160, "head_only": true, "smoothing": 0.35,
               "prediction_ms": 80, "prediction_scale": 1.0, "sensitivity": 1.0 },
  "recoil":  { "enabled": true, "weapon": "m416", "scale": 1.0, "horizontal": true },
  "mouse":   { "driver": "sendinput", "sensitivity": 1.0 },
  "overlay": { "enabled": true, "menu_key": 45 }
}
```

---

## 6. 限制

1. **鼠标**：默认 `SendInput`。部分游戏使用 Raw Input 时合成鼠标可能无效；此时需要自行接入罗技驱动、KMBox 或其它输入设备。KMBox 目前是文本 UDP 占位协议，需按固件修改 `mouse.cpp::kmSend()`。
2. **推理**：默认 DirectML GPU；DirectML 下约 3–6 ms；不可用时自动回退 CPU（约 20–40 ms）。需要更低延迟可换 CUDA/TensorRT，并在 `detector.cpp` 中追加对应 ExecutionProvider。
3. **采集**：DXGI 需要独占输出；OBS 等占用时可能回退 GDI。独占全屏建议使用无边框窗口模式。
4. **压枪**：弹道值是相对补偿量，实际手感取决于游戏内灵敏度、DPI、开镜倍率；用“压枪强度”和“鼠标增益”调参。
5. **游戏更新**：窗口类/进程名变化时修改 `capture.cpp` 的 `looksLikePubgWindow()`。

---

## 7. 第三方与许可

- Dear ImGui — MIT
- nlohmann/json — MIT
- ONNX Runtime — MIT
- `yolo26s.onnx` — Ultralytics YOLO26 模型，元数据标注 AGPL-3.0；仅用于本地研究，请遵守模型许可
- `weapons.json` — 武器弹道数据


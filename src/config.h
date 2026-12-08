#pragma once

#include "common.h"

#include <string>
#include <vector>

namespace aiaim {

struct CaptureConfig {
    int roi = 320;
    int center_y_fix = 9;
    int fps = 144;
    std::string backend = "dxgi";          // dxgi | gdi
    std::string window_class = "UnrealWindow";
};

struct ModelConfig {
    std::string path = "models/yolo26s.onnx";
    float conf = 0.50f;
    int input = 320;
    int threads = 2;
    bool enabled = true;
};

struct AimConfig {
    bool enabled = true;
    int key = 5;                 // VK_XBUTTON1
    float fov = 160.0f;          // radius in capture pixels
    bool head_only = true;
    float body_percent = 0.68f;  // 0..1 from the top of the box
    float smoothing = 0.35f;     // 0..1 per aim tick
    float max_step = 80.0f;      // pixels per tick
    float deadzone = 1.0f;
    float prediction_ms = 80.0f;
    float prediction_scale = 1.0f;
    float humanize = 0.2f;       // random pixels
    bool sticky = true;
    float sensitivity = 1.0f;    // mouse counts per pixel
};

struct TriggerConfig {
    bool enabled = false;
    int key = 0;                 // 0 = same as aim key
    float radius = 6.0f;
    int cooldown_ms = 120;
};

struct RecoilConfig {
    bool enabled = true;
    std::string weapon = "m416";
    float scale = 1.0f;
    bool horizontal = true;
};

struct MouseConfig {
    std::string driver = "sendinput";  // sendinput | kmbox
    std::string km_ip = "192.168.2.188";
    int km_port = 16385;
    float sensitivity = 1.0f;
};

struct OverlayConfig {
    bool enabled = true;
    bool show_boxes = true;
    bool show_fov = true;
    bool show_target = true;
    bool show_labels = true;
    bool menu_on_start = true;
    int menu_key = 0x2D;  // Insert
};

struct Config {
    CaptureConfig capture;
    ModelConfig model;
    AimConfig aim;
    TriggerConfig trigger;
    RecoilConfig recoil;
    MouseConfig mouse;
    OverlayConfig overlay;
};

bool loadConfig(const std::string& path, Config& out);
bool saveConfig(const std::string& path, const Config& cfg);

}  // namespace aiaim

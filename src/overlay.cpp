#include "overlay.h"

#include "app.h"
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);

namespace aiaim {

namespace {

struct KeyOption {
    const char* name;
    int vk;
};

const KeyOption kKeys[] = {
    {"鼠标侧键1", 5},   {"鼠标侧键2", 6},  {"鼠标左键", 1},  {"鼠标右键", 2},
    {"鼠标中键", 4},    {"Shift", 16},     {"Ctrl", 17},     {"Alt", 18},
    {"CapsLock", 20},   {"E", 69},         {"Q", 81},        {"F", 70},
    {"Insert", 45},     {"Home", 36},      {"Delete", 46},   {"F1", 112},
    {"F2", 113},        {"F3", 114},       {"F4", 115},
};

int keyIndexFor(int vk) {
    for (int i = 0; i < static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0])); ++i) {
        if (kKeys[i].vk == vk) return i;
    }
    return 0;
}

bool keyDown(int vk) {
    return (GetAsyncKeyState(vk) & 0x8000) != 0;
}

const char* boolText(bool v) { return v ? "开" : "关"; }

void forceForeground(HWND hwnd) {
    HWND fg = GetForegroundWindow();
    const DWORD fgThread = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    const DWORD selfThread = GetCurrentThreadId();
    bool attached = false;
    if (fgThread && fgThread != selfThread) {
        attached = AttachThreadInput(selfThread, fgThread, TRUE) != FALSE;
    }
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetActiveWindow(hwnd);
    SetFocus(hwnd);
    if (attached) AttachThreadInput(selfThread, fgThread, FALSE);
}

}  // namespace

OverlayUI::OverlayUI(App* app) : app_(app) {}

OverlayUI::~OverlayUI() { shutdown(); }

bool OverlayUI::init() {
    virtualX_ = GetSystemMetrics(SM_XVIRTUALSCREEN);
    virtualY_ = GetSystemMetrics(SM_YVIRTUALSCREEN);
    virtualW_ = GetSystemMetrics(SM_CXVIRTUALSCREEN);
    virtualH_ = GetSystemMetrics(SM_CYVIRTUALSCREEN);
    if (virtualW_ <= 0) virtualW_ = GetSystemMetrics(SM_CXSCREEN);
    if (virtualH_ <= 0) virtualH_ = GetSystemMetrics(SM_CYSCREEN);

    if (!createWindow()) return false;
    if (!createDevice()) return false;

    {
        std::lock_guard<std::recursive_mutex> lock(app_->configMutex());
        menuOpen_ = app_->config().overlay.menu_on_start;
    }
    setMenuOpen(menuOpen_);
    return true;
}

bool OverlayUI::createWindow() {
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = &OverlayUI::WndProc;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = nullptr;
    wc.lpszClassName = L"PUBG-AiAim_overlay";
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        logLine("overlay: RegisterClassExW failed: %lu", GetLastError());
        return false;
    }

    const DWORD exStyle = WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED |
                          WS_EX_NOACTIVATE | WS_EX_TRANSPARENT;
    hwnd_ = CreateWindowExW(exStyle, wc.lpszClassName, L"PUBG-AiAim", WS_POPUP,
                            virtualX_, virtualY_, virtualW_, virtualH_,
                            nullptr, nullptr, wc.hInstance, this);
    if (!hwnd_) {
        logLine("overlay: CreateWindowExW failed: %lu", GetLastError());
        return false;
    }
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
    SetLayeredWindowAttributes(hwnd_, RGB(0, 0, 0), 0, LWA_COLORKEY);
    ShowWindow(hwnd_, SW_SHOW);
    SetWindowPos(hwnd_, HWND_TOPMOST, virtualX_, virtualY_, virtualW_, virtualH_,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    return true;
}

bool OverlayUI::createDevice() {
    DXGI_SWAP_CHAIN_DESC sd{};
    sd.BufferCount = 1;
    sd.BufferDesc.Width = virtualW_;
    sd.BufferDesc.Height = virtualH_;
    sd.BufferDesc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    sd.BufferDesc.RefreshRate.Numerator = 60;
    sd.BufferDesc.RefreshRate.Denominator = 1;
    sd.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    sd.OutputWindow = hwnd_;
    sd.SampleDesc.Count = 1;
    sd.Windowed = TRUE;
    sd.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    D3D_FEATURE_LEVEL feature{};
    HRESULT hr = D3D11CreateDeviceAndSwapChain(
        nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
        levels, 2, D3D11_SDK_VERSION, &sd, &swap_, &device_, &feature, &context_);
    if (FAILED(hr)) {
        hr = D3D11CreateDeviceAndSwapChain(
            nullptr, D3D_DRIVER_TYPE_WARP, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT,
            levels, 2, D3D11_SDK_VERSION, &sd, &swap_, &device_, &feature, &context_);
    }
    if (FAILED(hr)) {
        logLine("overlay: D3D11CreateDeviceAndSwapChain failed: 0x%08lx", hr);
        return false;
    }
    if (!createRenderTarget()) return false;

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;

    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 10.0f;
    style.FrameRounding = 6.0f;
    style.ChildRounding = 6.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding = 6.0f;
    style.WindowBorderSize = 0.0f;
    style.FrameBorderSize = 0.0f;
    style.Colors[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.060f, 0.070f, 0.97f);
    style.Colors[ImGuiCol_TitleBg] = ImVec4(0.09f, 0.10f, 0.12f, 1.0f);
    style.Colors[ImGuiCol_TitleBgActive] = ImVec4(0.10f, 0.11f, 0.14f, 1.0f);
    style.Colors[ImGuiCol_Header] = ImVec4(0.13f, 0.45f, 0.90f, 0.60f);
    style.Colors[ImGuiCol_Button] = ImVec4(0.13f, 0.45f, 0.90f, 0.75f);
    style.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.20f, 0.55f, 1.00f, 0.90f);
    style.Colors[ImGuiCol_SliderGrab] = ImVec4(0.20f, 0.60f, 1.00f, 1.0f);

    const char* fontCandidates[] = {
        "C:\\Windows\\Fonts\\msyh.ttc",
        "C:\\Windows\\Fonts\\msyhbd.ttc",
        "C:\\Windows\\Fonts\\simhei.ttf",
    };
    for (const char* path : fontCandidates) {
        if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) continue;
        ImFontConfig fc;
        fc.OversampleH = 2;
        fc.OversampleV = 2;
        fc.PixelSnapH = true;
        if (io.Fonts->AddFontFromFileTTF(path, 18.0f, &fc, io.Fonts->GetGlyphRangesChineseFull())) {
            break;
        }
    }
    if (io.Fonts->Fonts.empty()) io.Fonts->AddFontDefault();

    if (!ImGui_ImplWin32_Init(hwnd_)) {
        logLine("overlay: ImGui_ImplWin32_Init failed");
        return false;
    }
    if (!ImGui_ImplDX11_Init(device_, context_)) {
        logLine("overlay: ImGui_ImplDX11_Init failed");
        return false;
    }
    imguiReady_ = true;
    logLine("overlay: ready %dx%d at (%d,%d)", virtualW_, virtualH_, virtualX_, virtualY_);
    return true;
}

bool OverlayUI::createRenderTarget() {
    ID3D11Texture2D* back = nullptr;
    if (FAILED(swap_->GetBuffer(0, IID_PPV_ARGS(&back)))) return false;
    const HRESULT hr = device_->CreateRenderTargetView(back, nullptr, &rtv_);
    back->Release();
    return SUCCEEDED(hr);
}

void OverlayUI::destroyRenderTarget() {
    if (rtv_) rtv_->Release();
    rtv_ = nullptr;
}

void OverlayUI::setMenuOpen(bool open) {
    menuOpen_ = open;
    app_->setMenuOpen(open);
    if (!hwnd_) return;
    LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
    if (open) {
        HWND fg = GetForegroundWindow();
        if (fg && fg != hwnd_) previousForeground_ = fg;
        ex &= ~(WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
        SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
        forceForeground(hwnd_);
    } else {
        ex |= (WS_EX_TRANSPARENT | WS_EX_NOACTIVATE);
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        if (previousForeground_ && IsWindow(previousForeground_)) {
            SetForegroundWindow(previousForeground_);
        }
        previousForeground_ = nullptr;
    }
    SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, ex);
}

void OverlayUI::pollHotkeys() {
    int menuKey = 0;
    {
        std::lock_guard<std::recursive_mutex> lock(app_->configMutex());
        menuKey = app_->config().overlay.menu_key;
    }
    bool menuDown = keyDown(menuKey);
    if (menuDown && !menuKeyDown_) setMenuOpen(!menuOpen_);
    menuKeyDown_ = menuDown;

    if (keyDown(VK_END) && !endDown_) {
        quit_ = true;
        app_->requestQuit();
    }
    endDown_ = keyDown(VK_END);

    if (keyDown(VK_F1) && !f1Down_) {
        std::lock_guard<std::recursive_mutex> lock(app_->configMutex());
        app_->config().aim.enabled = !app_->config().aim.enabled;
    }
    f1Down_ = keyDown(VK_F1);

    if (keyDown(VK_F2) && !f2Down_) {
        std::lock_guard<std::recursive_mutex> lock(app_->configMutex());
        app_->config().recoil.enabled = !app_->config().recoil.enabled;
    }
    f2Down_ = keyDown(VK_F2);

    if (keyDown(VK_F3) && !f3Down_) {
        std::lock_guard<std::recursive_mutex> lock(app_->configMutex());
        app_->config().overlay.enabled = !app_->config().overlay.enabled;
    }
    f3Down_ = keyDown(VK_F3);
}

void OverlayUI::run() {
    while (!quit_ && !app_->quitRequested()) {
        MSG msg{};
        while (PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quit_ = true;
                break;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (quit_) break;
        pollHotkeys();
        renderFrame();
    }
    shutdown();
}

void OverlayUI::renderFrame() {
    if (!imguiReady_ || !device_ || !context_ || !swap_ || !rtv_) return;

    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();

    drawOverlay();
    if (menuOpen_) drawMenu();

    ImGui::Render();
    const float clear[4] = {0.0f, 0.0f, 0.0f, 1.0f};
    context_->OMSetRenderTargets(1, &rtv_, nullptr);
    context_->ClearRenderTargetView(rtv_, clear);
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());
    swap_->Present(1, 0);
}

void OverlayUI::drawMenu() {
    std::lock_guard<std::recursive_mutex> lock(app_->configMutex());
    Config& cfg = app_->config();
    AppStatus st = app_->status();

    const ImVec2 pos(24.0f, 24.0f);
    ImGui::SetNextWindowPos(pos, ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(780.0f, 660.0f), ImGuiCond_FirstUseEver);

    bool open = menuOpen_;
    ImGui::Begin("PUBG-AiAim  |  PUBG 视觉辅助", &open,
                 ImGuiWindowFlags_NoCollapse);
    if (open != menuOpen_) setMenuOpen(open);

    static bool firstTab = true;
    const ImGuiTabItemFlags firstFlags = firstTab ? ImGuiTabItemFlags_SetSelected : 0;
    if (ImGui::BeginTabBar("tabs")) {
        if (ImGui::BeginTabItem("瞄准", nullptr, firstFlags)) {
            ImGui::Checkbox("启用 AI 瞄准", &cfg.aim.enabled);
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "F1 切换");

            int ki = keyIndexFor(cfg.aim.key);
            if (ImGui::Combo("瞄准按键", &ki, [](void*, int idx, const char** out) {
                    *out = kKeys[idx].name;
                    return true;
                }, nullptr, static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0])))) {
                cfg.aim.key = kKeys[ki].vk;
            }
            ImGui::SliderFloat("FOV 半径 (px)", &cfg.aim.fov, 20.0f, 600.0f, "%.0f");
            ImGui::Checkbox("只锁头部", &cfg.aim.head_only);
            ImGui::SliderFloat("身体瞄准点", &cfg.aim.body_percent, 0.05f, 0.95f, "%.2f");
            ImGui::SliderFloat("平滑", &cfg.aim.smoothing, 0.01f, 1.0f, "%.2f");
            ImGui::SliderFloat("最大步长 (px)", &cfg.aim.max_step, 1.0f, 400.0f, "%.0f");
            ImGui::SliderFloat("死区 (px)", &cfg.aim.deadzone, 0.0f, 20.0f, "%.1f");
            ImGui::SliderFloat("预判 (ms)", &cfg.aim.prediction_ms, 0.0f, 400.0f, "%.0f");
            ImGui::SliderFloat("预判强度", &cfg.aim.prediction_scale, 0.0f, 3.0f, "%.2f");
            ImGui::SliderFloat("人体化抖动", &cfg.aim.humanize, 0.0f, 5.0f, "%.2f");
            ImGui::Checkbox("目标粘滞", &cfg.aim.sticky);
            ImGui::SliderFloat("鼠标增益", &cfg.aim.sensitivity, 0.1f, 5.0f, "%.2f");
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("扳机")) {
            ImGui::Checkbox("启用 AI 扳机", &cfg.trigger.enabled);
            int ti = (cfg.trigger.key == 0) ? 0 : keyIndexFor(cfg.trigger.key) + 1;
            const char* triggerItems[1 + sizeof(kKeys) / sizeof(kKeys[0])];
            triggerItems[0] = "与瞄准键相同";
            for (int i = 0; i < static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0])); ++i) {
                triggerItems[i + 1] = kKeys[i].name;
            }
            if (ImGui::Combo("扳机按键", &ti, triggerItems,
                             static_cast<int>(sizeof(triggerItems) / sizeof(triggerItems[0])))) {
                cfg.trigger.key = (ti == 0) ? 0 : kKeys[ti - 1].vk;
            }
            ImGui::SliderFloat("触发半径 (px)", &cfg.trigger.radius, 1.0f, 40.0f, "%.0f");
            ImGui::SliderInt("冷却 (ms)", &cfg.trigger.cooldown_ms, 30, 1000);
            ImGui::TextWrapped("提示：扳机与左键瞄准会冲突，建议使用鼠标侧键作为瞄准键。");
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("压枪")) {
            ImGui::Checkbox("启用压枪", &cfg.recoil.enabled);
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "F2 切换");
            std::vector<std::string> labels;
            std::vector<const char*> ptrs;
            int widx = 0;
            const auto& all = app_->weapons().all();
            for (int i = 0; i < static_cast<int>(all.size()); ++i) {
                labels.push_back(all[i].id + "  " + all[i].name);
                if (all[i].id == cfg.recoil.weapon) widx = i;
            }
            for (auto& s : labels) ptrs.push_back(s.c_str());
            if (!ptrs.empty() && ImGui::Combo("当前武器", &widx, ptrs.data(),
                                              static_cast<int>(ptrs.size()))) {
                cfg.recoil.weapon = all[widx].id;
            }
            ImGui::SliderFloat("压枪强度", &cfg.recoil.scale, 0.05f, 3.0f, "%.2f");
            ImGui::Checkbox("水平补偿", &cfg.recoil.horizontal);
            const Weapon* w = app_->weapons().find(cfg.recoil.weapon);
            if (w) {
                ImGui::Text("弹道点数: %zu    射速间隔: %.1f ms    单发: %s",
                            w->pattern.size(), w->shotIntervalMs(), boolText(w->single));
                ImGui::Text("已发射/补偿序号: %d", st.recoilShot);
            } else {
                ImGui::TextColored(ImVec4(1, 0.4f, 0.4f, 1), "未找到武器数据");
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("采集 / 模型")) {
            const char* backends[] = {"dxgi", "gdi"};
            int bi = (cfg.capture.backend == "gdi") ? 1 : 0;
            if (ImGui::Combo("采集方式", &bi, backends, 2)) cfg.capture.backend = backends[bi];
            ImGui::SliderInt("ROI 尺寸", &cfg.capture.roi, 128, 640);
            ImGui::SliderInt("准心 Y 修正", &cfg.capture.center_y_fix, -100, 100);
            ImGui::SliderInt("采集 FPS", &cfg.capture.fps, 30, 240);
            ImGui::Separator();
            char pathBuf[260];
            std::snprintf(pathBuf, sizeof(pathBuf), "%s", cfg.model.path.c_str());
            if (ImGui::InputText("模型路径", pathBuf, sizeof(pathBuf))) {
                cfg.model.path = pathBuf;
            }
            ImGui::SliderFloat("置信度", &cfg.model.conf, 0.05f, 0.95f, "%.2f");
            ImGui::SliderInt("输入尺寸", &cfg.model.input, 160, 640);
            ImGui::SliderInt("ORT 线程", &cfg.model.threads, 1, 16);
            ImGui::Checkbox("启用模型", &cfg.model.enabled);
            if (ImGui::Button("重新加载模型")) app_->reloadModel();
            ImGui::SameLine();
            if (ImGui::Button("保存配置")) app_->saveConfig();
            ImGui::Text("模型: %s", st.modelReady ? st.modelName.c_str() : "未加载");
            if (!st.detectorError.empty()) {
                ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "模型错误: %s", st.detectorError.c_str());
            }
            ImGui::Text("采集: %s  FPS %.1f  游戏窗口: %s", st.captureBackend.c_str(),
                        st.captureFps, st.gameFound ? "已找到" : "未找到");
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("鼠标")) {
            const char* drivers[] = {"sendinput", "kmbox"};
            int di = (cfg.mouse.driver == "kmbox") ? 1 : 0;
            if (ImGui::Combo("驱动", &di, drivers, 2)) {
                cfg.mouse.driver = drivers[di];
            }
            ImGui::SliderFloat("全局鼠标灵敏度", &cfg.mouse.sensitivity, 0.1f, 5.0f, "%.2f");
            if (cfg.mouse.driver == "kmbox") {
                char ip[64];
                std::snprintf(ip, sizeof(ip), "%s", cfg.mouse.km_ip.c_str());
                if (ImGui::InputText("KMBox IP", ip, sizeof(ip))) cfg.mouse.km_ip = ip;
                ImGui::InputInt("KMBox 端口", &cfg.mouse.km_port);
                ImGui::TextWrapped("KMBox 使用可配置的文本 UDP 协议；请按你的盒子固件修改 mouse.cpp 的 kmSend()。");
            } else {
                ImGui::TextWrapped("SendInput 相对鼠标；部分游戏使用 Raw Input 时可能无效。");
            }
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("叠加层")) {
            ImGui::Checkbox("启用叠加层", &cfg.overlay.enabled);
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.5f, 0.8f, 1.0f, 1.0f), "F3 切换");
            ImGui::Checkbox("显示目标框", &cfg.overlay.show_boxes);
            ImGui::Checkbox("显示 FOV", &cfg.overlay.show_fov);
            ImGui::Checkbox("显示锁定目标", &cfg.overlay.show_target);
            ImGui::Checkbox("显示标签", &cfg.overlay.show_labels);
            ImGui::Checkbox("启动时打开菜单", &cfg.overlay.menu_on_start);
            int mi = keyIndexFor(cfg.overlay.menu_key);
            if (ImGui::Combo("菜单热键", &mi, [](void*, int idx, const char** out) {
                    *out = kKeys[idx].name;
                    return true;
                }, nullptr, static_cast<int>(sizeof(kKeys) / sizeof(kKeys[0])))) {
                cfg.overlay.menu_key = kKeys[mi].vk;
            }
            ImGui::TextWrapped("Insert 默认开关菜单；End 退出；F1/F2/F3 切换瞄准/压枪/叠加层。");
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("关于")) {
            ImGui::Text("PUBG-AiAim — PUBG 视觉辅助");
            ImGui::Text("C++20 / Win32 / DirectX 11 / Dear ImGui / ONNX Runtime");
            ImGui::Separator();
            ImGui::Text("模型: %s", st.modelReady ? st.modelName.c_str() : "未加载");
            ImGui::Text("采集: %s  %.1f FPS", st.captureBackend.c_str(), st.captureFps);
            ImGui::Text("推理: %.2f ms  目标数: %d", st.inferMs, st.detections);
            ImGui::Text("瞄准键: %s  目标: %s  距离: %.1f px",
                        st.aimKeyDown ? "按下" : "松开",
                        st.hasTarget ? "锁定" : "无", st.targetDistance);
            ImGui::Separator();
            if (ImGui::Button("保存配置")) app_->saveConfig();
            ImGui::SameLine();
            if (ImGui::Button("退出")) {
                quit_ = true;
                app_->requestQuit();
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    firstTab = false;

    ImGui::Separator();
    ImGui::Text("采集 %.1f FPS | 推理 %.2f ms | 目标 %d | 模型 %s | %s",
                st.captureFps, st.inferMs, st.detections,
                st.modelReady ? "OK" : "OFF",
                menuOpen_ ? "菜单已打开" : "叠加层");
    ImGui::End();
}

void OverlayUI::drawOverlay() {
    Config cfg;
    {
        std::lock_guard<std::recursive_mutex> lock(app_->configMutex());
        cfg = app_->config();
    }
    if (!cfg.overlay.enabled) return;

    const CaptureInfo info = app_->captureInfo();
    const DetectionResult det = app_->detections();
    const AimState aim = app_->aimState();
    const AppStatus st = app_->status();

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    const ImVec2 origin(static_cast<float>(virtualX_), static_cast<float>(virtualY_));

    const float gameCx = (info.gameRect.left + info.gameRect.right) * 0.5f;
    const float gameCy = (info.gameRect.top + info.gameRect.bottom) * 0.5f;
    const ImVec2 crosshair(gameCx - origin.x, gameCy - origin.y);
    const ImVec2 roiOrigin(static_cast<float>(info.roiRect.left) - origin.x,
                           static_cast<float>(info.roiRect.top) - origin.y);

    if (!info.gameFound && !menuOpen_) {
        dl->AddText(ImVec2(24.0f, 24.0f), IM_COL32(255, 210, 80, 230),
                    "等待 PUBG 窗口 (UnrealWindow) ...");
    }

    if (cfg.overlay.show_fov && info.gameFound) {
        dl->AddCircle(crosshair, cfg.aim.fov, IM_COL32(80, 180, 255, 150), 72, 1.6f);
    }

    if (cfg.overlay.show_boxes && det.width > 0 && info.gameFound) {
        for (const auto& d : det.items) {
            const ImU32 color = (d.cls == 0) ? IM_COL32(255, 80, 80, 230)
                                             : IM_COL32(70, 230, 120, 220);
            const ImVec2 p1(roiOrigin.x + d.box.x, roiOrigin.y + d.box.y);
            const ImVec2 p2(p1.x + d.box.w, p1.y + d.box.h);
            dl->AddRect(p1, p2, color, 0.0f, 0, 1.6f);
            if (cfg.overlay.show_labels) {
                char label[64];
                std::snprintf(label, sizeof(label), "%s %.2f", d.cls == 0 ? "head" : "body", d.score);
                dl->AddText(ImVec2(p1.x, p1.y - 16.0f), color, label);
            }
        }
    }

    if (cfg.overlay.show_target && aim.hasTarget && info.gameFound) {
        const ImVec2 ap(roiOrigin.x + aim.aimPoint.x, roiOrigin.y + aim.aimPoint.y);
        dl->AddLine(crosshair, ap, IM_COL32(80, 255, 180, 200), 1.4f);
        dl->AddCircleFilled(ap, 3.0f, IM_COL32(80, 255, 180, 230));
    }

    if (info.gameFound) {
        dl->AddCircleFilled(crosshair, 2.0f, IM_COL32(255, 255, 255, 200));
    }

    char status[256];
    std::snprintf(status, sizeof(status),
                  "PUBG-AiAim | %s | capture %.0f fps | infer %.1f ms | det %d | %s",
                  st.modelReady ? st.modelName.c_str() : "model off",
                  st.captureFps, st.inferMs, st.detections,
                  info.gameFound ? "game found" : "no game");
    if (!menuOpen_) {
        dl->AddText(ImVec2(20.0f, 16.0f), IM_COL32(180, 220, 255, 220), status);
    }
}

LRESULT CALLBACK OverlayUI::WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    OverlayUI* self = reinterpret_cast<OverlayUI*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (self && self->imguiReady_ && ImGui_ImplWin32_WndProcHandler(hwnd, msg, wparam, lparam)) {
        return 1;
    }
    if (self) return self->handleMessage(hwnd, msg, wparam, lparam);
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

LRESULT OverlayUI::handleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam) {
    switch (msg) {
        case WM_SIZE:
            if (swap_ && wparam != SIZE_MINIMIZED) {
                destroyRenderTarget();
                swap_->ResizeBuffers(0, LOWORD(lparam), HIWORD(lparam), DXGI_FORMAT_UNKNOWN, 0);
                createRenderTarget();
            }
            return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_CLOSE:
            quit_ = true;
            app_->requestQuit();
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
        default:
            break;
    }
    return DefWindowProcW(hwnd, msg, wparam, lparam);
}

void OverlayUI::shutdown() {
    if (imguiReady_) {
        ImGui_ImplDX11_Shutdown();
        ImGui_ImplWin32_Shutdown();
        ImGui::DestroyContext();
        imguiReady_ = false;
    }
    destroyRenderTarget();
    if (swap_) swap_->Release();
    swap_ = nullptr;
    if (context_) context_->Release();
    context_ = nullptr;
    if (device_) device_->Release();
    device_ = nullptr;
    if (hwnd_ && IsWindow(hwnd_)) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
}

}  // namespace aiaim

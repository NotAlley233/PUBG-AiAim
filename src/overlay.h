#pragma once

#include "common.h"

namespace aiaim {

class App;

class OverlayUI {
public:
    explicit OverlayUI(App* app);
    ~OverlayUI();

    bool init();
    void run();
    void shutdown();

    void setMenuOpen(bool open);
    bool menuOpen() const { return menuOpen_; }
    void requestQuit() { quit_ = true; }

private:
    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
    LRESULT handleMessage(HWND hwnd, UINT msg, WPARAM wparam, LPARAM lparam);
    bool createWindow();
    bool createDevice();
    bool createRenderTarget();
    void destroyRenderTarget();
    void renderFrame();
    void drawMenu();
    void drawOverlay();
    void pollHotkeys();
    void updateClickThrough();

    App* app_ = nullptr;
    HWND hwnd_ = nullptr;
    int virtualX_ = 0;
    int virtualY_ = 0;
    int virtualW_ = 0;
    int virtualH_ = 0;

    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    IDXGISwapChain* swap_ = nullptr;
    ID3D11RenderTargetView* rtv_ = nullptr;

    bool menuOpen_ = true;
    HWND previousForeground_ = nullptr;
    bool quit_ = false;
    bool imguiReady_ = false;
    bool menuKeyDown_ = false;
    bool f1Down_ = false;
    bool f2Down_ = false;
    bool f3Down_ = false;
    bool endDown_ = false;
};

}  // namespace aiaim

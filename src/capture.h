#pragma once

#include "common.h"
#include "config.h"

#include <string>

namespace aiaim {

struct CaptureInfo {
    RECT gameRect{0, 0, 0, 0};
    RECT roiRect{0, 0, 0, 0};
    RECT monitorRect{0, 0, 0, 0};
    int roiW = 0;
    int roiH = 0;
    bool gameFound = false;
    std::string backend;
};

class Capture {
public:
    Capture();
    ~Capture();

    bool init(const CaptureConfig& cfg);
    bool grab(std::shared_ptr<Frame>& out);
    CaptureInfo snapshot() const;
    void shutdown();

private:
    bool findGameWindow();
    bool initDXGI();
    bool initGDI();
    bool grabDXGI(std::shared_ptr<Frame>& out);
    bool grabGDI(std::shared_ptr<Frame>& out);
    void updateRegion();
    void releaseDXGI();

    CaptureConfig cfg_;
    mutable std::mutex infoMutex_;
    CaptureInfo info_;
    bool useDXGI_ = false;
    bool dxgiReady_ = false;

    // DXGI
    IDXGIFactory1* factory_ = nullptr;
    IDXGIAdapter1* adapter_ = nullptr;
    IDXGIOutput1* output_ = nullptr;
    IDXGIOutputDuplication* duplication_ = nullptr;
    ID3D11Device* device_ = nullptr;
    ID3D11DeviceContext* context_ = nullptr;
    ID3D11Texture2D* staging_ = nullptr;
    int stagingW_ = 0;
    int stagingH_ = 0;

    // GDI
    HDC screenDC_ = nullptr;
    HDC memDC_ = nullptr;
    HBITMAP bitmap_ = nullptr;
    int bitmapW_ = 0;
    int bitmapH_ = 0;
    void* bitmapBits_ = nullptr;

    HWND gameHwnd_ = nullptr;
    int64_t lastFrameMs_ = 0;
};

}  // namespace aiaim

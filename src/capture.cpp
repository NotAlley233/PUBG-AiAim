#include "capture.h"

#include <cstring>

namespace aiaim {

Capture::Capture() = default;

Capture::~Capture() { shutdown(); }

bool Capture::init(const CaptureConfig& cfg) {
    cfg_ = cfg;
    cfg_.roi = std::max(64, std::min(1024, cfg_.roi));
    updateRegion();

    useDXGI_ = (cfg_.backend != "gdi");
    if (useDXGI_) {
        if (initDXGI()) {
            dxgiReady_ = true;
            info_.backend = "DXGI";
            logLine("capture: DXGI duplication ready (%dx%d)", info_.roiW, info_.roiH);
            return true;
        }
        logLine("capture: DXGI init failed, falling back to GDI");
        useDXGI_ = false;
    }
    if (!initGDI()) {
        logLine("capture: GDI init failed");
        return false;
    }
    info_.backend = "GDI";
    logLine("capture: GDI capture ready (%dx%d)", info_.roiW, info_.roiH);
    return true;
}

namespace {

bool isTslGameProcess(HWND hwnd) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (!pid) return false;
    HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!proc) return false;
    wchar_t path[MAX_PATH] = {};
    DWORD size = MAX_PATH;
    const BOOL ok = QueryFullProcessImageNameW(proc, 0, path, &size);
    CloseHandle(proc);
    if (!ok) return false;
    const wchar_t* base = wcsrchr(path, L'\\');
    base = base ? base + 1 : path;
    return wcsstr(base, L"TslGame") != nullptr;
}

bool looksLikePubgWindow(HWND hwnd) {
    if (isTslGameProcess(hwnd)) return true;
    wchar_t cls[128] = {};
    GetClassNameW(hwnd, cls, 127);
    if (_wcsicmp(cls, L"UnrealWindow") != 0) return false;
    wchar_t title[256] = {};
    GetWindowTextW(hwnd, title, 255);
    return wcsstr(title, L"PUBG") != nullptr || wcsstr(title, L"BATTLEGROUNDS") != nullptr;
}

}  // namespace

bool Capture::findGameWindow() {
    gameHwnd_ = nullptr;
    HWND candidate = FindWindowW(L"UnrealWindow", nullptr);
    if (candidate && IsWindowVisible(candidate) && looksLikePubgWindow(candidate)) {
        gameHwnd_ = candidate;
        return true;
    }

    struct Ctx {
        HWND hwnd = nullptr;
    } ctx;
    EnumWindows(
        [](HWND h, LPARAM lp) -> BOOL {
            auto* c = reinterpret_cast<Ctx*>(lp);
            if (!IsWindowVisible(h)) return TRUE;
            if (!looksLikePubgWindow(h)) return TRUE;
            RECT client{};
            if (!GetClientRect(h, &client)) return TRUE;
            if (client.right - client.left < 100 || client.bottom - client.top < 100) return TRUE;
            c->hwnd = h;
            return FALSE;
        },
        reinterpret_cast<LPARAM>(&ctx));
    gameHwnd_ = ctx.hwnd;
    return gameHwnd_ != nullptr;
}

void Capture::updateRegion() {
    RECT game{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    bool found = false;
    if (findGameWindow()) {
        RECT client{};
        if (GetClientRect(gameHwnd_, &client)) {
            POINT tl{client.left, client.top};
            ClientToScreen(gameHwnd_, &tl);
            game = {tl.x, tl.y, tl.x + (client.right - client.left), tl.y + (client.bottom - client.top)};
            found = (game.right - game.left) > 100 && (game.bottom - game.top) > 100;
        }
    }
    if (!found) {
        game = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    }

    const int gw = game.right - game.left;
    const int gh = game.bottom - game.top;
    int cx = game.left + gw / 2;
    int cy = game.top + gh / 2 + cfg_.center_y_fix;

    const int roi = cfg_.roi;
    RECT roiRect{cx - roi / 2, cy - roi / 2, cx - roi / 2 + roi, cy - roi / 2 + roi};

    // Clamp to the monitor containing the crosshair.
    POINT center{cx, cy};
    HMONITOR mon = MonitorFromPoint(center, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(mon, &mi);
    const RECT& mr = mi.rcMonitor;
    if (roiRect.left < mr.left) {
        roiRect.left = mr.left;
        roiRect.right = mr.left + roi;
    }
    if (roiRect.top < mr.top) {
        roiRect.top = mr.top;
        roiRect.bottom = mr.top + roi;
    }
    if (roiRect.right > mr.right) {
        roiRect.right = mr.right;
        roiRect.left = mr.right - roi;
    }
    if (roiRect.bottom > mr.bottom) {
        roiRect.bottom = mr.bottom;
        roiRect.top = mr.bottom - roi;
    }

    std::lock_guard<std::mutex> lock(infoMutex_);
    info_.gameRect = game;
    info_.roiRect = roiRect;
    info_.monitorRect = mr;
    info_.roiW = roi;
    info_.roiH = roi;
    info_.gameFound = found;
}

bool Capture::initDXGI() {
    releaseDXGI();

    if (FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory_)))) {
        return false;
    }

    POINT center{
        (info_.gameRect.left + info_.gameRect.right) / 2,
        (info_.gameRect.top + info_.gameRect.bottom) / 2};
    IDXGIOutput1* chosen = nullptr;
    RECT chosenRect{};

    for (UINT ai = 0; factory_->EnumAdapters1(ai, &adapter_) == S_OK; ++ai) {
        for (UINT oi = 0;; ++oi) {
            IDXGIOutput* out = nullptr;
            if (adapter_->EnumOutputs(oi, &out) != S_OK) break;
            DXGI_OUTPUT_DESC desc{};
            out->GetDesc(&desc);
            const bool contains = PtInRect(&desc.DesktopCoordinates, center);
            if (contains || !chosen) {
                IDXGIOutput1* out1 = nullptr;
                if (SUCCEEDED(out->QueryInterface(IID_PPV_ARGS(&out1)))) {
                    if (chosen) chosen->Release();
                    chosen = out1;
                    chosenRect = desc.DesktopCoordinates;
                    if (contains) {
                        out->Release();
                        break;
                    }
                }
            }
            out->Release();
        }
        if (chosen) break;
        adapter_->Release();
        adapter_ = nullptr;
    }

    if (!chosen || !adapter_) {
        releaseDXGI();
        return false;
    }
    output_ = chosen;
    info_.monitorRect = chosenRect;

    D3D_FEATURE_LEVEL feature = D3D_FEATURE_LEVEL_11_0;
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    if (FAILED(D3D11CreateDevice(adapter_, D3D_DRIVER_TYPE_UNKNOWN, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels, 2,
                                 D3D11_SDK_VERSION, &device_, &feature, &context_))) {
        releaseDXGI();
        return false;
    }
    if (FAILED(output_->DuplicateOutput(device_, &duplication_))) {
        releaseDXGI();
        return false;
    }

    stagingW_ = info_.roiW;
    stagingH_ = info_.roiH;
    D3D11_TEXTURE2D_DESC d{};
    d.Width = stagingW_;
    d.Height = stagingH_;
    d.MipLevels = 1;
    d.ArraySize = 1;
    d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    d.SampleDesc.Count = 1;
    d.Usage = D3D11_USAGE_STAGING;
    d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    if (FAILED(device_->CreateTexture2D(&d, nullptr, &staging_))) {
        releaseDXGI();
        return false;
    }
    return true;
}

void Capture::releaseDXGI() {
    if (staging_) staging_->Release();
    staging_ = nullptr;
    if (duplication_) duplication_->Release();
    duplication_ = nullptr;
    if (context_) context_->Release();
    context_ = nullptr;
    if (device_) device_->Release();
    device_ = nullptr;
    if (output_) output_->Release();
    output_ = nullptr;
    if (adapter_) adapter_->Release();
    adapter_ = nullptr;
    if (factory_) factory_->Release();
    factory_ = nullptr;
    stagingW_ = stagingH_ = 0;
}

bool Capture::grabDXGI(std::shared_ptr<Frame>& out) {
    if (!duplication_) return false;

    DXGI_OUTDUPL_FRAME_INFO info{};
    IDXGIResource* resource = nullptr;
    HRESULT hr = duplication_->AcquireNextFrame(16, &info, &resource);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) return false;
    if (hr == DXGI_ERROR_ACCESS_LOST) {
        logLine("capture: DXGI access lost, reinitializing");
        dxgiReady_ = initDXGI();
        return false;
    }
    if (FAILED(hr)) return false;

    ID3D11Texture2D* tex = nullptr;
    if (FAILED(resource->QueryInterface(IID_PPV_ARGS(&tex)))) {
        resource->Release();
        duplication_->ReleaseFrame();
        return false;
    }

    // Recreate staging if the ROI size changed.
    if (stagingW_ != info_.roiW || stagingH_ != info_.roiH) {
        if (staging_) staging_->Release();
        staging_ = nullptr;
        stagingW_ = info_.roiW;
        stagingH_ = info_.roiH;
        D3D11_TEXTURE2D_DESC d{};
        d.Width = stagingW_;
        d.Height = stagingH_;
        d.MipLevels = 1;
        d.ArraySize = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.SampleDesc.Count = 1;
        d.Usage = D3D11_USAGE_STAGING;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device_->CreateTexture2D(&d, nullptr, &staging_))) {
            tex->Release();
            resource->Release();
            duplication_->ReleaseFrame();
            return false;
        }
    }

    const RECT& mr = info_.monitorRect;
    const RECT& rr = info_.roiRect;
    D3D11_BOX box{};
    box.left = static_cast<UINT>(std::max(0L, rr.left - mr.left));
    box.top = static_cast<UINT>(std::max(0L, rr.top - mr.top));
    box.front = 0;
    box.right = box.left + std::min<UINT>(info_.roiW, mr.right - mr.left - box.left);
    box.bottom = box.top + std::min<UINT>(info_.roiH, mr.bottom - mr.top - box.top);
    box.back = 1;

    context_->CopySubresourceRegion(staging_, 0, 0, 0, 0, tex, 0, &box);
    tex->Release();
    resource->Release();
    duplication_->ReleaseFrame();

    D3D11_MAPPED_SUBRESOURCE mapped{};
    if (FAILED(context_->Map(staging_, 0, D3D11_MAP_READ, 0, &mapped))) return false;

    auto frame = std::make_shared<Frame>();
    frame->width = static_cast<int>(box.right - box.left);
    frame->height = static_cast<int>(box.bottom - box.top);
    frame->ts = nowMs();
    frame->bgra.resize(static_cast<size_t>(frame->width) * frame->height * 4);
    const uint8_t* src = static_cast<const uint8_t*>(mapped.pData);
    for (int y = 0; y < frame->height; ++y) {
        std::memcpy(frame->bgra.data() + static_cast<size_t>(y) * frame->width * 4,
                    src + static_cast<size_t>(y) * mapped.RowPitch,
                    static_cast<size_t>(frame->width) * 4);
    }
    context_->Unmap(staging_, 0);
    out = std::move(frame);
    lastFrameMs_ = out->ts;
    return true;
}

bool Capture::initGDI() {
    if (screenDC_) return true;
    screenDC_ = GetDC(nullptr);
    if (!screenDC_) return false;
    return true;
}

bool Capture::grabGDI(std::shared_ptr<Frame>& out) {
    if (!screenDC_ && !initGDI()) return false;

    const int w = info_.roiW;
    const int h = info_.roiH;
    if (!memDC_ || !bitmap_ || bitmapW_ != w || bitmapH_ != h) {
        if (bitmap_) DeleteObject(bitmap_);
        if (memDC_) DeleteDC(memDC_);
        memDC_ = CreateCompatibleDC(screenDC_);
        bitmap_ = CreateCompatibleBitmap(screenDC_, w, h);
        bitmapW_ = w;
        bitmapH_ = h;
        SelectObject(memDC_, bitmap_);
    }

    if (!BitBlt(memDC_, 0, 0, w, h, screenDC_, info_.roiRect.left, info_.roiRect.top,
                SRCCOPY | CAPTUREBLT)) {
        return false;
    }

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    auto frame = std::make_shared<Frame>();
    frame->width = w;
    frame->height = h;
    frame->ts = nowMs();
    frame->bgra.resize(static_cast<size_t>(w) * h * 4);
    if (GetDIBits(memDC_, bitmap_, 0, h, frame->bgra.data(), &bmi, DIB_RGB_COLORS) == 0) {
        return false;
    }
    out = std::move(frame);
    lastFrameMs_ = out->ts;
    return true;
}

bool Capture::grab(std::shared_ptr<Frame>& out) {
    updateRegion();

    // Keep the capture path's size in sync with the current ROI.
    if (useDXGI_ && dxgiReady_) {
        if (grabDXGI(out)) return true;
        if (stagingW_ != info_.roiW || stagingH_ != info_.roiH) {
            // The frame may have arrived before the ROI size changed.
        }
        return false;
    }

    if (!useDXGI_ && grabGDI(out)) return true;
    return false;
}

CaptureInfo Capture::snapshot() const {
    std::lock_guard<std::mutex> lock(infoMutex_);
    return info_;
}

void Capture::shutdown() {
    releaseDXGI();
    if (bitmap_) DeleteObject(bitmap_);
    bitmap_ = nullptr;
    if (memDC_) DeleteDC(memDC_);
    memDC_ = nullptr;
    if (screenDC_) ReleaseDC(nullptr, screenDC_);
    screenDC_ = nullptr;
    bitmapBits_ = nullptr;
}

}  // namespace aiaim

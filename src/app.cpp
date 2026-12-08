#include "app.h"

#include "overlay.h"

#include <chrono>

namespace aiaim {

App::App() = default;
App::~App() { shutdown(); }

bool App::init() {
    if (!loadConfig("config.json", config_)) {
        aiaim::saveConfig("config.json", config_);
    }
    if (!weapons_.load("assets/weapons.json")) {
        logLine("app: weapons.json load failed: %s", weapons_.lastError().c_str());
    }
    mouse_.init(config_.mouse);
    if (!capture_.init(config_.capture)) {
        logLine("app: capture init failed; UI will still start");
    }
    reloadModel();

    running_ = true;
    captureThread_ = std::thread(&App::captureLoop, this);
    inferThread_ = std::thread(&App::inferLoop, this);
    aimThread_ = std::thread(&App::aimLoop, this);
    logLine("app: initialized");
    return true;
}

bool App::reloadModel() {
    Config cfg;
    {
        std::lock_guard<std::recursive_mutex> lock(configMutex_);
        cfg = config_;
    }
    std::string error;
    std::shared_ptr<Detector> fresh;
    if (cfg.model.enabled) {
        fresh = createDetector(cfg.model, error);
        if (!fresh) {
            logLine("app: detector load failed: %s", error.c_str());
        }
    } else {
        error.clear();
    }

    {
        std::lock_guard<std::mutex> lock(detectorMutex_);
        detector_ = fresh;
    }
    {
        std::lock_guard<std::mutex> lock(statusMutex_);
        status_.modelReady = (fresh != nullptr);
        status_.modelName = fresh ? fresh->name() : "none";
        status_.detectorError = error;
    }
    return fresh != nullptr;
}

bool App::saveConfig() {
    std::lock_guard<std::recursive_mutex> lock(configMutex_);
    return aiaim::saveConfig("config.json", config_);
}

int App::run() {
    OverlayUI ui(this);
    if (!ui.init()) {
        logLine("app: overlay init failed");
        return 1;
    }
    ui.run();
    return 0;
}

void App::shutdown() {
    if (!running_.exchange(false)) return;
    if (captureThread_.joinable()) captureThread_.join();
    if (inferThread_.joinable()) inferThread_.join();
    if (aimThread_.joinable()) aimThread_.join();
    capture_.shutdown();
    {
        std::lock_guard<std::recursive_mutex> lock(configMutex_);
        aiaim::saveConfig("config.json", config_);
    }
    logLine("app: shutdown");
}

void App::captureLoop() {
    CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    int64_t fpsStart = nowMs();
    int frames = 0;
    while (running_) {
        std::shared_ptr<Frame> frame;
        if (capture_.grab(frame) && frame) {
            {
                std::lock_guard<std::mutex> lock(frameMutex_);
                latestFrame_ = frame;
                ++frameSerial_;
            }
            ++frames;
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        const int64_t t = nowMs();
        if (t - fpsStart >= 1000) {
            const float fps = frames * 1000.0f / static_cast<float>(t - fpsStart);
            frames = 0;
            fpsStart = t;
            std::lock_guard<std::mutex> lock(statusMutex_);
            status_.captureFps = fps;
            status_.captureBackend = capture_.snapshot().backend;
            status_.gameFound = capture_.snapshot().gameFound;
        }
    }
    CoUninitialize();
}

void App::inferLoop() {
    uint64_t lastSerial = 0;
    uint64_t inferFrames = 0;
    while (running_) {
        std::shared_ptr<Frame> frame;
        uint64_t serial = 0;
        {
            std::lock_guard<std::mutex> lock(frameMutex_);
            frame = latestFrame_;
            serial = frameSerial_;
        }
        if (!frame || serial == lastSerial) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        lastSerial = serial;

        std::shared_ptr<Detector> detector;
        {
            std::lock_guard<std::mutex> lock(detectorMutex_);
            detector = detector_;
        }

        DetectionResult result;
        result.width = frame->width;
        result.height = frame->height;
        result.ts = frame->ts;

        bool ok = false;
        if (detector && detector->ready()) {
            ok = detector->detect(*frame, result);
        }
        if (!ok) {
            result.items.clear();
        }
        {
            std::lock_guard<std::mutex> lock(detMutex_);
            latestDet_ = result;
            ++detSerial_;
        }
        {
            std::lock_guard<std::mutex> lock(statusMutex_);
            status_.inferMs = result.inferMs;
            status_.detections = static_cast<int>(result.items.size());
        }
        if ((++inferFrames % 120) == 0) {
            logLine("infer: %.2f ms (%s)", result.inferMs,
                    detector ? detector->name().c_str() : "no detector");
        }
    }
}

void App::aimLoop() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
    auto last = std::chrono::steady_clock::now();
    bool wasMenu = true;
    int64_t lastTriggerMs = 0;

    while (running_) {
        const auto nowTp = std::chrono::steady_clock::now();
        float dtMs = std::chrono::duration<float, std::milli>(nowTp - last).count();
        last = nowTp;
        dtMs = clampf(dtMs, 1.0f, 50.0f);

        Config cfg;
        {
            std::lock_guard<std::recursive_mutex> lock(configMutex_);
            cfg = config_;
        }
        DetectionResult det = detections();
        const bool menu = menuOpen_;
        if (menu) {
            if (!wasMenu) {
                aim_.reset();
                recoil_.reset();
            }
            wasMenu = true;
            std::this_thread::sleep_for(std::chrono::milliseconds(5));
            continue;
        }
        wasMenu = false;

        mouse_.setConfig(cfg.mouse);
        const Vec2 crosshair{det.width * 0.5f, det.height * 0.5f - cfg.capture.center_y_fix};
        const bool aimKey = (GetAsyncKeyState(cfg.aim.key) & 0x8000) != 0;
        const bool fire = (GetAsyncKeyState(VK_LBUTTON) & 0x8000) != 0;

        const Weapon* weapon = weapons_.find(cfg.recoil.weapon);
        aim_.update(cfg.aim, cfg.mouse, det, weapon, mouse_, crosshair, aimKey,
                    (cfg.trigger.key != 0) && ((GetAsyncKeyState(cfg.trigger.key) & 0x8000) != 0),
                    dtMs);
        recoil_.update(cfg.recoil, weapon, mouse_, fire, dtMs);

        const AimState aimState = aim_.state();
        if (cfg.trigger.enabled && aimState.hasTarget) {
            const bool triggerAllowed =
                (cfg.trigger.key == 0) ? aimKey : ((GetAsyncKeyState(cfg.trigger.key) & 0x8000) != 0);
            const int64_t t = nowMs();
            if (triggerAllowed && aimState.distance <= cfg.trigger.radius &&
                t - lastTriggerMs >= cfg.trigger.cooldown_ms) {
                lastTriggerMs = t;
                mouse_.leftDown();
                std::this_thread::sleep_for(std::chrono::milliseconds(12));
                mouse_.leftUp();
            }
        }

        {
            std::lock_guard<std::mutex> lock(statusMutex_);
            status_.aimKeyDown = aimKey;
            status_.firing = fire;
            status_.hasTarget = aimState.hasTarget;
            status_.targetDistance = aimState.distance;
            status_.recoilShot = recoil_.shotIndex();
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
}

CaptureInfo App::captureInfo() const {
    return capture_.snapshot();
}

DetectionResult App::detections() const {
    std::lock_guard<std::mutex> lock(detMutex_);
    return latestDet_;
}

AimState App::aimState() const {
    return aim_.state();
}

AppStatus App::status() const {
    std::lock_guard<std::mutex> lock(statusMutex_);
    return status_;
}

void App::requestQuit() {
    running_ = false;
}

}  // namespace aiaim

#pragma once

#include "aim.h"
#include "capture.h"
#include "config.h"
#include "detector.h"
#include "mouse.h"
#include "weapons.h"

#include <memory>
#include <mutex>
#include <string>

namespace aiaim {

struct AppStatus {
    float captureFps = 0.0f;
    float inferMs = 0.0f;
    int detections = 0;
    bool modelReady = false;
    std::string modelName;
    std::string detectorError;
    std::string captureBackend;
    bool gameFound = false;
    bool aimKeyDown = false;
    bool firing = false;
    bool hasTarget = false;
    float targetDistance = 0.0f;
    int recoilShot = 0;
};

class App {
public:
    App();
    ~App();

    bool init();
    int run();
    void shutdown();

    Config& config() { return config_; }
    std::recursive_mutex& configMutex() { return configMutex_; }
    WeaponDatabase& weapons() { return weapons_; }

    CaptureInfo captureInfo() const;
    DetectionResult detections() const;
    AimState aimState() const;
    AppStatus status() const;

    bool reloadModel();
    bool saveConfig();
    void requestQuit();
    bool quitRequested() const { return !running_; }

    void setMenuOpen(bool open) { menuOpen_ = open; }
    bool menuOpen() const { return menuOpen_; }

private:
    void captureLoop();
    void inferLoop();
    void aimLoop();

    Config config_;
    std::recursive_mutex configMutex_;
    WeaponDatabase weapons_;
    Capture capture_;
    std::shared_ptr<Detector> detector_;
    std::mutex detectorMutex_;
    Mouse mouse_;
    AimController aim_;
    RecoilController recoil_;

    std::atomic<bool> running_{false};
    std::atomic<bool> menuOpen_{true};

    mutable std::mutex frameMutex_;
    std::shared_ptr<Frame> latestFrame_;
    uint64_t frameSerial_ = 0;

    mutable std::mutex detMutex_;
    DetectionResult latestDet_;
    uint64_t detSerial_ = 0;

    mutable std::mutex statusMutex_;
    AppStatus status_;

    std::thread captureThread_;
    std::thread inferThread_;
    std::thread aimThread_;
    int64_t lastTriggerMs_ = 0;
};

}  // namespace aiaim

#pragma once

#include "common.h"
#include "config.h"
#include "mouse.h"
#include "weapons.h"

namespace aiaim {

struct AimState {
    bool hasTarget = false;
    Detection target;
    Vec2 aimPoint;       // ROI coordinates
    Vec2 crosshair;      // ROI coordinates
    float distance = 0.0f;
    bool triggerReady = false;
    int patternIndex = 0;
};

class AimController {
public:
    void update(const AimConfig& cfg, const MouseConfig& mouseCfg,
                const DetectionResult& det, const Weapon* weapon,
                Mouse& mouse, Vec2 crosshair, bool aimKeyDown,
                bool triggerKeyDown, float dtMs);

    const AimState& state() const { return state_; }
    void reset();

private:
    AimState state_;
    bool hasLast_ = false;
    RectF lastBox_{};
    Vec2 lastCenter_{};
    Vec2 velocity_{};
    int64_t lastTs_ = 0;
    int64_t lastTriggerMs_ = 0;
    Vec2 targetCenter_{};
    bool triggerWasDown_ = false;
};

class RecoilController {
public:
    void update(const RecoilConfig& cfg, const Weapon* weapon, Mouse& mouse,
                bool firing, float dtMs);
    void reset();
    int shotIndex() const { return shotIndex_; }

private:
    bool wasFiring_ = false;
    int shotIndex_ = 0;
    float accumMs_ = 0.0f;
};

}  // namespace aiaim

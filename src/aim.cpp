#include "aim.h"

#include <random>

namespace aiaim {

namespace {
std::mt19937& rng() {
    static std::mt19937 g(std::random_device{}());
    return g;
}

float randRange(float lo, float hi) {
    std::uniform_real_distribution<float> d(lo, hi);
    return d(rng());
}

Vec2 aimPointFor(const Detection& d, float bodyPercent) {
    if (d.cls == 0) return d.box.center();
    return {d.box.cx(), d.box.y + d.box.h * clampf(bodyPercent, 0.0f, 1.0f)};
}
}  // namespace

void AimController::reset() {
    state_ = {};
    hasLast_ = false;
    lastBox_ = {};
    lastCenter_ = {};
    velocity_ = {};
    lastTs_ = 0;
    targetCenter_ = {};
}

void AimController::update(const AimConfig& cfg, const MouseConfig& mouseCfg,
                           const DetectionResult& det, const Weapon* weapon,
                           Mouse& mouse, Vec2 crosshair, bool aimKeyDown,
                           bool triggerKeyDown, float dtMs) {
    state_.crosshair = crosshair;
    const int64_t now = nowMs();
    (void)weapon;

    if (!cfg.enabled || !aimKeyDown || det.items.empty()) {
        state_.hasTarget = false;
        hasLast_ = false;
        velocity_ = {};
        return;
    }
    if (det.width <= 0 || det.height <= 0) return;

    const Detection* best = nullptr;
    Vec2 bestPoint{};
    float bestCost = 1e9f;
    float bestDist = 0.0f;

    for (const auto& d : det.items) {
        if (d.cls < 0 || d.cls > 1) continue;
        if (cfg.head_only && d.cls != 0) continue;

        const Vec2 p = aimPointFor(d, cfg.body_percent);
        const float dist = (p - crosshair).length();
        if (dist > cfg.fov) continue;

        float cost = dist;
        if (d.cls == 0) cost -= 45.0f;       // prefer head
        cost -= d.score * 15.0f;

        if (cfg.sticky && hasLast_ && iou(lastBox_, d.box) > 0.25f) {
            cost -= 500.0f;                  // keep the current target
        }
        if (cost < bestCost) {
            bestCost = cost;
            best = &d;
            bestPoint = p;
            bestDist = dist;
        }
    }

    if (!best) {
        state_.hasTarget = false;
        hasLast_ = false;
        velocity_ = {};
        return;
    }

    state_.hasTarget = true;
    state_.target = *best;
    state_.aimPoint = bestPoint;
    state_.distance = bestDist;

    const Vec2 center = best->box.center();
    if (lastTs_ > 0 && det.ts > lastTs_) {
        const float dt = static_cast<float>(det.ts - lastTs_) / 1000.0f;
        if (dt > 0.001f && dt < 1.0f) {
            const Vec2 inst = (center - lastCenter_) * (1.0f / dt);
            velocity_ = velocity_ * 0.70f + inst * 0.30f;
            velocity_.x = clampf(velocity_.x, -2500.0f, 2500.0f);
            velocity_.y = clampf(velocity_.y, -2500.0f, 2500.0f);
        }
    }
    lastCenter_ = center;
    lastBox_ = best->box;
    lastTs_ = det.ts;
    hasLast_ = true;

    Vec2 predicted = bestPoint;
    if (cfg.prediction_ms > 0.0f && cfg.prediction_scale > 0.0f) {
        predicted += velocity_ * (cfg.prediction_ms / 1000.0f) * cfg.prediction_scale;
    }

    Vec2 delta = predicted - crosshair;
    const float len = delta.length();
    if (len < cfg.deadzone) return;

    Vec2 move = delta * clampf(cfg.smoothing, 0.01f, 1.0f);
    const float moveLen = move.length();
    if (moveLen > cfg.max_step && moveLen > 0.0f) {
        move = move * (cfg.max_step / moveLen);
    }
    if (cfg.humanize > 0.0f) {
        move.x += randRange(-cfg.humanize, cfg.humanize);
        move.y += randRange(-cfg.humanize, cfg.humanize);
    }

    int dx = static_cast<int>(std::lround(move.x * cfg.sensitivity * mouseCfg.sensitivity));
    int dy = static_cast<int>(std::lround(move.y * cfg.sensitivity * mouseCfg.sensitivity));
    if (dx == 0 && dy == 0 && len > cfg.deadzone) {
        if (std::fabs(move.x) > std::fabs(move.y)) dx = move.x > 0 ? 1 : -1;
        else dy = move.y > 0 ? 1 : -1;
    }
    mouse.moveRelative(dx, dy);

    // Optional auto-trigger. Kept simple: one short click per cooldown.
    if (cfg.enabled && bestDist <= 8.0f) {
        // trigger is handled by App, which owns TriggerConfig
    }
    (void)triggerKeyDown;
    (void)now;
}

void RecoilController::reset() {
    wasFiring_ = false;
    shotIndex_ = 0;
    accumMs_ = 0.0f;
}

void RecoilController::update(const RecoilConfig& cfg, const Weapon* weapon, Mouse& mouse,
                              bool firing, float dtMs) {
    if (!cfg.enabled || (weapon && !weapon->recoil_enabled)) {
        if (wasFiring_) reset();
        return;
    }

    if (!firing) {
        if (wasFiring_) reset();
        return;
    }

    if (!wasFiring_) {
        wasFiring_ = true;
        shotIndex_ = 0;
        accumMs_ = 0.0f;
    }

    const float interval = weapon ? weapon->shotIntervalMs() : 90.0f;
    accumMs_ += std::max(0.0f, dtMs);
    if (accumMs_ > 500.0f) accumMs_ = 500.0f;

    int guard = 0;
    while (accumMs_ >= interval && guard++ < 8) {
        accumMs_ -= interval;
        float v = 0.0f;
        float h = 0.0f;
        if (weapon && !weapon->pattern.empty()) {
            const size_t idx = std::min<size_t>(static_cast<size_t>(shotIndex_), weapon->pattern.size() - 1);
            v = weapon->pattern[idx].vertical;
            h = weapon->pattern[idx].horizontal;
        } else {
            v = 2.0f;
            h = 0.0f;
        }
        const int dy = static_cast<int>(std::lround(v * cfg.scale));
        const int dx = cfg.horizontal ? static_cast<int>(std::lround(h * cfg.scale * 0.2f)) : 0;
        if (dx != 0 || dy != 0) mouse.moveRelative(dx, dy);
        ++shotIndex_;
    }
}

}  // namespace aiaim

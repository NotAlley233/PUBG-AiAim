#include "config.h"

#include "json.hpp"

#include <fstream>

namespace aiaim {

using nlohmann::json;

namespace {

template <typename T>
void getIf(const json& j, const char* key, T& out) {
    if (j.contains(key)) {
        try {
            out = j.at(key).get<T>();
        } catch (...) {
        }
    }
}

}  // namespace

bool loadConfig(const std::string& path, Config& c) {
    std::ifstream f(path);
    if (!f) {
        logLine("config: %s not found, using defaults", path.c_str());
        return false;
    }
    try {
        json j;
        f >> j;

        if (j.contains("capture")) {
            const auto& x = j["capture"];
            getIf(x, "roi", c.capture.roi);
            getIf(x, "center_y_fix", c.capture.center_y_fix);
            getIf(x, "fps", c.capture.fps);
            getIf(x, "backend", c.capture.backend);
            getIf(x, "window_class", c.capture.window_class);
        }
        if (j.contains("model")) {
            const auto& x = j["model"];
            getIf(x, "path", c.model.path);
            getIf(x, "conf", c.model.conf);
            getIf(x, "input", c.model.input);
            getIf(x, "threads", c.model.threads);
            getIf(x, "enabled", c.model.enabled);
        }
        if (j.contains("aim")) {
            const auto& x = j["aim"];
            getIf(x, "enabled", c.aim.enabled);
            getIf(x, "key", c.aim.key);
            getIf(x, "fov", c.aim.fov);
            getIf(x, "head_only", c.aim.head_only);
            getIf(x, "body_percent", c.aim.body_percent);
            getIf(x, "smoothing", c.aim.smoothing);
            getIf(x, "max_step", c.aim.max_step);
            getIf(x, "deadzone", c.aim.deadzone);
            getIf(x, "prediction_ms", c.aim.prediction_ms);
            getIf(x, "prediction_scale", c.aim.prediction_scale);
            getIf(x, "humanize", c.aim.humanize);
            getIf(x, "sticky", c.aim.sticky);
            getIf(x, "sensitivity", c.aim.sensitivity);
        }
        if (j.contains("trigger")) {
            const auto& x = j["trigger"];
            getIf(x, "enabled", c.trigger.enabled);
            getIf(x, "key", c.trigger.key);
            getIf(x, "radius", c.trigger.radius);
            getIf(x, "cooldown_ms", c.trigger.cooldown_ms);
        }
        if (j.contains("recoil")) {
            const auto& x = j["recoil"];
            getIf(x, "enabled", c.recoil.enabled);
            getIf(x, "weapon", c.recoil.weapon);
            getIf(x, "scale", c.recoil.scale);
            getIf(x, "horizontal", c.recoil.horizontal);
        }
        if (j.contains("mouse")) {
            const auto& x = j["mouse"];
            getIf(x, "driver", c.mouse.driver);
            getIf(x, "km_ip", c.mouse.km_ip);
            getIf(x, "km_port", c.mouse.km_port);
            getIf(x, "sensitivity", c.mouse.sensitivity);
        }
        if (j.contains("overlay")) {
            const auto& x = j["overlay"];
            getIf(x, "enabled", c.overlay.enabled);
            getIf(x, "show_boxes", c.overlay.show_boxes);
            getIf(x, "show_fov", c.overlay.show_fov);
            getIf(x, "show_target", c.overlay.show_target);
            getIf(x, "show_labels", c.overlay.show_labels);
            getIf(x, "menu_on_start", c.overlay.menu_on_start);
            getIf(x, "menu_key", c.overlay.menu_key);
        }
        logLine("config: loaded %s", path.c_str());
        return true;
    } catch (const std::exception& e) {
        logLine("config: parse error: %s", e.what());
        return false;
    }
}

bool saveConfig(const std::string& path, const Config& c) {
    json j;
    j["capture"] = {
        {"roi", c.capture.roi},
        {"center_y_fix", c.capture.center_y_fix},
        {"fps", c.capture.fps},
        {"backend", c.capture.backend},
        {"window_class", c.capture.window_class},
    };
    j["model"] = {
        {"path", c.model.path},
        {"conf", c.model.conf},
        {"input", c.model.input},
        {"threads", c.model.threads},
        {"enabled", c.model.enabled},
    };
    j["aim"] = {
        {"enabled", c.aim.enabled},
        {"key", c.aim.key},
        {"fov", c.aim.fov},
        {"head_only", c.aim.head_only},
        {"body_percent", c.aim.body_percent},
        {"smoothing", c.aim.smoothing},
        {"max_step", c.aim.max_step},
        {"deadzone", c.aim.deadzone},
        {"prediction_ms", c.aim.prediction_ms},
        {"prediction_scale", c.aim.prediction_scale},
        {"humanize", c.aim.humanize},
        {"sticky", c.aim.sticky},
        {"sensitivity", c.aim.sensitivity},
    };
    j["trigger"] = {
        {"enabled", c.trigger.enabled},
        {"key", c.trigger.key},
        {"radius", c.trigger.radius},
        {"cooldown_ms", c.trigger.cooldown_ms},
    };
    j["recoil"] = {
        {"enabled", c.recoil.enabled},
        {"weapon", c.recoil.weapon},
        {"scale", c.recoil.scale},
        {"horizontal", c.recoil.horizontal},
    };
    j["mouse"] = {
        {"driver", c.mouse.driver},
        {"km_ip", c.mouse.km_ip},
        {"km_port", c.mouse.km_port},
        {"sensitivity", c.mouse.sensitivity},
    };
    j["overlay"] = {
        {"enabled", c.overlay.enabled},
        {"show_boxes", c.overlay.show_boxes},
        {"show_fov", c.overlay.show_fov},
        {"show_target", c.overlay.show_target},
        {"show_labels", c.overlay.show_labels},
        {"menu_on_start", c.overlay.menu_on_start},
        {"menu_key", c.overlay.menu_key},
    };
    std::ofstream f(path);
    if (!f) {
        logLine("config: cannot write %s", path.c_str());
        return false;
    }
    f << j.dump(2);
    logLine("config: saved %s", path.c_str());
    return true;
}

}  // namespace aiaim

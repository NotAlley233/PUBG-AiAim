#pragma once

#include <string>
#include <vector>
#include <map>

namespace aiaim {

struct RecoilShot {
    int index = 0;
    float vertical = 0.0f;
    float horizontal = 0.0f;
};

struct Weapon {
    std::string id;
    std::string name;
    std::string type;
    bool recoil_enabled = true;
    bool single = false;
    int magazine = 30;
    float speed = 86.0f;  // ms between shots in the original table
    std::vector<RecoilShot> pattern;
    std::map<std::string, float> scopes;
    std::map<std::string, float> muzzle;
    std::map<std::string, float> grip;
    std::map<std::string, float> stock;
    std::map<std::string, float> posture;

    float shotIntervalMs() const {
        // The table uses milliseconds between shots (e.g. M416 = 86).
        if (speed >= 20.0f && speed <= 400.0f) return speed;
        if (speed > 1.0f) return 60000.0f / speed;
        return 100.0f;
    }
};

class WeaponDatabase {
public:
    bool load(const std::string& path);
    const Weapon* find(const std::string& id) const;
    const std::vector<Weapon>& all() const { return weapons_; }
    const std::string& lastError() const { return lastError_; }

private:
    std::vector<Weapon> weapons_;
    std::string lastError_;
};

}  // namespace aiaim

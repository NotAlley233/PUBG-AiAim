#include "weapons.h"

#include "common.h"
#include "json.hpp"

#include <fstream>

namespace aiaim {

using nlohmann::json;

namespace {

void readMap(const json& j, const char* key, std::map<std::string, float>& out) {
    if (!j.contains(key) || !j.at(key).is_object()) return;
    for (auto it = j.at(key).begin(); it != j.at(key).end(); ++it) {
        if (it.value().is_number()) out[it.key()] = it.value().get<float>();
    }
}

}  // namespace

bool WeaponDatabase::load(const std::string& path) {
    weapons_.clear();
    lastError_.clear();

    std::ifstream f(path);
    if (!f) {
        lastError_ = "cannot open " + path;
        logLine("weapons: %s", lastError_.c_str());
        return false;
    }

    try {
        json j;
        f >> j;
        const char* listKey = "\xE6\x9E\xAA\xE6\xA2\xB0\xE5\x88\x97\xE8\xA1\xA8";  // 枪械列表
        if (!j.contains(listKey) || !j.at(listKey).is_object()) {
            lastError_ = "missing 枪械列表";
            return false;
        }
        const auto& list = j.at(listKey);
        for (auto it = list.begin(); it != list.end(); ++it) {
            const auto& w = it.value();
            Weapon weapon;
            weapon.id = it.key();
            weapon.name = w.value("\xE6\x9E\xAA\xE6\xA2\xB0\xE5\x90\x8D\xE7\xA7\xB0", weapon.id);
            weapon.type = w.value("\xE6\x9E\xAA\xE6\xA2\xB0\xE7\xB1\xBB\xE5\x9E\x8B", std::string("rifle"));
            weapon.recoil_enabled = w.value("\xE5\x90\xAF\xE7\x94\xA8\xE5\x8E\x8B\xE6\x9E\xAA", true);
            weapon.single = w.value("\xE5\x8D\x95\xE5\x8F\x91", false);
            weapon.magazine = w.value("\xE5\xAD\x90\xE5\xBC\xB9\xE6\x95\xB0", 30);
            weapon.speed = w.value("speed", 86.0f);

            const char* patternKey = "\xE5\xBC\xB9\xE9\x81\x93";  // 弹道
            if (w.contains(patternKey) && w.at(patternKey).is_array()) {
                for (const auto& s : w.at(patternKey)) {
                    if (!s.is_array() || s.size() < 3) continue;
                    RecoilShot shot;
                    shot.index = s[0].get<int>();
                    shot.vertical = s[1].get<float>();
                    shot.horizontal = s[2].get<float>();
                    weapon.pattern.push_back(shot);
                }
            }
            readMap(w, "\xE5\x80\x8D\xE9\x95\x9C", weapon.scopes);      // 倍镜
            readMap(w, "\xE6\x9E\xAA\xE5\x8F\xA3", weapon.muzzle);      // 枪口
            readMap(w, "\xE6\x8F\xA1\xE6\x8A\x8A", weapon.grip);        // 握把
            readMap(w, "\xE6\x9E\xAA\xE6\x89\x98", weapon.stock);       // 枪托
            readMap(w, "\xE5\xA7\xBF\xE5\x8A\xBF", weapon.posture);     // 姿势

            weapons_.push_back(std::move(weapon));
        }
        logLine("weapons: loaded %zu entries from %s", weapons_.size(), path.c_str());
        return !weapons_.empty();
    } catch (const std::exception& e) {
        lastError_ = e.what();
        logLine("weapons: parse error: %s", e.what());
        return false;
    }
}

const Weapon* WeaponDatabase::find(const std::string& id) const {
    for (const auto& w : weapons_) {
        if (w.id == id) return &w;
    }
    return nullptr;
}

}  // namespace aiaim

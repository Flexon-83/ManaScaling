#pragma once
#include <cmath>
#include <algorithm>
namespace ManaScaling {
struct Settings { bool enabled = true; double percent = 1.0; int baseMana = 10; bool debug = true; };
inline double Multiplier(int maxMana, const Settings& s) noexcept {
    if (!s.enabled || !std::isfinite(s.percent) || s.percent <= 0.0) return 1.0;
    return 1.0 + (std::max)(0.0, double(maxMana) - double(s.baseMana)) * s.percent / 100.0;
}
inline float Damage(float base, double factor) noexcept {
    if (!std::isfinite(base) || base <= 0 || !std::isfinite(factor) || factor <= 1.0) return base;
    const double scaled = double(base) * factor;
    // Avoid exceeding the signed damage range of the game engine.
    return static_cast<float>((std::min)(scaled, 1000000000.0));
}
inline bool IsRune(bool isMagicItem, bool isStackable) noexcept { return isMagicItem && !isStackable; }
}


// Shared layout constants and small helpers of the launcher screens (logical 960x640 canvas,
// LAUNCHER_PLAN.md §4.4).
#pragma once
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "launcher/ui/Gfx.h"

namespace nl {

constexpr nui::Rect kTabBar{40, 92, 880, 36};
constexpr nui::Rect kPanel{32, 134, 896, 406};          // main screen content panel
constexpr nui::Rect kContent{52, 148, 856, 380};        // inside kPanel
constexpr nui::Rect kWizPanel{32, 96, 896, 444};
constexpr nui::Rect kWizContent{60, 112, 840, 414};
constexpr nui::Rect kHelp{44, 546, 872, 30};
constexpr nui::Rect kPrompts{40, 592, 600, 30};
constexpr int kBarH = 44;                                 // bottom button bar of a settings tab

inline std::string pct(float v) { return std::to_string((int)std::lround(v * 100)) + "%"; }
inline std::string fmtX(float v) {
    char b[16];
    snprintf(b, sizeof b, "%.2fx", v);
    return b;
}
inline int indexOf(const std::vector<std::string>& v, const std::string& s, int def = 0) {
    for (size_t i = 0; i < v.size(); i++)
        if (v[i] == s) return (int)i;
    return def;
}
inline std::string lowerAscii(std::string s) {
    for (auto& c : s)
        if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    return s;
}
// Shortens a path from the left to fit maxChars ("...\folder\file.ipa").
inline std::string shortPath(const std::string& p, size_t maxChars) {
    if (p.size() <= maxChars) return p;
    return "..." + p.substr(p.size() - (maxChars - 3));
}
std::string anonymizePath(const std::string& s);   // home folder -> "~" (App.cpp)

}  // namespace nl

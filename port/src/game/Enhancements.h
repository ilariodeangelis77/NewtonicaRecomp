// Optional enhancements / accessibility / practice options (LAUNCHER_PLAN.md §7.9).
// NOT part of the original game. Each hook in src/game/ is guarded by one of these flags, keeps the
// original code path as the default and is marked "ENHANCEMENT" with the original method + address.
// The defaults of nt::EnhancementsCfg reproduce the original exactly.
#pragma once
#include "core/Config.h"

// Current settings (default-constructed = original game until setEnhancements() is called).
const nt::EnhancementsCfg& enh();
// Set by the app (main.cpp) before the game objects are created.
void setEnhancements(const nt::EnhancementsCfg& e);

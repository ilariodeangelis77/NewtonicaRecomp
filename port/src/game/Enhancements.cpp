// See Enhancements.h. Not part of the original binary.
#include "game/Enhancements.h"

static nt::EnhancementsCfg g_enh;

const nt::EnhancementsCfg& enh() { return g_enh; }
void setEnhancements(const nt::EnhancementsCfg& e) { g_enh = e; }

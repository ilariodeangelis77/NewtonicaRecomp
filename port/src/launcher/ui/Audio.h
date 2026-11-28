// NewtUI sounds through the game's own SoundEngine replacement (CAF playback, ios/SoundEngine.cpp).
// Effects are cached per file; music uses background track 0, the 5-second "test music" track 1.
#pragma once
#include <string>

namespace nui {
namespace audio {
bool init(const std::string& device);       // "default" or a device name
void reopen(const std::string& device);
void shutdown();
void setVolumes(float master, float music, float sfx);
void play(const std::string& path, float gain = 1.0f);   // fire-and-forget (full path)
void music(const std::string& path, float gain = 0.4f);  // "" stops; loops
void testMusic(const std::string& path, double now, double seconds);
void update(double now);
}  // namespace audio
}  // namespace nui

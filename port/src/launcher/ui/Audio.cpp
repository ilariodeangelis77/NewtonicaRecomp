#include "launcher/ui/Audio.h"

#include <SDL3/SDL.h>

#include <map>

#include "core/Paths.h"
#include "ios/SoundEngine_ext.h"
#include "ios/ios.h"

namespace nui {
namespace audio {
namespace {
bool gOk = false;
std::map<std::string, UInt32> gFx;
std::string gMusic;
double gTestUntil = 0;
bool gTestPlaying = false;
}  // namespace

bool init(const std::string& device) {
    if (gOk) return true;
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return false;
    if (!SoundEngineExt_open(device.empty() ? nullptr : device.c_str())) SoundEngineExt_open(nullptr);
    gOk = SoundEngine_Initialize(0) == 0;
    return gOk;
}

void reopen(const std::string& device) {
    if (!gOk) return;
    SoundEngineExt_close();
    if (!SoundEngineExt_open(device.c_str())) SoundEngineExt_open(nullptr);
}

void shutdown() {
    if (!gOk) return;
    SoundEngine_Teardown();
    SoundEngineExt_close();
    gFx.clear();
    gOk = false;
}

void setVolumes(float master, float music, float sfx) { SoundEngineExt_setUserVolumes(master, music, sfx); }

void play(const std::string& path, float gain) {
    if (!gOk || path.empty()) return;
    auto it = gFx.find(path);
    if (it == gFx.end()) {
        UInt32 id = 0;
        if (!nt::fileExists(path) || SoundEngine_LoadEffect(path.c_str(), &id) != 0) id = 0;
        it = gFx.emplace(path, id).first;
    }
    if (!it->second) return;
    SoundEngine_SetEffectLevel(it->second, gain);
    SoundEngine_StartEffect(it->second);
}

void music(const std::string& path, float gain) {
    if (!gOk) return;
    if (path.empty()) {
        SoundEngine_PauseBackgroundMusic(0);
        gMusic.clear();
        return;
    }
    if (path != gMusic) {
        if (!nt::fileExists(path) || SoundEngine_LoadBackgroundMusicTrack(path.c_str(), 0, false, true) != 0) return;
        gMusic = path;
    }
    SoundEngine_SetBackgroundMusicVolume(0, gain);
    SoundEngine_StartBackgroundMusic(0);
}

void testMusic(const std::string& path, double now, double seconds) {
    if (!gOk || !nt::fileExists(path)) return;
    if (SoundEngine_LoadBackgroundMusicTrack(path.c_str(), 1, false, true) != 0) return;
    SoundEngine_SetBackgroundMusicVolume(1, 0.8f);
    SoundEngine_StartBackgroundMusic(1);
    if (!gMusic.empty()) SoundEngine_PauseBackgroundMusic(0);
    gTestUntil = now + seconds;
    gTestPlaying = true;
}

void update(double now) {
    if (gTestPlaying && now >= gTestUntil) {
        gTestPlaying = false;
        SoundEngine_UnloadBackgroundMusicTrack(1);
        if (!gMusic.empty()) SoundEngine_StartBackgroundMusic(0);
    }
}

}  // namespace audio
}  // namespace nui

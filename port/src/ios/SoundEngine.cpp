// Replacement for the binary's SoundEngine.cpp (Apple CrashLanding-era sample, modified by Field System
// to have one looping background-music AudioQueue per track slot). Implemented on SDL3 audio:
// a small software mixer with OpenAL-like effect sources and looping music slots.
// All game audio is LPCM 16-bit stereo 44.1 kHz in CAF containers.
#include <SDL3/SDL.h>

#include <algorithm>
#include <map>
#include <memory>
#include <mutex>

#include "core/FileIO.h"
#include "ios/SoundEngine_ext.h"
#include "ios/ios.h"

namespace {
struct Pcm {
    std::vector<int16_t> frames;  // interleaved stereo
    size_t count() const { return frames.size() / 2; }
};

bool loadCaf(const char* path, Pcm& out) {
    std::vector<uint8_t> d;
    if (!path || !nt::readFile(path, d) || d.size() < 8 || memcmp(d.data(), "caff", 4) != 0) {
        NSLog("SoundEngine: cannot load %s", path ? path : "(null)");
        return false;
    }
    auto be64 = [&](size_t p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = v << 8 | d[p + i]; return v; };
    auto be32 = [&](size_t p) { return (uint32_t)d[p] << 24 | d[p + 1] << 16 | d[p + 2] << 8 | d[p + 3]; };
    size_t p = 8;
    uint32_t channels = 2, bits = 16, flags = 2;
    double rate = 44100;
    bool le = true;
    while (p + 12 <= d.size()) {
        std::string type((const char*)&d[p], 4);
        int64_t sz = (int64_t)be64(p + 4);
        size_t body = p + 12;
        if (sz < 0 || body + (size_t)sz > d.size()) sz = (int64_t)(d.size() - body);
        if (type == "desc") {
            uint64_t r = be64(body);
            memcpy(&rate, &r, 8);
            flags = be32(body + 12);
            channels = be32(body + 24);
            bits = be32(body + 28);
            le = (flags & 2) != 0;
            if (memcmp(&d[body + 8], "lpcm", 4) != 0) { NSLog("SoundEngine: %s is not LPCM", path); return false; }
        } else if (type == "data") {
            const uint8_t* s = &d[body + 4];  // skip edit count
            size_t n = (size_t)(sz - 4) / 2;
            std::vector<int16_t> pcm(n);
            for (size_t i = 0; i < n; i++)
                pcm[i] = le ? (int16_t)(s[2 * i] | s[2 * i + 1] << 8) : (int16_t)(s[2 * i] << 8 | s[2 * i + 1]);
            if (channels == 1) {
                out.frames.resize(n * 2);
                for (size_t i = 0; i < n; i++) out.frames[2 * i] = out.frames[2 * i + 1] = pcm[i];
            } else {
                out.frames = std::move(pcm);
            }
        }
        p = body + (size_t)sz;
    }
    (void)bits;
    (void)rate;
    return !out.frames.empty();
}

struct Effect {
    std::shared_ptr<Pcm> pcm;
    bool looping = false, playing = false;
    size_t pos = 0;
    float gain = 1.0f;
};
struct MusicSlot {
    std::shared_ptr<Pcm> pcm;
    bool playing = false;
    size_t pos = 0;
    float volume = 1.0f;
};

std::mutex g_mx;
SDL_AudioStream* g_stream = nullptr;
bool g_alive = false;                      // sOpenALObject != NULL
std::map<UInt32, Effect> g_effects;
UInt32 g_nextId = 1;
std::unique_ptr<MusicSlot> g_music[7];     // sBackgroundTrackMgr[7]
float g_master = 1.0f;                     // gMasterVolumeGain
float g_userMusic = 1.0f, g_userSfx = 1.0f, g_userMaster = 1.0f;  // PC settings (multipliers)
bool g_muted = false;
std::map<std::string, std::shared_ptr<Pcm>> g_cache;

std::shared_ptr<Pcm> load(const char* path) {
    std::string k = path ? path : "";
    auto it = g_cache.find(k);
    if (it != g_cache.end()) return it->second;
    auto p = std::make_shared<Pcm>();
    if (!loadCaf(path, *p)) return nullptr;
    g_cache[k] = p;
    return p;
}

void SDLCALL mix(void*, SDL_AudioStream* stream, int additional, int) {
    int frames = additional / 8;  // float stereo
    if (frames <= 0) return;
    std::vector<float> buf((size_t)frames * 2, 0.0f);
    {
        std::lock_guard<std::mutex> lk(g_mx);
        float sfxGain = g_master * g_userSfx * g_userMaster * (g_muted ? 0.f : 1.f);
        float musGain = g_master * g_userMusic * g_userMaster * (g_muted ? 0.f : 1.f);
        for (auto& kv : g_effects) {
            Effect& e = kv.second;
            if (!e.playing || !e.pcm) continue;
            float g = e.gain * sfxGain / 32768.0f;
            size_t n = e.pcm->count();
            for (int i = 0; i < frames; i++) {
                if (e.pos >= n) {
                    if (e.looping) e.pos = 0;
                    else { e.playing = false; break; }
                }
                buf[2 * i] += e.pcm->frames[2 * e.pos] * g;
                buf[2 * i + 1] += e.pcm->frames[2 * e.pos + 1] * g;
                e.pos++;
            }
            if (e.pos >= n && !e.looping) e.playing = false;
        }
        for (auto& m : g_music) {
            if (!m || !m->playing || !m->pcm) continue;
            float g = m->volume * musGain / 32768.0f;
            size_t n = m->pcm->count();
            for (int i = 0; i < frames; i++) {
                if (m->pos >= n) m->pos = 0;  // BackgroundTrackMgr loops the track
                buf[2 * i] += m->pcm->frames[2 * m->pos] * g;
                buf[2 * i + 1] += m->pcm->frames[2 * m->pos + 1] * g;
                m->pos++;
            }
        }
    }
    for (float& v : buf) v = std::clamp(v, -1.0f, 1.0f);
    SDL_PutAudioStreamData(stream, buf.data(), (int)(buf.size() * sizeof(float)));
}
}  // namespace

// ---------------------------------------------------------------- PC-side controls
void SoundEngineExt_setUserVolumes(float master, float music, float sfx) {
    std::lock_guard<std::mutex> lk(g_mx);
    g_userMaster = master; g_userMusic = music; g_userSfx = sfx;
}
void SoundEngineExt_setMuted(bool m) { std::lock_guard<std::mutex> lk(g_mx); g_muted = m; }
bool SoundEngineExt_open(const char* deviceName) {
    if (g_stream) return true;
    SDL_AudioSpec spec{SDL_AUDIO_F32, 2, 44100};
    SDL_AudioDeviceID dev = SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK;
    if (deviceName && *deviceName && strcmp(deviceName, "default") != 0) {
        int n = 0;
        SDL_AudioDeviceID* ids = SDL_GetAudioPlaybackDevices(&n);
        for (int i = 0; ids && i < n; i++) {
            const char* nm = SDL_GetAudioDeviceName(ids[i]);
            if (nm && strcmp(nm, deviceName) == 0) dev = ids[i];
        }
        SDL_free(ids);
    }
    g_stream = SDL_OpenAudioDeviceStream(dev, &spec, mix, nullptr);
    if (!g_stream) {
        SDL_Log("audio: %s", SDL_GetError());
        return false;
    }
    SDL_ResumeAudioStreamDevice(g_stream);
    return true;
}
void SoundEngineExt_close() {
    if (g_stream) SDL_DestroyAudioStream(g_stream);
    g_stream = nullptr;
}

// ---------------------------------------------------------------- SoundEngine_* (binary API)
OSStatus SoundEngine_Initialize(Float32 rate) {
    SoundEngineExt_open(nullptr);
    return SoundEngine_InitializeOpenAL(rate);
}
OSStatus SoundEngine_Teardown() {
    SoundEngine_TeardownOpenAL();
    std::lock_guard<std::mutex> lk(g_mx);
    for (auto& m : g_music) m.reset();
    return 0;
}
OSStatus SoundEngine_InitializeOpenAL(Float32) {
    std::lock_guard<std::mutex> lk(g_mx);
    g_effects.clear();
    g_alive = true;
    return 0;
}
OSStatus SoundEngine_TeardownOpenAL() {
    std::lock_guard<std::mutex> lk(g_mx);
    g_effects.clear();
    g_alive = false;
    return 0;
}
OSStatus SoundEngine_SetMasterVolume(Float32 v) {
    std::lock_guard<std::mutex> lk(g_mx);
    g_master = v;
    return 0;
}
OSStatus SoundEngine_SetListenerPosition(Float32, Float32, Float32) { return g_alive ? 0 : 1; }

OSStatus SoundEngine_LoadBackgroundMusicTrack(const char* path, int track, Boolean, Boolean) {
    if (!path || track < 0 || track >= 7) return 0;
    auto pcm = load(path);
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_music[track]) g_music[track] = std::make_unique<MusicSlot>();
    g_music[track]->pcm = pcm;
    g_music[track]->pos = 0;
    g_music[track]->playing = false;
    return pcm ? 0 : -1;
}
OSStatus SoundEngine_UnloadBackgroundMusicTrack(int track) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (track >= 0 && track < 7) g_music[track].reset();
    return 0;
}
OSStatus SoundEngine_StartBackgroundMusic(int track) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (track < 0 || track >= 7 || !g_music[track]) return 1;
    g_music[track]->playing = true;
    return 0;
}
OSStatus SoundEngine_PauseBackgroundMusic(int track) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (track < 0 || track >= 7 || !g_music[track]) return 1;
    g_music[track]->playing = false;
    return 0;
}
OSStatus SoundEngine_ResumeBackgroundMusic(int track) { return SoundEngine_StartBackgroundMusic(track); }
OSStatus SoundEngine_SetBackgroundMusicVolume(int track, Float32 v) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (track < 0 || track >= 7 || !g_music[track]) return 1;
    g_music[track]->volume = v;
    return 0;
}

static OSStatus loadEffect(const char* path, bool looping, UInt32* outId) {
    if (!g_alive) return 1;
    auto pcm = load(path);
    if (!pcm) return -1;
    std::lock_guard<std::mutex> lk(g_mx);
    UInt32 id = g_nextId++;
    Effect e;
    e.pcm = pcm;
    e.looping = looping;
    g_effects[id] = e;
    if (outId) *outId = id;
    return 0;
}
OSStatus SoundEngine_LoadEffect(const char* path, UInt32* outId) { return loadEffect(path, false, outId); }
OSStatus SoundEngine_LoadLoopingEffect(const char* loop, const char*, const char*, UInt32* outId) {
    return loadEffect(loop, true, outId);
}
OSStatus SoundEngine_UnloadEffect(UInt32 id) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_alive) return 1;
    return g_effects.erase(id) ? 0 : 2;
}
OSStatus SoundEngine_StartEffect(UInt32 id) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_alive) return 1;
    auto it = g_effects.find(id);
    if (it == g_effects.end()) return 2;
    it->second.pos = 0;  // alSourcePlay restarts a playing source
    it->second.playing = true;
    return 0;
}
OSStatus SoundEngine_StopEffect(UInt32 id, Boolean) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_alive) return 1;
    auto it = g_effects.find(id);
    if (it == g_effects.end()) return 2;
    it->second.playing = false;
    it->second.pos = 0;
    return 0;
}
OSStatus SoundEngine_SetEffectLevel(UInt32 id, Float32 v) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_alive) return 1;
    auto it = g_effects.find(id);
    if (it == g_effects.end()) return 2;
    it->second.gain = v;
    return 0;
}
OSStatus SoundEngine_SetEffectPosition(UInt32 id, Float32, Float32, Float32) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_alive) return 1;
    return g_effects.count(id) ? 0 : 2;  // stereo sources: OpenAL does not spatialize them
}
Boolean SoundEngine_IsPlayingEffect(UInt32 id) {
    std::lock_guard<std::mutex> lk(g_mx);
    if (!g_alive) return 0;
    auto it = g_effects.find(id);
    return it != g_effects.end() && it->second.playing;
}

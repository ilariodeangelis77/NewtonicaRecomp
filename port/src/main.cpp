// Newtonica PC port: plays the role of main.m + UIApplication + newtonicaAppDelegate + EAGLView.
//
// Launch order reproduced from the original (and confirmed in touchHLE's log):
//   1. -[EAGLView initWithCoder:]: createFramebuffer (viewport/scissor 320x480, app still nil),
//      then app = [[newtonica alloc] init]; [app load]; [app initApp:self]
//   2. -applicationDidFinishLaunching: [glView startAnimation] (NSTimer 1/30 s -> drawView),
//      UIAccelerometer updateInterval 0.1 s
//   3. -applicationDidBecomeActive: [glView activate] -> [app resume]
//   4. -[EAGLView layoutSubviews]: createFramebuffer (-> [app setView:]) and one drawView
//   5. run loop: drawView = [app calc]; bind framebuffer; [app draw]; present; [app setDrawDone:1]
// Lifecycle: focus lost -> [app pause:1] (applicationWillResignActive), focus regained ->
// [app resume]; window closed -> [app save] (applicationWillTerminate).
//
// Command line: --portable, --config <file>, --assets <dir>, --import <ipa>, --reimport,
// --fullscreen, --windowed, --scale N, --render hd|original, --orientation ...,
// --no-background-pause, --from-launcher, --preview <seconds> (the launcher's "Apply & test":
// START is tapped after ~2 s, the game quits with 0 after N seconds and does not save).
// Exit codes: 0 normal (also the end of --preview), 1 the window / OpenGL could not be created,
// 2 missing game files, 3 invalid config.json (only with --from-launcher).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <map>

#include "core/Config.h"
#include "core/DumpImport.h"
#include "core/FileIO.h"
#include "core/Log.h"
#include "core/Paths.h"
#include "core/Version.h"
#include "game/CButton.h"
#include "game/CCore.h"
#include "game/CTitle.h"
#include "game/Enhancements.h"
#include "game/newtonica.h"
#include "ios/SoundEngine_ext.h"
#include "ios/ios.h"
#include "ios/platform_paths.h"
#include "ios/runloop.h"
#include "platform/Platform.h"

namespace {
nt::Config g_cfg;
newtonica* g_app = nullptr;
NSTimer* g_animationTimer = nullptr;
bool g_running = true;
plat::Orient g_wantOrient = plat::Orient::CCW;
long g_frame = 0;
double g_preview = 0;  // --preview seconds (0 = off)

// test hooks
bool g_fixedDt = false;
long g_maxFrames = 0, g_dumpEvery = 0;
std::string g_dumpDir;
struct Scripted { double t, dur; float x0, y0, x1, y1; int state; };
std::vector<Scripted> g_script;

const char* env(const char* n) {
#if NEWTONICA_TEST_HOOKS
    const char* v = SDL_getenv(n);
    return v && *v ? v : nullptr;
#else
    (void)n;
    return nullptr;
#endif
}

// ---------------------------------------------------------------- touches (UIKit semantics)
std::map<int, UITouch*> g_touches;  // finger -> live UITouch (same pointer for its whole life)

void deliver(const std::vector<plat::TouchEvent>& evs) {
    if (!g_app) return;
#if NEWTONICA_TEST_HOOKS
    if (env("NEWTONICA_LOG_TOUCHES"))
        for (const auto& e : evs) SDL_Log("touch phase %d finger %d at %.1f,%.1f", e.phase, e.finger, e.x, e.y);
#endif
    // group consecutive events of the same phase into one touches...:withEvent: call
    size_t i = 0;
    while (i < evs.size()) {
        int phase = evs[i].phase;
        NSSet* set = new NSSet();
        std::vector<UITouch*> ended;
        for (; i < evs.size() && evs[i].phase == phase; i++) {
            const plat::TouchEvent& e = evs[i];
            UITouch* t = nullptr;
            auto it = g_touches.find(e.finger);
            if (phase == 0) {
                if (it != g_touches.end()) continue;  // already down
                t = new UITouch();
                t->loc = t->prev = CGPointMake(e.x, e.y);
                g_touches[e.finger] = t;
            } else {
                if (it == g_touches.end()) continue;
                t = it->second;
                t->prev = t->loc;
                t->loc = CGPointMake(e.x, e.y);
                if (phase >= 3) {
                    ended.push_back(t);
                    g_touches.erase(it);
                }
            }
            t->phase = phase;
            set->objects.push_back(t);
        }
        if (!set->objects.empty()) {
            UIEvent* ev = new UIEvent();
            NSSet* all = new NSSet();
            for (auto& kv : g_touches) all->objects.push_back(kv.second);
            for (UITouch* t : set->objects)
                if (std::find(all->objects.begin(), all->objects.end(), t) == all->objects.end()) all->objects.push_back(t);
            ev->all = all;
            switch (phase) {
            case 0: g_app->touchesBegan_withEvent(set, ev); break;
            case 1: g_app->touchesMoved_withEvent(set, ev); break;
            case 3: g_app->touchesEnded_withEvent(set, ev); break;
            default: g_app->touchesCancelled_withEvent(set, ev); break;
            }
            all->release();
            ev->release();
        }
        set->release();
        for (UITouch* t : ended) t->release();
    }
}

// ---------------------------------------------------------------- accelerometer
void accelVector(plat::Orient o, double& x, double& y, double& z) {
    // UIAcceleration of a phone held upright (gravity in device axes), slightly tilted back
    switch (o) {
    case plat::Orient::Portrait: x = 0.0; y = -0.9; z = -0.3; break;
    case plat::Orient::CW: x = 0.9; y = -0.05; z = -0.3; break;
    case plat::Orient::CCW: default: x = -0.9; y = -0.05; z = -0.3; break;
    }
}

void accelerometerDidAccelerate() {  // -[newtonicaAppDelegate accelerometer:didAccelerate:]
    double x, y, z;
    // input.gamepad.motionTilt: the controller's real gravity vector; else the Q/E "phone"
    if (!plat::motionAccel(x, y, z)) accelVector(g_wantOrient, x, y, z);
    if (const char* a = env("NEWTONICA_ACCEL")) sscanf(a, "%lf,%lf,%lf", &x, &y, &z);
    if (g_app) g_app->setAcceleration((float)x, (float)y, (float)z);  // -[EAGLView setAcceleration:::]
}

// ---------------------------------------------------------------- EAGLView
void createFramebuffer() {  // -[EAGLView createFramebuffer] (GL part; FBO made by the platform)
    plat::bindGameFramebuffer();
    glViewport(0, 0, 320, 480);
    glScissor(0, 0, 320, 480);
    glEnable(0x0BA2 /*GL_VIEWPORT: invalid cap, ignored like on the device*/);
    if (g_app) g_app->setView(nullptr);
}

void dumpFrame() {
    if (g_dumpEvery > 0 && g_frame % g_dumpEvery == 0) {
        char name[64];
        snprintf(name, sizeof name, "frame_%05ld.png", g_frame);
        plat::saveFramePNG(g_dumpDir + name, true);
    }
}

// Rumble (enhancement, input.gamepad.rumble > 0): good / bad hits and death are read from the core's
// counters between frames; the game code is not touched. Only +1..3 steps count, so the jumps of
// CONTINUE (restore) and a new game (reset) are ignored.
void watchCoreForRumble() {
    static int prevCount = 0, prevMiss = 0;
    static bool prevDead = false;
    CCore* c = g_app->mCore;
    if (!c) return;
    bool playing = g_app->mTitle && !g_app->mTitle->isActive();
    int dc = c->mHit.count - prevCount, dm = c->mHit.miss - prevMiss;
    bool dead = c->isDead();
    if (playing) {
        if (dead && !prevDead) plat::rumble(1.0f, 0.6f, 650);
        else if (dm >= 1 && dm <= 3) plat::rumble(0.75f, 0.75f, 160);
        else if (dc >= 1 && dc <= 3) plat::rumble(0.25f, 0.15f, 60);
    }
    prevCount = c->mHit.count;
    prevMiss = c->mHit.miss;
    prevDead = dead;
}

// NEWTONICA_PAD="ms:rx=0.9;ms:ry=-1;ms:rx=0;..." drives a virtual SDL gamepad (sticks/triggers in
// -1..1, buttons "hold:a"/"release:a"), so the whole SDL -> InputMapper -> game path is exercised.
struct PadStep { double t; std::string what; bool done; };
std::vector<PadStep> g_padScript;
SDL_Joystick* g_vpad = nullptr;
void runPadScript(double now) {
    for (auto& st : g_padScript) {
        if (st.done || now < st.t) continue;
        st.done = true;
        if (!g_vpad) {
            SDL_VirtualJoystickDesc d;
            SDL_INIT_INTERFACE(&d);
            d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
            d.naxes = SDL_GAMEPAD_AXIS_COUNT;
            d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
            d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
            d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
            d.name = "Newtonica test pad";
            SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
            if (id) g_vpad = SDL_OpenJoystick(id);
            if (!g_vpad) { SDL_Log("test pad: %s", SDL_GetError()); return; }
            plat::useGamepad(id);
            SDL_SetJoystickVirtualAxis(g_vpad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
            SDL_SetJoystickVirtualAxis(g_vpad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
        }
        const std::string& w = st.what;
        SDL_Log("test pad: %s", w.c_str());
        size_t eq = w.find('=');
        if (eq != std::string::npos) {
            std::string ax = w.substr(0, eq);
            float v = std::clamp((float)atof(w.c_str() + eq + 1), -1.0f, 1.0f);
            int a = ax == "lx" ? SDL_GAMEPAD_AXIS_LEFTX : ax == "ly" ? SDL_GAMEPAD_AXIS_LEFTY
                  : ax == "rx" ? SDL_GAMEPAD_AXIS_RIGHTX : ax == "ry" ? SDL_GAMEPAD_AXIS_RIGHTY
                  : ax == "lt" ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : ax == "rt" ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : -1;
            if (a >= 0) {
                bool trig = a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || a == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER;
                SDL_SetJoystickVirtualAxis(g_vpad, a, trig ? (Sint16)std::lround(-32768 + v * 65535)
                                                           : (Sint16)std::lround(v * 32767));
            }
        } else if (w.rfind("hold:a", 0) == 0 || w.rfind("release:a", 0) == 0) {
            SDL_SetJoystickVirtualButton(g_vpad, SDL_GAMEPAD_BUTTON_SOUTH, w[0] == 'h');
        }
    }
}

void drawView() {  // -[EAGLView drawView]
    if (!g_app) return;
    plat::bindGameFramebuffer();
    g_app->calc();
    watchCoreForRumble();
    plat::bindGameFramebuffer();
    g_app->draw();
#if NEWTONICA_TEST_HOOKS
    if (env("NEWTONICA_LOG_SPIN") && g_app->mCore)  // per-frame core spin (speed, axis, quadrant rotation mRotMtx[1])
        SDL_Log("spin f%ld speed %.3f damp %.3f axis %.3f %.3f %.3f m %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f %.5f",
                g_frame, g_app->mCore->mRot[0][0], g_app->mCore->mRot[0][1], g_app->mCore->mAxis.x,
                g_app->mCore->mAxis.y, g_app->mCore->mAxis.z, g_app->mCore->mRotMtx[1][0], g_app->mCore->mRotMtx[1][1],
                g_app->mCore->mRotMtx[1][2], g_app->mCore->mRotMtx[1][4], g_app->mCore->mRotMtx[1][5],
                g_app->mCore->mRotMtx[1][6], g_app->mCore->mRotMtx[1][8], g_app->mCore->mRotMtx[1][9],
                g_app->mCore->mRotMtx[1][10]);
#endif
    dumpFrame();
    if (enh().showTouches) {
        std::vector<std::pair<float, float>> pts;
        for (auto& kv : g_touches) pts.push_back({kv.second->loc.x, kv.second->loc.y});
        plat::setTouchOverlay(pts);
    }
    plat::present(g_app->mAccel.dir);
    if (g_maxFrames > 0 && g_frame + 1 >= g_maxFrames)
        if (const char* f = env("NEWTONICA_WINDOW_SHOT")) plat::saveWindowPNG(f);
    SDL_GL_SwapWindow(plat::window());
    g_app->setDrawDone(1);
    g_frame++;
    // the presentation follows the game's own orientation state (it ignores tilt while paused)
    int d = g_app->mAccel.dir;
    plat::setDisplayOrientation(d == 0 ? plat::Orient::CW : d == 90 ? plat::Orient::Portrait : plat::Orient::CCW);
    if (g_maxFrames > 0 && g_frame >= g_maxFrames) {
        if (const char* f = env("NEWTONICA_FINAL_SHOT")) plat::saveFramePNG(f, false);
        g_running = false;
    }
}

void startAnimation() {  // -[EAGLView startAnimation]
    // ENHANCEMENT slowMotion (practice): the display timer at 20 Hz instead of the original 1/30 s.
    float interval = enh().slowMotion ? 1.0f / 20.0f : 1.0f / 30.0f;
    g_animationTimer = NSTimer::scheduledTimerWithTimeInterval(interval, [] { drawView(); }, true);
}

void parseScript(const char* spec) {
    // "ms:x:y[:dur[:x1:y1]];..." in device points (portrait 320x480), like TOUCHHLE_TAPS
    std::string s = spec;
    size_t p = 0;
    while (p < s.size()) {
        size_t q = s.find(';', p);
        std::string item = s.substr(p, q == std::string::npos ? std::string::npos : q - p);
        p = q == std::string::npos ? s.size() : q + 1;
        double v[6] = {0, 0, 0, 120, -1e9, -1e9};
        int n = sscanf(item.c_str(), "%lf:%lf:%lf:%lf:%lf:%lf", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
        if (n < 3) continue;
        Scripted sc{v[0] / 1000.0, v[3] / 1000.0, (float)v[1], (float)v[2],
                    (float)(n >= 6 ? v[4] : v[1]), (float)(n >= 6 ? v[5] : v[2]), 0};
        g_script.push_back(sc);
    }
}

// NEWTONICA_WINCLICKS="ms:x:y;..." window pixel clicks pushed through SDL's event queue, so the
// whole mouse -> device mapping (scaling, letterbox, rotation) is exercised.
struct WinClick { double t; float x, y; int state; };
std::vector<WinClick> g_winClicks;
void pushWinClicks(double now) {
    for (auto& c : g_winClicks) {
        if (c.state >= 2 || now < c.t + (c.state ? 0.12 : 0.0)) continue;
        SDL_Event e{};
        e.type = c.state == 0 ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
        e.button.windowID = SDL_GetWindowID(plat::window());
        e.button.which = 0;
        e.button.button = SDL_BUTTON_LEFT;
        e.button.down = c.state == 0;
        e.button.clicks = 1;
        e.button.x = c.x;
        e.button.y = c.y;
        SDL_PushEvent(&e);
        c.state++;
    }
}

void scriptedTouches(double now, std::vector<plat::TouchEvent>& out) {
    for (auto& s : g_script) {
        if (s.state == 0 && now >= s.t) {
            s.state = 1;
            out.push_back({0, 9, s.x0, s.y0});
        } else if (s.state == 1 && now >= s.t + s.dur) {
            s.state = 2;
            out.push_back({3, 9, s.x1, s.y1});
        } else if (s.state == 1 && (s.x1 != s.x0 || s.y1 != s.y0)) {
            float t = (float)((now - s.t) / std::max(1e-6, s.dur));
            out.push_back({1, 9, s.x0 + (s.x1 - s.x0) * t, s.y0 + (s.y1 - s.y0) * t});
        }
    }
}

std::string argValue(int argc, char** argv, const char* key) {
    for (int i = 1; i + 1 < argc; i++)
        if (!strcmp(argv[i], key)) return argv[i + 1];
    return "";
}
bool hasArg(int argc, char** argv, const char* key) {
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], key)) return true;
    return false;
}

// After the game imported the files itself, record the source in config.json like the launcher's
// wizard does (only the game.dump_* fields; command-line overrides are not persisted).
void recordImport(const std::string& cfgFile, const std::string& source, const nt::ImportReport& r) {
    nt::Config c;
    c.load(cfgFile);
    c.game.dumpSource = source;
    c.game.dumpVerified = r.unknown == 0;
    c.game.dumpVersion = nt::verifyDump(source).version;
    c.save(cfgFile);
}

bool ensureAssets(const std::string& assetsDir, const std::string& dumpHint, const std::string& cfgFile) {
    std::vector<std::string> missing;
    if (nt::assetsComplete(assetsDir, &missing)) return true;
    for (const std::string& cand : nt::findDumps(dumpHint, nt::Paths::exeDir())) {
        SDL_Log("assets: importing from %s", cand.c_str());
        nt::ImportReport r = nt::importDump(cand, assetsDir);
        if (r.ok) {
            recordImport(cfgFile, cand, r);
            return true;
        }
    }
    // ask the user for the IPA
    std::string msg =
        "Newtonica needs the game files from your own copy of the iPhone app.\n\n"
        "Put \"Newtonica.ipa\" (or the extracted newtonica.app folder) next to newtonica.exe, "
        "or start it with:\n    newtonica.exe --import <path to .ipa>\n\nMissing: " +
        std::to_string(missing.size()) + " files in\n" + assetsDir;
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Newtonica - game files not found", msg.c_str(), nullptr);
    return false;
}

void onExit(int) {  // the game's QUIT button calls exit(0)
    SoundEngineExt_close();
    plat::shutdown();
}

// -[UIApplication openURL:] on iPhone OS 2 opened Safari and terminated the app (the game keeps
// calling openURL every frame after WEB, since it relies on that). Open the page once, then quit
// through applicationWillTerminate (save) like the device did.
bool g_urlOpened = false;
bool openUrlHook(const char* url) {
    if (g_urlOpened) return true;
    g_urlOpened = true;
    if (g_cfg.game.webButton == "archive" && strstr(url, "newtonica.net"))
        SDL_OpenURL("https://web.archive.org/web/2009/http://www.newtonica.net/i/");
    else if (g_cfg.game.webButton != "off")
        SDL_OpenURL(url);
    g_running = false;
    return true;
}
}  // namespace

int main(int argc, char** argv) {
    if (hasArg(argc, argv, "--portable")) nt::Paths::forcePortable(true);
    nt::Log::init("game");
    SDL_Log("Newtonica PC port %s", nt::kVersion);
    // config.json (v2). Exit codes: 0 normal, 2 missing game files, 3 config error (only when started
    // by the launcher, which then explains it; standalone the game falls back to defaults).
    std::string cfgFile = argValue(argc, argv, "--config");
    if (cfgFile.empty()) cfgFile = nt::Paths::configFile();
    std::string cfgErr;
    if (!g_cfg.load(cfgFile, &cfgErr)) {
        if (cfgErr == "invalid" && hasArg(argc, argv, "--from-launcher")) {
            SDL_Log("config: %s is invalid (exit 3)", cfgFile.c_str());
            return 3;
        }
        if (cfgErr == "missing") g_cfg.save(cfgFile);
    } else if (g_cfg.raw == "{}") {
        g_cfg.save(cfgFile);  // migrated from version 1
    }
    // command line overrides
    std::string a;
    if (!(a = argValue(argc, argv, "--assets")).empty()) g_cfg.game.assetsDir = a;
    if (!(a = argValue(argc, argv, "--orientation")).empty()) g_cfg.game.orientation = a;
    if (!(a = argValue(argc, argv, "--render")).empty()) g_cfg.display.render = a;
    if (!(a = argValue(argc, argv, "--scale")).empty()) g_cfg.display.windowScale = atoi(a.c_str());
    if (hasArg(argc, argv, "--fullscreen")) g_cfg.display.mode = "borderless";
    if (hasArg(argc, argv, "--windowed")) g_cfg.display.mode = "windowed";
    if (hasArg(argc, argv, "--no-background-pause")) g_cfg.game.pauseInBackground = false;
    if (!(a = argValue(argc, argv, "--preview")).empty()) {
        g_preview = std::max(1.0, atof(a.c_str()));
        g_cfg.game.pauseInBackground = false;
        SDL_Log("preview: %.0f s", g_preview);
    }
    setEnhancements(g_cfg.enhancements);

    std::string assetsDir = g_cfg.game.assetsDir.empty() ? nt::Paths::defaultAssetsDir() : g_cfg.game.assetsDir;
    std::string importHint = argValue(argc, argv, "--import");
    if (!importHint.empty() && hasArg(argc, argv, "--reimport")) {
        nt::ImportReport r = nt::importDump(importHint, assetsDir);
        if (!r.ok) SDL_Log("import failed: %s", r.message.c_str());
        else recordImport(cfgFile, importHint, r);
    }
    if (!ensureAssets(assetsDir, importHint, cfgFile)) return 2;
    ios::setAssetsDir(assetsDir);
    ios::setOverrideDir(g_cfg.game.overrideDir);
    std::string docs = nt::Paths::data("Documents/");
    nt::makeDirs(docs);
    ios::setDocumentsDir(docs);

    if (const char* v = env("NEWTONICA_FIXED_DT")) g_fixedDt = atoi(v) != 0;
    if (const char* v = env("NEWTONICA_MAX_FRAMES")) g_maxFrames = atol(v);
    if (const char* v = env("NEWTONICA_DUMP_EVERY")) g_dumpEvery = atol(v);
    if (const char* v = env("NEWTONICA_DUMP_DIR")) g_dumpDir = std::string(v) + "/";
    if (const char* v = env("NEWTONICA_TAPS")) parseScript(v);
    if (const char* v = env("NEWTONICA_PAD")) {
        std::string sp = v;
        size_t p = 0;
        while (p < sp.size()) {
            size_t q = sp.find(';', p);
            std::string item = sp.substr(p, q == std::string::npos ? std::string::npos : q - p);
            p = q == std::string::npos ? sp.size() : q + 1;
            size_t c = item.find(':');
            if (c != std::string::npos) g_padScript.push_back({atof(item.c_str()) / 1000.0, item.substr(c + 1), false});
        }
    }
    if (const char* v = env("NEWTONICA_WINCLICKS")) {
        double t; float x, y;
        for (const char* q = v; q && *q; q = strchr(q, ';') ? strchr(q, ';') + 1 : nullptr)
            if (sscanf(q, "%lf:%f:%f", &t, &x, &y) == 3) g_winClicks.push_back({t / 1000.0, x, y, 0});
    }
    if (const char* v = env("NEWTONICA_RNG")) ios::setRandomMode(!strcmp(v, "touchhle") ? 1 : 0);
    if (const char* v = env("NEWTONICA_DOCS")) ios::setDocumentsDir(v);
    if (!g_dumpDir.empty()) nt::makeDirs(g_dumpDir);

    if (!plat::init(g_cfg)) {
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Newtonica", SDL_GetError(), nullptr);
        return 1;
    }
    g_wantOrient = plat::displayOrientation();
    SoundEngineExt_open(g_cfg.audio.device.c_str());
    SoundEngineExt_setUserVolumes(g_cfg.audio.master, g_cfg.audio.music, g_cfg.audio.sfx);
    ios_setExitHook(onExit);
    ios_setOpenURLHook(openUrlHook);

    // +[newtonicaAppDelegate initialize]: srandom((uint)mach_absolute_time())
    unsigned seed = (unsigned)SDL_GetPerformanceCounter();
    if (g_cfg.enhancements.fixedSeed != 0) seed = (unsigned)g_cfg.enhancements.fixedSeed;  // developer option
    if (const char* v = env("NEWTONICA_SEED")) seed = (unsigned)strtoul(v, nullptr, 10);
    ios_srandom(seed);

    // 1. -[EAGLView initWithCoder:]
    createFramebuffer();
    g_app = (newtonica*)(new newtonica())->init();
    g_app->load();
    g_app->initApp(nullptr);
    // 2. -applicationDidFinishLaunching:
    NSLog("applicationDidFinishLaunching");
    startAnimation();
    NSTimer::scheduledTimerWithTimeInterval(0.1, [] { accelerometerDidAccelerate(); }, true);
    // 3. -applicationDidBecomeActive:
    NSLog("applicationDidBecomeActive");
    g_app->resume();
    // 4. -[EAGLView layoutSubviews]
    createFramebuffer();
    drawView();
    if (g_preview > 0) {
        // "Apply & test": tap START after 2 s (where the title actually put it: the layout differs
        // when a suspended game offers CONTINUE). Button origin is in centred GL points.
        CButton* start = g_app->mButton[0];
        float px = 60.0f, py = 240.0f;
        if (start) {
            px = start->mRect.origin.x + 160.0f;
            py = 240.0f - start->mRect.origin.y;
        }
        g_script.push_back({2.0, 0.12, px, py, px, py, 0});
    }

    double t0 = plat::nowSeconds(), vbase = 0;
    double vnow = 0;
    bool active = true;
    while (g_running) {
        std::vector<plat::TouchEvent> evs;
        pushWinClicks(vnow);
        runPadScript(vnow);
        if (!plat::pumpEvents(evs)) break;
        plat::Hotkeys hk = plat::takeHotkeys();
        if (hk.rotate) {
            // Q/E: turn the virtual phone (CCW landscape -> portrait -> CW landscape)
            int o = g_wantOrient == plat::Orient::CCW ? 0 : g_wantOrient == plat::Orient::Portrait ? 1 : 2;
            o = std::clamp(o + hk.rotate, 0, 2);
            g_wantOrient = o == 0 ? plat::Orient::CCW : o == 1 ? plat::Orient::Portrait : plat::Orient::CW;
        }
        if (hk.pause && g_app) {
            // gamepad / keyboard "pause": the game's own focus-loss pause (PAUSED, tap to continue)
            if ((int)g_app->isPaused() > 0) { NSLog("applicationDidBecomeActive"); g_app->resume(); }
            else if ((int)g_app->isPaused() == 0) { NSLog("applicationWillResignActive"); g_app->pause(1); }
        }
        if (hk.screenshot) {
            std::string f = nt::Paths::data("screenshots/");
            nt::makeDirs(f);
            char name[64];
            snprintf(name, sizeof name, "newtonica_%ld.png", (long)time(nullptr));
            plat::saveFramePNG(f + name, false);
        }
        bool focused = plat::windowFocused();
        if (!g_fixedDt && focused != active) {
            active = focused;
            if (g_cfg.game.pauseInBackground) {
                if (!active) { NSLog("applicationWillResignActive"); g_app->pause(1); }
                else { NSLog("applicationDidBecomeActive"); g_app->resume(); }
            }
            SoundEngineExt_setMuted(!active && g_cfg.audio.muteInBackground);
        }
        if (g_fixedDt) {
            vnow += (double)(1.0f / 30.0f);  // exactly the animation timer interval
        } else {
            double real = plat::nowSeconds() - t0;
            if (real - vbase - vnow > 0.25) vbase = real - vnow - 1.0 / 30.0;  // hitch: don't fast-forward
            vnow = real - vbase;
        }
        if (g_preview > 0 && vnow >= g_preview) break;
        scriptedTouches(vnow, evs);
        deliver(evs);
        ios::runTimersUntil(vnow);
        if (!g_fixedDt) {
            double next = ios::nextTimerFireDate();
            double until = std::min(next, vnow + 0.005);
            plat::sleepUntil(t0 + vbase + until);
        }
    }
    // -applicationWillTerminate: -> [glView terminate] -> [app save]
    NSLog("applicationWillTerminate");
    if (g_app && g_preview <= 0) g_app->save();  // a preview never touches the save file
    SoundEngineExt_close();
    plat::shutdown();
    return 0;
}

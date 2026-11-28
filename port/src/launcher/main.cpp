// Newtonica launcher (unofficial PC port) — entry point. LAUNCHER_PLAN.md §7.11.
//   NewtonicaLauncher [--play] [--fullscreen] [--reimport] [--portable] [--gallery] [--fallback]
// Test hooks (env, compiled out with -DNEWTONICA_TEST_HOOKS=OFF; see ui/Input.h for NUI_KEYS / NUI_PAD):
//   NUI_SCREEN=<name>   open a given screen (wizard.welcome, home, display, ..., gallery)
//   NUI_SHOT=<file.png> render (NUI_SHOT_MS, default 1500 ms) into an off-screen window, save, exit
//   NUI_FORCE_FALLBACK=1  procedural theme even when the game files are imported
//   NUI_FOCUS=<id>      focus a widget at start;  NUI_CHICK=1 the mascot flies at once
//   NUI_OVERFLOW_LOG=1  log "NUI-OVERFLOW" for every text wider than its box
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdlib>
#include <string>

#include "core/Log.h"
#include "core/Paths.h"
#include "core/TestHooks.h"
#include "launcher/App.h"

int runGallery(const nl::Options& o);

int main(int argc, char** argv) {
    nl::Options o;
    bool gallery = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--portable") nt::Paths::forcePortable(true);
        else if (a == "--play") o.play = true;
        else if (a == "--fullscreen") o.fullscreen = true;
        else if (a == "--reimport") o.reimport = true;
        else if (a == "--gallery") gallery = true;
        else if (a == "--fallback") o.fallbackTheme = true;
    }
    if (const char* s = nt::testEnv("NUI_SCREEN")) o.screen = s;
    if (const char* s = nt::testEnv("NUI_SHOT")) o.shot = s;
    if (const char* s = nt::testEnv("NUI_SHOT_MS")) o.shotMs = atoi(s);
    if (o.screen == "gallery") gallery = true;
    if (nt::testEnv("NUI_PAD") || !o.shot.empty()) SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    nt::Log::init("launcher");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_EVENTS)) {
        SDL_Log("launcher: SDL_Init: %s", SDL_GetError());
        return 1;
    }
    int rc;
    if (gallery) rc = runGallery(o);
    else {
        nl::App app;
        rc = app.run(o);
    }
    SDL_Quit();
    return rc;
}

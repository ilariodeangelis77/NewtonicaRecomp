// NewtUI widget gallery (LAUNCHER_PLAN.md N3): every widget in one screen, for golden screenshots of
// both themes.   NewtonicaLauncher --gallery [--fallback]
// Keys: T toggles the theme (crossfade), M opens a message box, P cycles the prompt glyphs, F11 fullscreen.
#include <SDL3/SDL.h>

#include <cmath>
#include <string>
#include <vector>

#include "core/Config.h"
#include "core/DumpImport.h"
#include "core/Paths.h"
#include "core/TestHooks.h"
#include "ios/platform_paths.h"
#include "launcher/App.h"
#include "launcher/Layout.h"
#include "launcher/ui/Audio.h"
#include "launcher/ui/Background.h"

using namespace nui;

int runGallery(const nl::Options& o) {
    const bool shotMode = !o.shot.empty();
    nt::Config& cfg = nt::Config::get();
    if (!gfx().init("Newtonica Launcher - widget gallery", kW, kH, o.fullscreen && !shotMode, shotMode)) return 1;
    audio::init(cfg.audio.device);
    std::string fonts;
    for (std::string d : {nt::Paths::exeDir() + "fonts/", nt::Paths::exeDir() + "../res/fonts/"})
        if (nt::fileExists(d + "PoiretOne-Regular.ttf")) { fonts = d; break; }
    std::string assets = nt::assetsComplete(cfg.assetsDir()) ? cfg.assetsDir() : "";
    ios::setAssetsDir(assets);
    theme().load(assets, fonts);
    bool fallback = o.fallbackTheme || nt::testEnv("NUI_FORCE_FALLBACK") || !theme().realAvailable();
    theme().useFallback(fallback);
    background().reset(theme().real());
    if (nt::testEnv("NUI_CHICK")) background().forceChick(0.2);

    int sel = 1, page = 0, li = 2;
    bool tog1 = true, tog2 = false, dis = true, showBox = nt::testEnv("NUI_GALLERY_BOX") != nullptr;
    float vol = 0.7f, sens = 1.25f, low = 0.1f;
    int devCycle = 0;
    Tex fadeFrom;
    double fadeStart = -10;
    std::vector<std::string> items{"Newtonica 1.0.ipa   (downloads)", "newtonica.app   (desktop)", "Payload/",
                                   "old iphone backup/", "D:/Games/iPhone/", "E:/dumps/newtonica-1.0.ipa"};
    double t0 = SDL_GetTicks() / 1000.0, prev = 0;
    bool done = false;
    while (!done) {
        double now = SDL_GetTicks() / 1000.0 - t0, dt = std::min(0.1, now - prev);
        prev = now;
        Input& in = input();
        in.beginFrame();
        SDL_Event e;
        while (SDL_PollEvent(&e)) in.handle(e);
        in.endFrame(now);
        if (in.quit) break;
        if (in.key(SDLK_F11)) gfx().toggleFullscreen();
        if (in.key(SDLK_M)) showBox = true;
        if (in.key(SDLK_P)) {
            devCycle = (devCycle + 1) % 4;
            in.forceDevice((Device)devCycle);
        }
        if (in.key(SDLK_T) && theme().realAvailable()) {
            fadeFrom = gfx().canvasSnapshot();
            fadeStart = now;
            theme().useFallback(theme().real());
            background().reset(theme().real());
        }
        audio::update(now);
        background().update(now, dt, false);
        if (in.pointerPressed) background().click(in.px, in.py);
        gfx().begin();
        UI& u = ui();
        u.beginFrame(now);
        background().draw(now);
        theme().logo(40, 18, 58);
        theme().text(theme().real() ? "widget gallery  ·  game theme" : "widget gallery  ·  fallback theme", 560, 22,
                     Theme::kSmall, pal::textDim, Align::Right, 360, Role::Body);
        u.tabBar("tabs", nl::kTabBar, {"play", "display", "audio", "controls", "game", "shortcuts", "data", "about"}, page);
        theme().panel(nl::kPanel);
        Rect c = nl::kContent;
        int y = c.y, w = 540;
        auto row = [&]() { Rect r{c.x, y, w, kRowH}; y += kRowH + kRowGap; return r; };
        u.section({c.x, y, w, 26}, "rows");
        y += 30;
        u.selector("g.sel", row(), "display mode", {"windowed", "borderless fullscreen", "exclusive fullscreen"}, sel,
                   "A value selector: left / right or click the chevrons.");
        u.toggle("g.t1", row(), "v-sync", tog1, "A toggle: one life-gauge oval.");
        u.toggle("g.t2", row(), "button hit box", tog2, "A toggle with custom words.", "fixed", "original");
        u.slider("g.vol", row(), "music volume", vol, 0, 1, 0.1f, "A life-gauge slider.", nl::pct(vol));
        u.slider("g.low", row(), "effects", low, 0, 1, 0.1f, "Low value.", nl::pct(low));
        u.slider("g.sens", row(), "sensitivity", sens, 0.25f, 3.0f, 0.25f, "Custom value text.", nl::fmtX(sens));
        u.action("g.act", row(), "touch", "a", "An action row (remap).");
        u.setDisabled(true);
        u.toggle("g.dis", row(), "integer scaling", dis, "A disabled row.");
        u.setDisabled(false);
        // right column
        int rx = c.x + w + 24, rw = c.right() - rx;
        u.section({rx, c.y, rw, 26}, "list & text");
        u.list("g.list", {rx, c.y + 30, rw, 130}, items, li, "A scrollable list (wheel, up / down).");
        u.textBlock({rx, c.y + 170, rw, 80},
                    "Body text uses Josefin Sans Light; labels use the game's own font with Poiret One for "
                    "punctuation: volume: 80% · x2 (ok)!", Theme::kSmall + 1, pal::textSoft);
        u.progress({rx, c.y + 244, rw, 14}, (float)std::fmod(now / 6.0, 1.0));
        if (u.button("g.box", {rx, c.y + 266, rw / 2 - 6, 40}, "dialog", "Opens a dialog.")) showBox = true;
        if (u.button("g.err", {rx + rw / 2 + 6, c.y + 266, rw / 2 - 6, 40}, "error", "Error feedback.")) u.error();
        u.bigButton("g.play", {rx, c.y + 312, rw, 68}, "play", "The big play button.");
        if (u.focused().empty()) u.focus("g.sel");
        u.helpLine(nl::kHelp);
        // prompts for every device (two rows) + the current one
        std::vector<Prompt> pr{{Act::Ok, "select"}, {Act::Back, "back"}, {Act::TabPrev, ""}, {Act::TabNext, "tabs"},
                               {Act::Y, "defaults"}, {Act::Start, "play"}};
        Device keep = in.device;
        in.device = Device::Keyboard;
        u.prompts({40, 584, 600, 26}, pr);
        in.device = Device::PlayStation;
        u.prompts({40, 612, 600, 26}, pr);
        in.device = keep;
        theme().text("t theme  m box  p glyphs", 920 - 300, 44, Theme::kSmall, pal::textDim, Align::Right, 300, Role::Body);
        u.drawEffects();
        if (showBox) {
            int r = u.messageBox("box", "keep these settings?",
                                 "The game ran with your new display settings. Keep them? They go back in 12 s.",
                                 {"keep", "revert"});
            if (r >= 0) showBox = false;
        }
        if (fadeFrom && now - fadeStart < 0.6) {
            gfx().draw(fadeFrom, 0, 0, (float)kW, (float)kH, Color(255, 255, 255).fade((float)(1 - (now - fadeStart) / 0.6)));
        } else if (fadeFrom) gfx().destroy(fadeFrom);
        u.endFrame();
        if (shotMode && now * 1000.0 >= o.shotMs) {
            gfx().saveCanvasPNG(o.shot);
            done = true;
        }
        gfx().present();
        if (shotMode) SDL_Delay(5);
    }
    background().shutdown();
    input().shutdown();
    audio::shutdown();
    gfx().shutdown();
    return 0;
}

// PLAY (home), DISPLAY, AUDIO and GAME & ENHANCEMENTS tabs (LAUNCHER_PLAN.md §5, §7.2, §7.3, §7.9).
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <set>

#include "core/Paths.h"
#include "core/Reference.h"
#include "launcher/App.h"
#include "launcher/Layout.h"
#include "launcher/ui/Audio.h"
#include "launcher/ui/Background.h"

using namespace nui;

namespace nl {

// ------------------------------------------------------------------ PLAY
void App::tabHome(Rect c) {
    UI& u = ui();
    bool ok = assetsReady();
    // left: PLAY + status
    Rect pb{c.x + 30, c.y + 70, 380, 120};
    if (game_.running()) {
        theme().textMid(previewRunning_ ? "testing..." : "playing", (float)pb.x, (float)pb.y, (float)pb.h, Theme::kPlay * 0.7f,
                        pal::pink, Align::Center, (float)pb.w);
    } else {
        if (u.focused().empty()) u.focus("home.play");
        if (u.bigButton("home.play", pb, "play", ok ? "Start Newtonica." : "Import your copy of Newtonica first.")) play();
    }
    int y = pb.bottom() + 40;
    std::string files = ok ? "game files ok" + std::string(cfg_.game.dumpVersion.empty() ? "" : "  ·  version " + cfg_.game.dumpVersion) +
                                 (cfg_.game.dumpVerified ? "  ·  verified" : "  ·  unverified version")
                           : "game files missing: import your copy from the data tab";
    theme().text(files, (float)c.x + 30, (float)y, Theme::kBody, ok ? pal::good : pal::warn, Align::Left, 430, Role::Body);
    std::string pad = input().gamepadName();
    theme().text(pad.empty() ? "no controller: mouse, keyboard and touch work too" : "controller: " + pad, (float)c.x + 30,
                 (float)y + 28, Theme::kBody, pal::textSoft, Align::Left, 430, Role::Body);
    if (save_.valid && save_.suspended)
        theme().text("a suspended game can be continued (level " + std::to_string(save_.level) + ")", (float)c.x + 30,
                     (float)y + 56, Theme::kBody, pal::pink, Align::Left, 430, Role::Body);

    // right: high scores, like the game's tally band
    Rect hs{c.x + 470, c.y + 20, c.w - 490, 300};
    theme().band(hs, false, 1.2f);
    theme().text("high scores", (float)hs.x + 24, (float)hs.y + 18, Theme::kLabel, pal::text);
    int ry = hs.y + 62;
    if (!save_.valid) {
        u.textBlock({hs.x + 24, ry, hs.w - 48, 120},
                    ok ? "No high scores yet. Play a game and they show up here." : "Your scores appear here after you play.",
                    Theme::kBody, pal::textDim);
    } else {
        for (int i = 0; i < 5; i++) {
            Rect row{hs.x + 12, ry + i * 38, hs.w - 24, 34};
            if (i == 0 && save_.hiscore[0] > 0) theme().band(row, true, 0.6f);
            theme().textMid(std::to_string(i + 1), (float)row.x + 14, (float)row.y, (float)row.h, Theme::kLabel, pal::textDim);
            theme().textMid(std::to_string(save_.hiscore[i]), (float)row.x, (float)row.y, (float)row.h, Theme::kLabel,
                            i == 0 ? pal::text : pal::textSoft, Align::Right, (float)row.w - 14);
        }
        theme().text("last score  " + std::to_string(save_.score), (float)hs.x + 24, (float)hs.bottom() - 40, Theme::kBody,
                     pal::textDim, Align::Left, (float)hs.w - 48, Role::Body);
    }
}

// ------------------------------------------------------------------ DISPLAY
void App::refreshDisplayLists() {
    monitors_.clear();
    scales_.clear();
    fsModes_.clear();
    int n = 0;
    SDL_DisplayID* ids = SDL_GetDisplays(&n);
    SDL_DisplayID target = 0;
    for (int i = 0; i < n; i++) {
        const char* nm = SDL_GetDisplayName(ids[i]);
        monitors_.push_back(nm ? nm : ("display " + std::to_string(i + 1)));
        if (cfg_.display.monitor == monitors_.back()) target = ids[i];
    }
    if (!target && n > 0) target = ids[0];
    SDL_Rect b{0, 0, 1920, 1080};
    if (target) SDL_GetDisplayUsableBounds(target, &b);
    bool portrait = cfg_.game.orientation == "portrait";
    int bw = portrait ? 320 : 480, bh = portrait ? 480 : 320;
    for (int k = 1; bw * k <= b.w && bh * k <= b.h; k++) scales_.push_back(k);
    if (scales_.empty()) scales_.push_back(1);
    fsModes_.push_back("desktop");
    if (target) {
        int m = 0;
        SDL_DisplayMode** modes = SDL_GetFullscreenDisplayModes(target, &m);
        std::set<std::string> seen;
        for (int i = 0; i < m; i++) {
            char s[48];
            snprintf(s, sizeof s, "%dx%d@%d", modes[i]->w, modes[i]->h, (int)std::lround(modes[i]->refresh_rate));
            if (seen.insert(s).second) fsModes_.push_back(s);
        }
        SDL_free(modes);
    }
    SDL_free(ids);
}

void App::tabDisplay(Rect c) {
    UI& u = ui();
    if (monitors_.empty()) refreshDisplayLists();
    auto& d = cfg_.display;
    bool ch = false;
    int barY;
    Rect view = bottomBar(c, barY);
    int off = u.beginScroll("display", view);
    int y = view.y;
    auto row = [&]() { Rect r{view.x, y - off, view.w, kRowH}; y += kRowH + kRowGap; return r; };

    static const std::vector<std::string> modeKeys{"windowed", "borderless", "exclusive"};
    int mi = indexOf(modeKeys, d.mode);
    if (u.selector("d.mode", row(), "display mode", {"windowed", "borderless fullscreen", "exclusive fullscreen"}, mi,
                   "Borderless is the smoothest fullscreen. Exclusive fullscreen switches the monitor to the resolution below.")) {
        d.mode = modeKeys[mi];
        ch = true;
    }
    std::vector<std::string> mons{"primary"};
    for (auto& m : monitors_) mons.push_back(lowerAscii(m));
    int moni = d.monitor.empty() ? 0 : indexOf(monitors_, d.monitor, -1) + 1;
    u.dynamicValues(true);
    if (u.selector("d.monitor", row(), "monitor", mons, moni, "The monitor the game opens on (remembered by name).")) {
        d.monitor = moni == 0 ? "" : monitors_[moni - 1];
        refreshDisplayLists();
        ch = true;
    }
    bool portrait = cfg_.game.orientation == "portrait";
    std::vector<std::string> sizes;
    int si = 0;
    for (size_t i = 0; i < scales_.size(); i++) {
        int w = (portrait ? 320 : 480) * scales_[i], h = (portrait ? 480 : 320) * scales_[i];
        sizes.push_back(std::to_string(w) + " x " + std::to_string(h) + "  (x" + std::to_string(scales_[i]) + ")");
        if (scales_[i] == d.windowScale) si = (int)i;
    }
    bool custom = d.customWidth > 0 && d.customHeight > 0;
    if (custom) {
        sizes.push_back("custom " + std::to_string(d.customWidth) + " x " + std::to_string(d.customHeight));
        si = (int)sizes.size() - 1;
    }
    u.setDisabled(d.mode != "windowed");
    if (u.selector("d.size", row(), "window size", sizes, si,
                   "Window size in multiples of the iPhone's 480 x 320 screen (windowed mode).")) {
        if (si < (int)scales_.size()) {
            d.windowScale = scales_[si];
            d.customWidth = d.customHeight = 0;
        }
        ch = true;
    }
    std::vector<std::string> fsl;
    for (auto& m : fsModes_) fsl.push_back(m == "desktop" ? "same as the desktop" : m + " hz");
    int fi = indexOf(fsModes_, d.fullscreenResolution);
    u.setDisabled(d.mode != "exclusive");
    if (u.selector("d.fsres", row(), "fullscreen resolution", fsl, fi,
                   "Resolution and refresh rate of exclusive fullscreen.")) {
        d.fullscreenResolution = fsModes_[fi];
        ch = true;
    }
    u.setDisabled(false);
    u.dynamicValues(false);
    int ri = d.render == "original" ? 1 : 0;
    if (u.selector("d.render", row(), "render", {"hd", "original 320 x 480"}, ri,
                   "HD draws at the window's resolution. Original renders the iPhone's 320 x 480 and scales it up.")) {
        d.render = ri ? "original" : "hd";
        ch = true;
    }
    static const std::vector<int> msaaVals{0, 2, 4, 8};
    int ai = 0;
    for (size_t i = 0; i < msaaVals.size(); i++)
        if (msaaVals[i] == d.msaa) ai = (int)i;
    u.setDisabled(d.render != "hd");
    if (u.selector("d.msaa", row(), "anti-aliasing", {"off", "2x msaa", "4x msaa", "8x msaa"}, ai,
                   "Smooths the edges of the core and the meteors (hd render only).")) {
        d.msaa = msaaVals[ai];
        ch = true;
    }
    u.setDisabled(false);
    int fli = d.filter == "nearest" ? 1 : 0;
    if (u.selector("d.filter", row(), "filter", {"smooth", "sharp"}, fli,
                   "How the picture is scaled to the window: smooth (linear) or sharp (nearest).")) {
        d.filter = fli ? "nearest" : "linear";
        ch = true;
    }
    u.setDisabled(d.render != "original");
    if (u.toggle("d.int", row(), "integer scaling", d.integerScaling,
                 "Scales the original 320 x 480 picture by whole numbers only (original render).")) ch = true;
    u.setDisabled(false);
    static const std::vector<std::string> borderKeys{"black", "stars", "blur"};
    int bi = indexOf(borderKeys, d.borders);
    if (u.selector("d.borders", row(), "borders", {"black", "starfield", "blurred edge"}, bi,
                   "What fills the space around the game's 3:2 picture.")) {
        d.borders = borderKeys[bi];
        ch = true;
    }
    if (u.toggle("d.vsync", row(), "v-sync", d.vsync, "Synchronises with the display refresh: no tearing.")) ch = true;
    if (u.toggle("d.fps", row(), "show fps", d.showFps, "A small frame-rate counter in a corner of the game.")) ch = true;
    static const std::vector<std::string> orKeys{"landscape", "portrait", "landscape_flipped"};
    int oi = indexOf(orKeys, cfg_.game.orientation);
    if (u.selector("d.orient", row(), "orientation", {"landscape", "portrait", "landscape flipped"}, oi,
                   "How you hold the virtual iPhone. The title screen is always landscape, as on the iPhone.")) {
        cfg_.game.orientation = orKeys[oi];
        refreshDisplayLists();
        ch = true;
    }
    u.endScroll(y - view.y);
    if (ch) saveConfig();
    if (u.focused().empty()) u.focus("d.mode");
    // bottom bar
    u.setDisabled(game_.running() || !assetsReady());
    if (u.button("d.test", {c.x, barY, 260, 40}, "apply & test",
                 "Starts the game for 6 seconds with these settings, then asks whether to keep them."))
        startPreview();
    u.setDisabled(false);
    defaultsButton("d.defaults", {c.right() - 200, barY, 200, 40}, "display");
}

// ------------------------------------------------------------------ AUDIO
void App::refreshAudioDevices() {
    audioDevices_.clear();
    int n = 0;
    if (SDL_AudioDeviceID* ids = SDL_GetAudioPlaybackDevices(&n)) {
        for (int i = 0; i < n; i++)
            if (const char* nm = SDL_GetAudioDeviceName(ids[i])) audioDevices_.push_back(nm);
        SDL_free(ids);
    }
}

void App::tabAudio(Rect c) {
    UI& u = ui();
    auto& a = cfg_.audio;
    bool ch = false;
    int barY;
    Rect view = bottomBar(c, barY);
    int off = u.beginScroll("audio", view);
    int y = view.y;
    auto row = [&]() { Rect r{view.x, y - off, view.w, kRowH}; y += kRowH + kRowGap; return r; };
    if (u.slider("a.master", row(), "master volume", a.master, 0, 1, 0.1f, "Volume of everything.", pct(a.master))) ch = true;
    if (u.slider("a.music", row(), "music", a.music, 0, 1, 0.1f, "The game's music, on top of its own volume.", pct(a.music)))
        ch = true;
    if (u.slider("a.sfx", row(), "effects", a.sfx, 0, 1, 0.1f, "Hits, spins and menu sounds.", pct(a.sfx))) ch = true;
    std::vector<std::string> devs{"default device"};
    for (auto& d : audioDevices_) devs.push_back(lowerAscii(d));
    int di = 0;
    for (size_t i = 0; i < audioDevices_.size(); i++)
        if (audioDevices_[i] == a.device) di = (int)i + 1;
    u.dynamicValues(true);
    if (u.selector("a.device", row(), "output device", devs, di, "Where the sound plays.")) {
        a.device = di == 0 ? "default" : audioDevices_[di - 1];
        ch = true;
    }
    u.dynamicValues(false);
    if (u.toggle("a.mute", row(), "mute in background", a.muteInBackground,
                 "Silences the game while its window is not active.")) ch = true;
    if (u.toggle("a.lmusic", row(), "launcher music", cfg_.launcher.music,
                 "Plays the title music quietly in this launcher.")) {
        audio::music(cfg_.launcher.music ? theme().musicPath() : "");
        ch = true;
    }
    u.endScroll(y - view.y);
    if (ch) {
        applyAudio();
        saveConfig();
    }
    if (u.focused().empty()) u.focus("a.master");
    u.setDisabled(!assetsReady());
    if (u.button("a.tsound", {c.x, barY, 200, 40}, "test sound", "Plays a hit sound at the chosen volume.") ||
        (input().hit(Act::X) && dlg_ == Dlg::None))
        audio::play(cfg_.assetsDir() + "/nc_SE_OKhit.caf", 1.0f);
    if (u.button("a.tmusic", {c.x + 216, barY, 200, 40}, "test music", "Plays the game's music for 5 seconds."))
        audio::testMusic(cfg_.assetsDir() + "/nc_BGM_Track1_n.caf", now_, 5);
    u.setDisabled(false);
    defaultsButton("a.defaults", {c.right() - 200, barY, 200, 40}, "audio");
}

// ------------------------------------------------------------------ GAME & ENHANCEMENTS
void App::tabGame(Rect c) {
    UI& u = ui();
    auto& e = cfg_.enhancements;
    auto& l = cfg_.launcher;
    bool ch = false;
    int barY;
    Rect view = bottomBar(c, barY);
    int off = u.beginScroll("game", view);
    int y = view.y;
    auto row = [&]() { Rect r{view.x, y - off, view.w, kRowH}; y += kRowH + kRowGap; return r; };
    auto sec = [&](const char* t) { y += 6; u.section({view.x, y - off, view.w, 26}, t); y += 30; };
    auto note = [&](const std::string& t, Color col) {
        y += u.textBlock({view.x + 16, y - off, view.w - 32, 200}, t, Theme::kSmall + 1, col) + 6;
    };
    auto custom = [&] { e.preset = "custom"; };
    static const std::vector<std::string> presetKeys{"original", "recommended", "custom"};
    int pi = indexOf(presetKeys, e.preset);
    if (u.selector("g.preset", row(), "preset", {"original", "recommended", "custom"}, pi,
                   "Original = exactly the iPhone game. Recommended turns on the accessibility options only.")) {
        if (pi < 2) e.applyPreset(presetKeys[pi]);
        else e.preset = "custom";
        ch = true;
    }
    sec("game options");
    if (u.toggle("g.pause", row(), "pause when unfocused", cfg_.game.pauseInBackground,
                 "Pauses the game when its window loses focus, like a phone call on the iPhone.")) ch = true;
    static const std::vector<std::string> webKeys{"archive", "original", "off"};
    int wi = indexOf(webKeys, cfg_.game.webButton);
    if (u.selector("g.web", row(), "web button", {"archived site", "original url", "off"}, wi,
                   "The title screen's web button. The site is gone: the archived copy works. The game still quits, as on the iPhone.")) {
        cfg_.game.webButton = webKeys[wi];
        ch = true;
    }
    sec("accessibility");
    if (u.toggle("g.flash", row(), "reduce flashing", e.reduceFlashing,
                 "Dims the white flash on a miss and at the end of a game to 30 %.")) { custom(); ch = true; }
    if (u.toggle("g.hcm", row(), "high-contrast meteors", e.highContrastMeteors,
                 "A thicker outline on the red and blue meteors (a visible change, for colour-blind players).")) { custom(); ch = true; }
    bool big = l.textScale >= 2;
    if (u.toggle("g.text", row(), "larger launcher text", big, "Bigger text in this launcher, for TVs and handhelds.")) {
        l.textScale = big ? 2 : 1;
        theme().setTextScale(l.textScale);
        ch = true;
    }
    sec("practice");
    note("Practice options are cheats: high scores are not saved while any of them is on.",
         e.practiceActive() ? pal::pink : pal::textDim);
    if (u.toggle("g.life", row(), "infinite life", e.infiniteLife, "The life gauge never runs out.")) ch = true;
    std::vector<std::string> levels;
    for (int i = 1; i <= 20; i++) levels.push_back(i == 1 ? "1 (original)" : std::to_string(i));
    int li = std::clamp(e.startLevel, 1, 20) - 1;
    if (u.selector("g.level", row(), "start at level", levels, li, "Starts a new game at a later level.")) {
        e.startLevel = li + 1;
        ch = true;
    }
    if (u.toggle("g.slow", row(), "slow motion", e.slowMotion, "The game runs at 20 ticks a second instead of 30.")) ch = true;
    sec("original bugs");
    if (u.toggle("g.hitbox", row(), "button hit box", e.fixButtonHitbox,
                 "The original's buttons react to touches twice as wide as their text. Fixed = only on the text.", "fixed",
                 "original")) { custom(); ch = true; }
    if (u.toggle("g.twinkle", row(), "star twinkle", e.fixStarTwinkle,
                 "The background stars use random() & 10 instead of % 10. Fixed = the twinkle as intended.", "fixed",
                 "original")) { custom(); ch = true; }
    sec("launcher");
    static const std::vector<std::string> onPlayKeys{"minimize", "close", "stay"};
    int oi = indexOf(onPlayKeys, l.onPlay);
    if (u.selector("g.onplay", row(), "after pressing play", {"minimise", "close", "stay open"}, oi,
                   "What the launcher does while the game runs.")) {
        l.onPlay = onPlayKeys[oi];
        ch = true;
    }
    if (u.toggle("g.static", row(), "still background", l.staticBackground,
                 "Stops the turning core and the stars in this launcher (saves power on weak computers).")) ch = true;
    y += 6;
    if (u.toggle("g.dev", row(), "show developer options", e.devOptions, "Debug overlays, a fixed seed and reference mode.")) ch = true;
    if (e.devOptions) {
        sec("developer");
        if (u.toggle("g.touches", row(), "show touches", e.showTouches, "Draws the virtual finger positions.")) ch = true;
        static const std::vector<int> seeds{0, 1, 42, 1234, 2008};
        std::vector<std::string> so;
        int sel = 0;
        for (size_t i = 0; i < seeds.size(); i++) {
            so.push_back(seeds[i] == 0 ? "random" : std::to_string(seeds[i]));
            if (seeds[i] == e.fixedSeed) sel = (int)i;
        }
        if (e.fixedSeed != 0 && seeds[sel] != e.fixedSeed) {
            so.push_back(std::to_string(e.fixedSeed));
            sel = (int)so.size() - 1;
        }
        if (u.selector("g.seed", row(), "fixed seed", so, sel, "Same meteors every game (for comparisons and tests).")) {
            if (sel < (int)seeds.size()) e.fixedSeed = seeds[sel];
            ch = true;
        }
        Rect r = row();
        if (u.action("g.ref", r, "reference mode", "start the original",
                     "Runs the original game in a local touchHLE build, side by side (developers).")) {
            std::string exe = nt::Reference::findTouchHLE(cfg_.extras.touchhlePath), err;
            if (exe.empty()) toast("touchHLE was not found (set extras.touchhle_path in config.json)", 6, true);
            else {
                std::string app = nt::Reference::appFolder(cfg_.game.dumpSource, err);
                if (app.empty() || !nt::Reference::launch(exe, app, err)) toast("reference mode: " + err, 6, true);
                else toast("touchHLE started");
            }
        }
    }
    u.endScroll(y - view.y);
    if (ch) saveConfig();
    if (u.focused().empty()) u.focus("g.preset");
    defaultsButton("g.defaults", {c.right() - 200, barY, 200, 40}, "game");
}

}  // namespace nl

// SHORTCUTS and ABOUT tabs, support info, test screens (LAUNCHER_PLAN.md §7.7, §7.10, §7.11).
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <filesystem>

#include "core/Log.h"
#include "core/Paths.h"
#include "core/Shortcuts.h"
#include "core/TestHooks.h"
#include "core/Version.h"
#include "launcher/App.h"
#include "launcher/Layout.h"

namespace fs = std::filesystem;
using namespace nui;

namespace nl {

// ------------------------------------------------------------------ SHORTCUTS
void App::refreshShortcuts() {
    deskLink_ = nt::Shortcuts::exists(nt::ShortcutPlace::Desktop);
    startLink_ = nt::Shortcuts::exists(nt::ShortcutPlace::StartMenu);
}

void App::tabShortcuts(Rect c) {
    UI& u = ui();
    int y = c.y;
    int ti = cfg_.launcher.shortcutTarget == "game" ? 1 : 0;
    if (u.selector("sc.target", {c.x, y, c.w, kRowH}, "shortcuts start", {"the launcher", "the game"}, ti,
                   "The launcher (settings first) or the game directly.")) {
        cfg_.launcher.shortcutTarget = ti ? "game" : "launcher";
        saveConfig();
    }
    y += kRowH + 22;
    bool toGame = ti == 1;
    std::string target = toGame ? GameProcess::gameExe() : GameProcess::launcherExe();
    std::string dir = nt::Paths::exeDir();
    while (!dir.empty() && (dir.back() == '/' || dir.back() == '\\')) dir.pop_back();
    // forced portable (command line) without portable.txt: the shortcut must pass it on
    std::string args = nt::Paths::portable() && !nt::fileExists(nt::Paths::exeDir() + "portable.txt") ? "--portable" : "";
    struct Place { nt::ShortcutPlace p; const char* name; const char* id; bool present; };
    for (Place pl : {Place{nt::ShortcutPlace::Desktop, "desktop", "desk", deskLink_},
                     Place{nt::ShortcutPlace::StartMenu, "start menu", "menu", startLink_}}) {
        Rect band{c.x, y, c.w, 96};
        theme().band(band, false, 0.9f);
        theme().text(pl.name, (float)c.x + 20, (float)y + 14, Theme::kLabel, pal::text);
        theme().text(pl.present ? "shortcut present" : "no shortcut", (float)c.x + 260, (float)y + 16, Theme::kBody,
                     pl.present ? pal::good : pal::textDim, Align::Left, 300, Role::Body);
        std::string where = nt::Shortcuts::dirFor(pl.p);
        theme().text(where.empty() ? "location unknown on this system"
                                   : theme().ellipsize(anonymizePath(where), Theme::kSmall, (float)c.w - 420, Role::Body, true),
                     (float)c.x + 20, (float)y + 58, Theme::kSmall, pal::textDim, Align::Left, (float)c.w - 420, Role::Body);
        if (u.button(std::string("sc.add.") + pl.id, {c.right() - 380, y + 46, 180, 40}, pl.present ? "update" : "add",
                     std::string("Creates a ") + pl.name + " shortcut to " + (toGame ? "the game." : "the launcher."))) {
            std::string err;
            if (nt::Shortcuts::create(pl.p, target, args, dir, target, &err)) toast(std::string(pl.name) + " shortcut created");
            else toast("could not create the shortcut: " + err, 6, true);
            refreshShortcuts();
        }
        u.setDisabled(!pl.present);
        if (u.button(std::string("sc.del.") + pl.id, {c.right() - 190, y + 46, 180, 40}, "remove",
                     std::string("Removes the ") + pl.name + " shortcut.")) {
            if (nt::Shortcuts::remove(pl.p)) toast(std::string(pl.name) + " shortcut removed");
            else toast("could not remove the shortcut", 5, true);
            refreshShortcuts();
        }
        u.setDisabled(false);
        y += 96 + 14;
    }
    u.textBlock({c.x + 16, y + 4, c.w - 32, c.bottom() - y - 4},
                "Shortcuts are only created or removed when you press these buttons. If you move the port's folder, "
                "press update.",
                Theme::kSmall + 1, pal::textDim);
    if (u.focused().empty()) u.focus("sc.target");
}

// ------------------------------------------------------------------ ABOUT
void App::tabAbout(Rect c) {
    UI& u = ui();
    int off = u.beginScroll("about", c);
    int y = c.y;
    auto head = [&](const char* t) { u.section({c.x, y - off, c.w, 26}, t); y += 30; };
    auto para = [&](const std::string& t, Color col = pal::textSoft) {
        y += u.textBlock({c.x + 16, y - off, c.w - 40, 400}, t, Theme::kBody, col) + 10;
    };
    head("newtonica");
    para("Newtonica (2008, iPhone) was made by Field System Inc. (newtonica.net). All rights to the game, its "
         "pictures, sounds and name belong to their owners.");
    head("this port");
    para(std::string("Newtonica PC port and launcher, version ") + nt::kVersion +
         ". An unofficial fan project that rebuilds the game for Windows from your own copy. It is not affiliated with "
         "or endorsed by Field System, and it includes no files of the game: they are read from your copy at runtime.");
    head("licences");
    para("SDL3: zlib licence.  stb_image, stb_image_write, stb_truetype: MIT or public domain.  nlohmann/json: MIT.  "
         "Poiret One (Denis Masharov) and Josefin Sans (Santiago Orozco): SIL Open Font License 1.1, see the fonts folder.");
    head("disclaimer");
    para("The reconstructed game code is for personal use with a copy you own. Do not distribute it without "
         "Field System's permission. This software comes without any warranty.", pal::textDim);
    u.area("about.text", {c.x, c.y, c.w, std::min(c.h, y - c.y)}, "The wheel scrolls; right / left scroll too.", false);
    if (u.isFocused("about.text")) {   // up/down keep moving the focus (tab bar); right/left scroll the text
        if (input().hit(Act::Right)) u.scrollBy("about", 120);
        if (input().hit(Act::Left)) u.scrollBy("about", -120);
    }
    u.endScroll(y - c.y);
    if (u.focused().empty()) u.focus("about.text");
}

// ------------------------------------------------------------------ support info
std::string App::supportInfo() const {
    std::string s;
    s += "Newtonica launcher (unofficial PC port) - support info\n";
    s += std::string("Version: ") + nt::kVersion + "\n";
    s += std::string("Platform: ") + SDL_GetPlatform() + "\n";
    int sv = SDL_GetVersion();
    s += "SDL: " + std::to_string(SDL_VERSIONNUM_MAJOR(sv)) + "." + std::to_string(SDL_VERSIONNUM_MINOR(sv)) + "." +
         std::to_string(SDL_VERSIONNUM_MICRO(sv)) + "\n";
    s += "GL: " + const_cast<Gfx&>(gfx()).glRenderer() + "\n";
    int n = 0;
    if (SDL_DisplayID* ids = SDL_GetDisplays(&n)) {
        for (int i = 0; i < n; i++) {
            const SDL_DisplayMode* m = SDL_GetDesktopDisplayMode(ids[i]);
            const char* nm = SDL_GetDisplayName(ids[i]);
            s += "Display " + std::to_string(i + 1) + ": " + (nm ? nm : "?") +
                 (m ? " " + std::to_string(m->w) + "x" + std::to_string(m->h) + "@" + std::to_string((int)std::lround(m->refresh_rate)) : "") +
                 "\n";
        }
        SDL_free(ids);
    }
    s += "Controllers:";
    if (input().pads().empty()) s += " none";
    for (SDL_Gamepad* p : input().pads()) s += std::string(" [") + (SDL_GetGamepadName(p) ? SDL_GetGamepadName(p) : "?") + "]";
    s += "\n";
    s += "Game files: " + std::string(assetsReady() ? "ok" : "missing") + ", version " +
         (cfg_.game.dumpVersion.empty() ? "-" : cfg_.game.dumpVersion) + (cfg_.game.dumpVerified ? " (verified)" : " (unverified)") + "\n";
    s += "Data folder: " + nt::Paths::dataDir() + (nt::Paths::portable() ? " (portable)" : "") + "\n";
    // non-default settings
    nt::Config d;
    std::string nd;
    auto cmp = [&](const char* k, const std::string& a, const std::string& b) {
        if (a != b) nd += std::string("  ") + k + " = " + a + "\n";
    };
    auto B = [](bool v) { return std::string(v ? "true" : "false"); };
    auto F = [](float v) { char b[24]; snprintf(b, sizeof b, "%.2f", v); return std::string(b); };
    const auto &c = cfg_;
    cmp("display.mode", c.display.mode, d.display.mode);
    cmp("display.monitor", c.display.monitor, d.display.monitor);
    cmp("display.window_scale", std::to_string(c.display.windowScale), std::to_string(d.display.windowScale));
    cmp("display.fullscreen_resolution", c.display.fullscreenResolution, d.display.fullscreenResolution);
    cmp("display.render", c.display.render, d.display.render);
    cmp("display.msaa", std::to_string(c.display.msaa), std::to_string(d.display.msaa));
    cmp("display.filter", c.display.filter, d.display.filter);
    cmp("display.integer_scaling", B(c.display.integerScaling), B(d.display.integerScaling));
    cmp("display.borders", c.display.borders, d.display.borders);
    cmp("display.vsync", B(c.display.vsync), B(d.display.vsync));
    cmp("display.show_fps", B(c.display.showFps), B(d.display.showFps));
    cmp("game.orientation", c.game.orientation, d.game.orientation);
    cmp("game.pause_in_background", B(c.game.pauseInBackground), B(d.game.pauseInBackground));
    cmp("game.web_button", c.game.webButton, d.game.webButton);
    cmp("audio.master", F(c.audio.master), F(d.audio.master));
    cmp("audio.music", F(c.audio.music), F(d.audio.music));
    cmp("audio.sfx", F(c.audio.sfx), F(d.audio.sfx));
    cmp("audio.device", c.audio.device == "default" ? "default" : "(custom)", "default");
    cmp("audio.mute_in_background", B(c.audio.muteInBackground), B(d.audio.muteInBackground));
    const auto &g = c.input.gamepad, &dg = d.input.gamepad;
    cmp("input.gamepad.spin", g.spin, dg.spin);
    cmp("input.gamepad.spin_sensitivity", F(g.spinSensitivity), F(dg.spinSensitivity));
    cmp("input.gamepad.pointer_speed", F(g.pointerSpeed), F(dg.pointerSpeed));
    cmp("input.gamepad.deadzone_inner", F(g.deadzoneInner), F(dg.deadzoneInner));
    cmp("input.gamepad.deadzone_outer", F(g.deadzoneOuter), F(dg.deadzoneOuter));
    cmp("input.gamepad.motion_tilt", B(g.motionTilt), B(dg.motionTilt));
    cmp("input.gamepad.rumble", F(g.rumble), F(dg.rumble));
    for (auto& [k, v] : g.bindings) {
        auto it = dg.bindings.find(k);
        cmp(("input.gamepad.bindings." + k).c_str(), v, it == dg.bindings.end() ? "" : it->second);
    }
    for (auto& [k, v] : c.input.keyboard.keys) {
        auto it = d.input.keyboard.keys.find(k);
        cmp(("input.keyboard." + k).c_str(), v, it == d.input.keyboard.keys.end() ? "" : it->second);
    }
    const auto &e = c.enhancements, &de = d.enhancements;
    cmp("enhancements.preset", e.preset, de.preset);
    cmp("enhancements.reduce_flashing", B(e.reduceFlashing), B(de.reduceFlashing));
    cmp("enhancements.high_contrast_meteors", B(e.highContrastMeteors), B(de.highContrastMeteors));
    cmp("enhancements.infinite_life", B(e.infiniteLife), B(de.infiniteLife));
    cmp("enhancements.start_level", std::to_string(e.startLevel), std::to_string(de.startLevel));
    cmp("enhancements.slow_motion", B(e.slowMotion), B(de.slowMotion));
    cmp("enhancements.fix_button_hitbox", B(e.fixButtonHitbox), B(de.fixButtonHitbox));
    cmp("enhancements.fix_star_twinkle", B(e.fixStarTwinkle), B(de.fixStarTwinkle));
    cmp("enhancements.fixed_seed", std::to_string(e.fixedSeed), std::to_string(de.fixedSeed));
    s += "Non-default settings:\n" + (nd.empty() ? std::string("  (none)\n") : nd);
    s += "Save: " + std::string(save_.valid ? "ok" : "none") + ", backups " + std::to_string(backups_.size()) + "\n";
    std::string log = newestGameLog();
    if (!log.empty()) {
        s += "Last game log (tail):\n";
        for (auto& l : nt::Log::tail(log, 15)) s += "  " + l + "\n";
    }
    return anonymizePath(s);
}

// ------------------------------------------------------------------ test screens (NUI_SCREEN)
void App::setupTestScreen(const std::string& name) {
    auto mainTab = [&](int t) {
        screen_ = Screen::Main;
        tab_ = t;
        if (t == Display) refreshDisplayLists();
        if (t == Audio) refreshAudioDevices();
    };
    auto wiz = [&](Wiz w) {
        screen_ = Screen::Wizard;
        wiz_ = w;
    };
    dumpPath_ = "C:/Games/iPhone/Newtonica 1.0.ipa";
    if (name == "wizard.welcome") wiz(Wiz::Welcome);
    else if (name == "wizard.locate") {
        wiz(Wiz::Locate);
        detected_ = {"C:/Games/iPhone/Newtonica 1.0.ipa", "E:/backup/old phone/Payload/newtonica.app"};
    } else if (name == "wizard.locate.empty") {
        wiz(Wiz::Locate);
        detected_.clear();
    } else if (name == "wizard.checking") {
        wiz(Wiz::Checking);
        fakeJob_ = true;
    } else if (name == "wizard.result") {
        wiz(Wiz::Result);
        check_ = {};
        check_.status = nt::DumpStatus::NotNewtonica;
        check_.bundleId = "com.example.othergame";
        check_.message = "This is an iPhone app, but not Newtonica (its bundle id is com.example.othergame). "
                         "Choose the Newtonica .ipa or its newtonica.app folder.";
    } else if (name == "wizard.unknown") {
        wiz(Wiz::Result);
        check_ = {};
        check_.status = nt::DumpStatus::UnknownVersion;
        check_.version = "1.1";
        check_.encryptedExecutable = true;
        check_.message = "This is Newtonica, but 3 of its 46 files differ from the known version 1.0. It will probably "
                         "work: import it anyway, or choose another copy.";
    } else if (name == "wizard.importing") {
        wiz(Wiz::Importing);
        fakeJob_ = true;
        check_ = {};
        check_.version = "1.0";
        check_.total = check_.ok = 46;
        job_.total = 46;
        job_.cur = 17;
        job_.item = "meteo_red.png";
    } else if (name == "wizard.setup") {
        wiz(Wiz::Setup);
        import_.copied = 46;
        cfg_.game.dumpVerified = true;
    } else if (name == "wizard.done") wiz(Wiz::Done);
    else if (name == "wizard.browser") {
        wiz(Wiz::Locate);
        browserKind_ = Pick::Dump;
        browser_.open(nt::Paths::exeDir());
    } else if (name == "home") mainTab(Home);
    else if (name == "display") mainTab(Display);
    else if (name == "audio") mainTab(Audio);
    else if (name == "controls") mainTab(Controls);
    else if (name == "controls.buttons") { mainTab(Controls); ctlPage_ = 1; }
    else if (name == "controls.keyboard") { mainTab(Controls); ctlPage_ = 2; }
    else if (name == "controls.test") { mainTab(Controls); ctlPage_ = 3; setFocus("c.testarea"); }
    else if (name == "controls.capture") {
        mainTab(Controls);
        ctlPage_ = 1;
        captureAction_ = "pad:touch";
        captureUntil_ = 1e9;
    } else if (name == "game") mainTab(Game);
    else if (name == "game.dev") { mainTab(Game); cfg_.enhancements.devOptions = true; setFocus("g.ref"); }
    else if (name == "shortcuts") mainTab(Shortcuts);
    else if (name == "data") mainTab(Data);
    else if (name == "data.saves") { mainTab(Data); dataPage_ = 1; }
    else if (name == "data.restore") {
        mainTab(Data);
        dataPage_ = 1;
        restoreOpen_ = true;
        if (backups_.empty()) backups_ = {"newtonica102-20261120-101500.dat", "newtonica102-20261119-221042.dat"};
    } else if (name == "about") mainTab(About);
    else if (name == "crash") {
        mainTab(Home);
        dlg_ = Dlg::Crash;
        crashCode_ = -1073741819;
        crashLines_ = {"game: newtonica 0.1.0 starting", "platform: OpenGL 2.1 context, 960x640", "audio: device opened",
                       "game: title screen", "game: level 3 started", "fatal: access violation in CCore::calc"};
    } else if (name == "keep") {
        mainTab(Display);
        dlg_ = Dlg::Keep;
        keepUntil_ = 13.4;
    } else if (name == "cfgerror") { mainTab(Display); dlg_ = Dlg::ConfigError; }
    else if (name == "remove") { mainTab(Data); dlg_ = Dlg::RemoveFiles; }
    else if (name == "clear") { mainTab(Data); dataPage_ = 1; dlg_ = Dlg::ClearScores2; }
    else if (name == "notice") { mainTab(Home); dlg_ = Dlg::Notice; }
    else if (name == "import.save") {
        mainTab(Data);
        dataPage_ = 1;
        dlg_ = Dlg::ImportSave;
        pendingSave_ = {};
        pendingSave_.valid = true;
        int hs[5] = {48210, 30500, 22140, 9870, 4410};
        for (int i = 0; i < 5; i++) pendingSave_.hiscore[i] = hs[i];
        pendingSave_.suspended = true;
        pendingSave_.level = 4;
    } else SDL_Log("launcher: unknown NUI_SCREEN '%s'", name.c_str());
    if (const char* f = nt::testEnv("NUI_FOCUS")) setFocus(f);
}

}  // namespace nl

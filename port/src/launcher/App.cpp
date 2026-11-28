#include "launcher/App.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>

#include "core/Log.h"
#include "core/Paths.h"
#include "core/TestHooks.h"
#include "core/Version.h"
#include "ios/platform_paths.h"
#include "launcher/Layout.h"
#include "launcher/ui/Audio.h"
#include "launcher/ui/Background.h"

namespace fs = std::filesystem;
using namespace nui;

namespace nl {

std::string anonymizePath(const std::string& in) {
    std::string s = in;
    if (const char* h = SDL_GetUserFolder(SDL_FOLDER_HOME)) {
        std::string home = h;
        while (!home.empty() && (home.back() == '/' || home.back() == '\\')) home.pop_back();
        if (home.size() < 3) return s;
        std::string alt = home;
        for (auto& ch : alt) ch = ch == '\\' ? '/' : (ch == '/' ? '\\' : ch);
        for (const std::string& f : {home, alt})
            for (size_t p; (p = s.find(f)) != std::string::npos;) s.replace(p, f.size(), "~");
        std::string user = fs::u8path(home).filename().u8string();
        if (user.size() > 2)
            for (size_t p; (p = s.find(user)) != std::string::npos;) s.replace(p, user.size(), "<user>");
    }
    return s;
}

// ------------------------------------------------------------------ setup / loop
int App::run(const Options& o) {
    opt_ = o;
    const bool shotMode = !o.shot.empty();
    int ww = std::clamp(cfg_.launcher.windowW, kW / 2, 7680), wh = std::clamp(cfg_.launcher.windowH, kH / 2, 4320);
    if (shotMode) { ww = kW; wh = kH; }
    if (!gfx().init("Newtonica Launcher (unofficial)", ww, wh, o.fullscreen && !shotMode, shotMode)) return 1;
    if (!shotMode && !o.fullscreen && cfg_.launcher.windowX >= 0 && cfg_.launcher.windowY >= 0)
        SDL_SetWindowPosition(gfx().window(), cfg_.launcher.windowX, cfg_.launcher.windowY);
    audio::init(cfg_.audio.device);
    audioDeviceOpen_ = cfg_.audio.device;
    applyAudio();
    for (std::string d : {nt::Paths::exeDir() + "fonts/", nt::Paths::exeDir() + "../res/fonts/", std::string("res/fonts/")})
        if (nt::fileExists(d + "PoiretOne-Regular.ttf")) { fontsDir_ = d; break; }
    if (const char* t = nt::testEnv("NUI_TEXT_SCALE")) cfg_.launcher.textScale = atoi(t);
    theme().setTextScale(cfg_.launcher.textScale);
    refreshAssets();
    reloadTheme(false);
    refreshSave();
    refreshShortcuts();
    displayBefore_ = cfg_.display;

    if (!assetsReady()) enterWizard(Wiz::Welcome);
    else if (o.reimport) enterWizard(Wiz::Locate);
    else screen_ = Screen::Main;
    if (!o.screen.empty()) setupTestScreen(o.screen);
    if (assetsReady() && o.play && o.screen.empty()) play();
    if (cfg_.launcher.music) audio::music(theme().musicPath());
    if (nt::testEnv("NUI_CHICK")) background().forceChick(0.3);

    double t0 = SDL_GetTicks() / 1000.0;
    bool shotTaken = false;
    while (!quit_) {
        now_ = SDL_GetTicks() / 1000.0 - t0;
        double dt = std::clamp(now_ - lastFrame_, 0.0, 0.1);
        lastFrame_ = now_;
        Input& in = input();
        in.beginFrame();
        SDL_Event e;
        while (SDL_PollEvent(&e)) in.handle(e);
        in.endFrame(now_);
        if (in.quit) break;
        if (in.key(SDLK_F11)) gfx().toggleFullscreen();
        if (!in.dropped.empty()) {
            if (screen_ == Screen::Wizard && (wiz_ == Wiz::Locate || wiz_ == Wiz::Result || wiz_ == Wiz::Welcome)) {
                browser_.close();
                startScan(in.dropped);
            } else if (screen_ == Screen::Main && tab_ == Data && dataPage_ == 1) {
                saveImportPreview(in.dropped);
            } else if (screen_ == Screen::Main) {
                enterWizard(Wiz::Locate);
                startScan(in.dropped);
            }
        }
        {
            std::lock_guard<std::mutex> lk(dialogMutex_);
            if (dialogFailed_) {
                dialogFailed_ = false;
                Pick k = dialogKind_;
                dialogKind_ = Pick::None;
                // native dialogs unavailable: use the built-in browser instead
                browserKind_ = k;
                if (k == Pick::Dump || k == Pick::DumpFolder) browser_.open(cfg_.game.dumpSource.empty() ? "" :
                    fs::u8path(cfg_.game.dumpSource).parent_path().u8string());
                else browser_.openFiles("", k == Pick::SaveImport ? std::vector<std::string>{".dat", ".json"}
                                                               : std::vector<std::string>{}, "choose a file or folder",
                                        k != Pick::SaveImport);
            } else if (!dialogResult_.empty()) {
                std::string p = dialogResult_;
                Pick k = dialogKind_;
                dialogResult_.clear();
                dialogKind_ = Pick::None;
                onPicked(k, p);
            }
        }
        audio::update(now_);
        pollGame();
        bool focused = (SDL_GetWindowFlags(gfx().window()) & SDL_WINDOW_INPUT_FOCUS) != 0 || shotMode;
        bool still = cfg_.launcher.staticBackground && now_ > 0.5;
        background().update(now_, dt, !focused || still);
        if (in.pointerPressed && in.usingPointer) background().click(in.px, in.py);

        gfx().begin();
        UI& u = ui();
        u.beginFrame(now_);
        if (!pendingFocus_.empty()) {
            u.focus(pendingFocus_);
            pendingFocus_.clear();
        }
        background().draw(now_);
        header();
        if (screen_ == Screen::Wizard) wizardFrame();
        else mainFrame();
        u.drawEffects();
        overlays();
        if (fadeFrom_ && now_ - fadeStart_ < 0.9) {
            float a = (float)(1.0 - (now_ - fadeStart_) / 0.9);
            gfx().draw(fadeFrom_, 0, 0, (float)kW, (float)kH, Color(255, 255, 255).fade(a));
        } else if (fadeFrom_) gfx().destroy(fadeFrom_);
        u.endFrame();

        if (shotMode && !shotTaken && now_ * 1000.0 >= opt_.shotMs) {
            shotTaken = true;
            if (!gfx().saveCanvasPNG(opt_.shot)) SDL_Log("launcher: could not write %s", opt_.shot.c_str());
            else SDL_Log("launcher: screenshot %s", opt_.shot.c_str());
            break;
        }
        gfx().present();
        if (shotMode) SDL_Delay(5);
    }
    // remember the window (not in test runs)
    if (!shotMode && !gfx().fullscreen()) {
        int x, y, w, h;
        SDL_GetWindowPosition(gfx().window(), &x, &y);
        SDL_GetWindowSize(gfx().window(), &w, &h);
        if (!(SDL_GetWindowFlags(gfx().window()) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_MAXIMIZED))) {
            cfg_.launcher.windowX = x;
            cfg_.launcher.windowY = y;
            cfg_.launcher.windowW = w;
            cfg_.launcher.windowH = h;
            saveConfig();
        }
    }
    job_.cancel = true;
    job_.join();
    if (detectTh_.joinable()) detectTh_.join();
    background().shutdown();
    input().shutdown();
    audio::shutdown();
    gfx().shutdown();
    return 0;
}

void App::refreshAssets() { assetsOk_ = nt::assetsComplete(cfg_.assetsDir()); }

void App::reloadTheme(bool crossfade) {
    if (crossfade) {
        if (fadeFrom_) gfx().destroy(fadeFrom_);
        fadeFrom_ = gfx().canvasSnapshot();
        fadeStart_ = now_;
    }
    std::string dir = assetsReady() ? cfg_.assetsDir() : std::string();
    ios::setAssetsDir(dir);
    theme().load(dir, fontsDir_);
    theme().useFallback(opt_.fallbackTheme || nt::testEnv("NUI_FORCE_FALLBACK") || !theme().realAvailable());
    background().reset(theme().real());
    background().setCoreAlpha(1.0f);
    if (cfg_.launcher.music) audio::music(theme().musicPath());
}

void App::saveConfig() {
    if (!opt_.screen.empty()) return;   // test screens (fake states) never write the config
    if (!cfg_.save()) SDL_Log("launcher: could not save config.json");
}

void App::applyAudio() {
    audio::setVolumes(cfg_.audio.master, cfg_.audio.music, cfg_.audio.sfx);
    if (cfg_.audio.device != audioDeviceOpen_) {
        audio::reopen(cfg_.audio.device);
        audioDeviceOpen_ = cfg_.audio.device;
    }
}

void App::toast(const std::string& text, double seconds, bool error) {
    toast_ = text;
    toastUntil_ = now_ + seconds;
    toastError_ = error;
    if (error) ui().error();
}

void App::openFolder(const std::string& path) {
    nt::makeDirs(path);
    std::string p = path;
    for (auto& c : p)
        if (c == '\\') c = '/';
    std::string raw = p.size() && p[0] == '/' ? p.substr(1) : p;
    std::string enc;
    static const char* hex = "0123456789ABCDEF";
    for (unsigned char ch : raw) {
        if (isalnum(ch) || ch == '/' || ch == ':' || ch == '-' || ch == '_' || ch == '.' || ch == '~') enc += (char)ch;
        else { enc += '%'; enc += hex[ch >> 4]; enc += hex[ch & 15]; }
    }
    std::string url = "file:///" + enc;
    if (!SDL_OpenURL(url.c_str())) {
        SDL_Log("launcher: open %s failed: %s", url.c_str(), SDL_GetError());
        toast("could not open the folder", 4, true);
    }
}

void App::copySupportInfo() {
    SDL_SetClipboardText(supportInfo().c_str());
    toast("support info copied to the clipboard (your home folder is shown as ~)");
    theme().sndConfirm();
}

// ------------------------------------------------------------------ native dialogs
void App::openDialog(Pick kind) {
    {
        std::lock_guard<std::mutex> lk(dialogMutex_);
        dialogKind_ = kind;
    }
    auto cb = [](void* ud, const char* const* list, int) {
        auto* self = (App*)ud;
        std::lock_guard<std::mutex> lk(self->dialogMutex_);
        if (!list) self->dialogFailed_ = true;   // error: no native dialog on this system
        else if (list[0]) self->dialogResult_ = list[0];
        else self->dialogKind_ = Pick::None;      // cancelled
    };
    std::string start = cfg_.game.dumpSource.empty() ? "" : fs::u8path(cfg_.game.dumpSource).parent_path().u8string();
    switch (kind) {
        case Pick::Dump: {
            static const SDL_DialogFileFilter f[] = {{"Newtonica (.ipa)", "ipa"}, {"All files", "*"}};
            SDL_ShowOpenFileDialog(cb, this, gfx().window(), f, 2, start.empty() ? nullptr : start.c_str(), false);
            break;
        }
        case Pick::DumpFolder:
        case Pick::TouchHle:
        case Pick::IosBackup:
            SDL_ShowOpenFolderDialog(cb, this, gfx().window(), kind == Pick::DumpFolder && !start.empty() ? start.c_str() : nullptr, false);
            break;
        case Pick::SaveImport: {
            static const SDL_DialogFileFilter f[] = {{"Newtonica save (.dat, .json)", "dat;json"}, {"All files", "*"}};
            SDL_ShowOpenFileDialog(cb, this, gfx().window(), f, 2, nullptr, false);
            break;
        }
        case Pick::SaveExportDat: {
            static const SDL_DialogFileFilter f[] = {{"Newtonica save (.dat)", "dat"}};
            SDL_ShowSaveFileDialog(cb, this, gfx().window(), f, 1, "newtonica102.dat");
            break;
        }
        case Pick::SaveExportJson: {
            static const SDL_DialogFileFilter f[] = {{"Readable save (.json)", "json"}};
            SDL_ShowSaveFileDialog(cb, this, gfx().window(), f, 1, "newtonica-save.json");
            break;
        }
        default: break;
    }
}

// ------------------------------------------------------------------ game launch
void App::play(const std::vector<std::string>& extra) {
    if (game_.running()) return;
    if (!assetsReady()) {
        enterWizard(Wiz::Locate);
        return;
    }
    saveConfig();
    std::string err;
    if (!game_.start(extra, err)) {
        toast("could not start the game: " + err, 6, true);
        previewRunning_ = false;
        return;
    }
    background().kick(3.0f);
    audio::music("");
    if (!previewRunning_) {
        if (cfg_.launcher.onPlay == "close") quit_ = true;
        else if (cfg_.launcher.onPlay == "minimize") SDL_MinimizeWindow(gfx().window());
    }
}

void App::startPreview() {
    previewRunning_ = true;
    play({"--preview", "6"});
}

void App::pollGame() {
    if (!game_.finished()) return;
    int code = game_.exitCode();
    SDL_RestoreWindow(gfx().window());
    SDL_RaiseWindow(gfx().window());
    nt::Config fresh;   // the game may write back in-game changes (e.g. orientation)
    if (fresh.load()) {
        cfg_.game.orientation = fresh.game.orientation;
    }
    refreshSave();
    bool wasPreview = previewRunning_;
    previewRunning_ = false;
    if (code == 2) {
        toast("the game could not find its files: please import your copy again", 8, true);
        enterWizard(Wiz::Locate);
    } else if (code == 3) {
        dlg_ = Dlg::ConfigError;
    } else if (code != 0) {
        dlg_ = Dlg::Crash;
        crashCode_ = code;
        crashLog_ = newestGameLog();
        crashLines_ = nt::Log::tail(crashLog_, 40);
    } else if (wasPreview) {
        dlg_ = Dlg::Keep;
        keepUntil_ = now_ + 15;
    }
    if (cfg_.launcher.music) audio::music(theme().musicPath());
}

// ------------------------------------------------------------------ wizard actions
void App::enterWizard(Wiz step) {
    screen_ = Screen::Wizard;
    wiz_ = step;
    browser_.close();
    ui().focus("");
    if (step == Wiz::Locate) startAutoDetect();
}

void App::startAutoDetect() {
    if (detecting_ || !opt_.screen.empty()) return;
    if (detectTh_.joinable()) detectTh_.join();
    detecting_ = true;
    std::string exeDir = nt::Paths::exeDir(), last = cfg_.game.dumpSource;
    detectTh_ = std::thread([this, exeDir, last] {
        auto found = nt::autoDetectDumps(exeDir, last);
        std::lock_guard<std::mutex> lk(detectMutex_);
        detected_ = found;
        detecting_ = false;
    });
}

void App::startScan(const std::string& path) {
    if (job_.running) return;
    job_.join();
    fakeJob_ = false;
    dumpPath_ = path;
    wiz_ = Wiz::Checking;
    job_.done = false;
    job_.cancel = false;
    job_.cur = 0;
    job_.total = 0;
    job_.running = true;
    job_.th = std::thread([this, path] {
        auto cands = nt::scanForDumps(path);
        candidates_ = cands;
        check_ = nt::verifyDump(cands.empty() ? path : cands.front());
        job_.running = false;
        job_.done = true;
    });
}

void App::startImport(bool allowUnknown) {
    if (job_.running) return;
    job_.join();
    fakeJob_ = false;
    wiz_ = Wiz::Importing;
    job_.done = false;
    job_.cancel = false;
    job_.cur = 0;
    job_.total = 0;
    job_.running = true;
    std::string src = check_.source.empty() ? dumpPath_ : check_.source;
    std::string dest = cfg_.assetsDir();
    job_.th = std::thread([this, src, dest, allowUnknown] {
        import_ = nt::importDumpChecked(src, dest, allowUnknown,
                                        [this](int d, int t, const std::string& it) {
                                            job_.cur = d;
                                            job_.total = t;
                                            std::lock_guard<std::mutex> lk(job_.m);
                                            job_.item = it;
                                        },
                                        &job_.cancel);
        job_.running = false;
        job_.done = true;
    });
}

void App::onImported() {
    cfg_.game.dumpSource = check_.source.empty() ? dumpPath_ : check_.source;
    cfg_.game.dumpVersion = check_.version;
    cfg_.game.dumpVerified = check_.status == nt::DumpStatus::Verified;
    saveConfig();
    refreshAssets();
    reloadTheme(true);   // fade into the real theme; the core lights up
    refreshSave();
    wiz_ = Wiz::Setup;
    setupPreset_ = cfg_.display.mode != "windowed" ? 2 : (cfg_.display.windowScale >= 3 ? 1 : 0);
    setFocus("setup.next");
}

// ------------------------------------------------------------------ header / footer
void App::header() {
    float lw = theme().logo(40, 18, 58);
    (void)lw;
    std::string v = std::string("v") + nt::kVersion + (nt::Paths::portable() ? "  ·  portable" : "");
    theme().text(v, 600, 22, Theme::kSmall, pal::textDim, Align::Right, 320, Role::Body);
    theme().text("unofficial fan port", 600, 44, Theme::kSmall, pal::textDim.fade(0.8f), Align::Right, 320, Role::Body);
}

void App::footer(bool tabs) {
    UI& u = ui();
    if (!toast_.empty() && now_ < toastUntil_)   // a toast replaces the help line for a moment
        theme().textMid(toast_, (float)kHelp.x, (float)kHelp.y, (float)kHelp.h, Theme::kBody, toastError_ ? pal::warn : pal::pink,
                        Align::Left, (float)kHelp.w, Role::Body);
    else u.helpLine(kHelp);
    std::vector<Prompt> pr{{Act::Ok, "select"}, {Act::Back, "back"}};
    if (tabs) {
        pr.push_back({Act::TabPrev, ""});
        pr.push_back({Act::TabNext, "tabs"});
        if (tab_ == Display || tab_ == Audio || tab_ == Controls || tab_ == Game) pr.push_back({Act::Y, "defaults"});
        pr.push_back({Act::Start, "play"});
    }
    u.prompts(kPrompts, pr);
    if (game_.running())
        theme().textMid(previewRunning_ ? "testing the settings..." : "newtonica is running", 600, (float)kPrompts.y,
                        (float)kPrompts.h, Theme::kBody, pal::pink, Align::Right, 320, Role::Body);
}

// ------------------------------------------------------------------ wizard
namespace {
const char* statusTitle(nt::DumpStatus s) {
    switch (s) {
        case nt::DumpStatus::Verified: return "newtonica recognised";
        case nt::DumpStatus::UnknownVersion: return "unknown version";
        case nt::DumpStatus::NotNewtonica: return "this is not newtonica";
        case nt::DumpStatus::NotAnApp: return "not an iphone app";
        case nt::DumpStatus::Incomplete: return "files are missing";
        case nt::DumpStatus::Compressed: return "packed archive";
        case nt::DumpStatus::Unreadable: return "cannot read it";
        case nt::DumpStatus::NotFound: return "nothing found";
    }
    return "?";
}
}  // namespace

void App::wizardFrame() {
    UI& u = ui();
    theme().panel(kWizPanel);
    Rect c = kWizContent;
    if (browser_.isOpen()) {
        if (browser_.frame(c)) {
            Pick k = browserKind_;
            browserKind_ = Pick::None;
            onPicked(k == Pick::None ? Pick::Dump : k, browser_.result());
        }
        footer(false);
        return;
    }
    auto title = [&](const std::string& t) {
        theme().text(t, (float)c.x, (float)c.y, Theme::kTitle * 0.85f, pal::text, Align::Left, (float)c.w - 150);
    };
    int by = c.bottom() - 44;   // button row
    const int stepY = c.y + 2;
    {   // step dots
        int step = wiz_ == Wiz::Welcome ? 0 : wiz_ <= Wiz::Result ? 1 : wiz_ == Wiz::Importing ? 2 : wiz_ == Wiz::Setup ? 3 : 4;
        for (int i = 0; i < 5; i++)
            theme().star((float)c.right() - 120 + i * 24, (float)stepY + 14, i == step ? 16.0f : 9.0f,
                          i <= step ? (i == step ? pal::pink : pal::text) : pal::textDim.fade(0.6f));
    }
    switch (wiz_) {
        case Wiz::Welcome: {
            title("welcome");
            int y = c.y + 56;
            y += u.textBlock({c.x, y, c.w, 120},
                             "This is an unofficial PC port of Newtonica, the 2008 iPhone game by Field System. "
                             "It needs your own copy of the game: the .ipa file or the newtonica.app folder. "
                             "No part of the game comes with the port; its pictures and sounds are read from your copy.",
                             Theme::kBody, pal::textSoft) + 18;
            u.section({c.x, y, c.w, 28}, "photosensitivity");
            y += 32;
            y += u.textBlock({c.x, y, c.w, 90},
                             "Newtonica flashes the screen white when you miss and when the game ends. If flashing lights "
                             "affect you, turn on reduce flashing: it dims those flashes to 30 %.",
                             Theme::kBody, pal::textSoft) + 10;
            if (u.toggle("wiz.flash", {c.x, y, c.w / 2 + 120, kRowH}, "reduce flashing", cfg_.enhancements.reduceFlashing,
                         "Dims the white flash on a miss and at the end of a game. You can change it later.")) {
                if (cfg_.enhancements.preset == "original") cfg_.enhancements.preset = "custom";
                saveConfig();
            }
            if (u.focused().empty()) u.focus("wiz.next");
            if (u.button("wiz.next", {c.right() - 180, by, 180, 44}, "next", "Find your copy of Newtonica.")) {
                cfg_.enhancements.photosensitivityNoticeShown = true;
                saveConfig();
                enterWizard(Wiz::Locate);
                setFocus("wiz.ipa");
            }
            if (u.back() && assetsReady()) screen_ = Screen::Main;
            break;
        }
        case Wiz::Locate:
        case Wiz::Checking:
        case Wiz::Result: {
            title("find your copy");
            int y = c.y + 52;
            y += u.textBlock({c.x, y, c.w, 80},
                             "Choose the .ipa file or the newtonica.app folder, or drag it onto this window. App Store "
                             "copies with an encrypted program file work too: only the pictures and sounds are used.",
                             Theme::kBody, pal::textSoft) + 14;
            if (wiz_ == Wiz::Locate) {
                if (u.focused().empty()) u.focus("wiz.ipa");
                const int bw = 360, bh = 40;
                if (u.button("wiz.ipa", {c.x, y, bw, bh}, "choose .ipa file", "Opens a file dialog.", Align::Left))
                    openDialog(Pick::Dump);
                if (u.button("wiz.folder", {c.x, y + bh + 6, bw, bh}, "choose folder",
                             "A newtonica.app folder, or any folder that contains your copy.", Align::Left))
                    openDialog(Pick::DumpFolder);
                if (u.button("wiz.browse", {c.x, y + 2 * (bh + 6), bw, bh}, "controller browser",
                             "A file browser you can use with a controller (or when no file dialog opens).", Align::Left)) {
                    browserKind_ = Pick::Dump;
                    browser_.open(cfg_.game.dumpSource.empty() ? "" :
                                  fs::u8path(cfg_.game.dumpSource).parent_path().u8string());
                    setFocus("fb.list");
                }
                // auto-detected candidates
                int rx = c.x + bw + 40, rw = c.right() - rx;
                theme().text("found on this computer", (float)rx, (float)y + 4, Theme::kLabel * 0.8f, pal::textDim);
                std::vector<std::string> found;
                {
                    std::lock_guard<std::mutex> lk(detectMutex_);
                    found = detected_;
                }
                int ry = y + 34;
                if (detecting_) {
                    theme().text("searching downloads, desktop, documents...", (float)rx, (float)ry + 6, Theme::kBody,
                                 pal::textDim, Align::Left, (float)rw, Role::Body);
                } else if (found.empty()) {
                    u.textBlock({rx, ry + 4, rw, 80},
                                "Nothing found next to the launcher or in your downloads, desktop and documents folders.",
                                Theme::kBody, pal::textDim);
                } else {
                    for (size_t i = 0; i < found.size() && i < 4; i++) {
                        fs::path fp = fs::u8path(found[i]);
                        std::string label = fp.filename().u8string();
                        std::string where = fp.parent_path().filename().u8string();
                        std::string shown = shortPath(label, 28) + (where.empty() ? "" : "  (" + shortPath(where, 16) + ")");
                        Rect br{rx, ry + (int)i * 44, rw, 40};
                        if (u.button("wiz.cand" + std::to_string(i), br, "", anonymizePath(found[i]), Align::Left))
                            startScan(found[i]);
                        theme().textMid(shown, (float)br.x + 14, (float)br.y, (float)br.h, Theme::kBody,
                                        u.isFocused("wiz.cand" + std::to_string(i)) ? pal::focus : pal::text,
                                        Align::Left, (float)br.w - 20, Role::Body);
                    }
                }
                if (u.button("wiz.back", {c.x, by, 160, 44}, "back") || u.back()) {
                    theme().sndBack();
                    if (assetsReady()) screen_ = Screen::Main;
                    else wiz_ = Wiz::Welcome;
                }
            } else if (wiz_ == Wiz::Checking) {
                theme().text("checking your copy...", (float)c.x, (float)y + 6, Theme::kLabel, pal::pink);
                float t = (float)std::fmod(now_ * 0.6, 1.0);
                u.progress({c.x, y + 50, c.w, 16}, fakeJob_ ? 0.4f : t);
                theme().text(shortPath(anonymizePath(dumpPath_), 90), (float)c.x, (float)y + 76, Theme::kSmall,
                             pal::textDim, Align::Left, (float)c.w, Role::Body);
                if (job_.done) {
                    job_.join();
                    job_.done = false;
                    if (check_.status == nt::DumpStatus::Verified) startImport(false);
                    else {
                        wiz_ = Wiz::Result;
                        setFocus(check_.status == nt::DumpStatus::UnknownVersion ? "wiz.anyway" : "wiz.other");
                        ui().error();
                    }
                }
            } else {   // Result: a problem was found
                bool unknown = check_.status == nt::DumpStatus::UnknownVersion;
                theme().text(statusTitle(check_.status), (float)c.x, (float)y, Theme::kLabel, unknown ? pal::pink : pal::focus);
                int ty = y + 36;
                ty += u.textBlock({c.x, ty, c.w, 110}, check_.message, Theme::kBody, pal::text) + 8;
                if (check_.encryptedExecutable)
                    ty += u.textBlock({c.x, ty, c.w, 30}, "The program file is encrypted (App Store copy): that is fine.",
                                      Theme::kSmall, pal::textDim) + 4;
                theme().text(shortPath(anonymizePath(dumpPath_), 100), (float)c.x, (float)ty, Theme::kSmall, pal::textDim,
                             Align::Left, (float)c.w, Role::Body);
                if (unknown && u.button("wiz.anyway", {c.x, by, 300, 44}, "import anyway",
                                        "Imports this copy although it differs from the known version."))
                    startImport(true);
                if (u.button("wiz.other", {c.right() - 300, by, 300, 44}, "choose another") || u.back()) {
                    theme().sndBack();
                    wiz_ = Wiz::Locate;
                    setFocus("wiz.ipa");
                }
            }
            break;
        }
        case Wiz::Importing: {
            title("importing");
            char buf[160];
            if (check_.total > 0)
                snprintf(buf, sizeof buf, "newtonica %s recognised (%d/%d files ok)", check_.version.empty() ? "1.0" : check_.version.c_str(),
                         check_.ok, check_.total);
            else snprintf(buf, sizeof buf, "copying the game's pictures and sounds");
            theme().text(buf, (float)c.x, (float)c.y + 60, Theme::kBody + 2, pal::good, Align::Left, (float)c.w, Role::Body);
            int t = job_.total, d = job_.cur;
            u.progress({c.x, c.y + 130, c.w, 18}, t > 0 ? (float)d / t : 0.0f);
            std::string item;
            {
                std::lock_guard<std::mutex> lk(job_.m);
                item = job_.item;
            }
            if (t > 0) item = std::to_string(d) + " / " + std::to_string(t) + "   " + item;
            theme().text(item, (float)c.x, (float)c.y + 160, Theme::kSmall, pal::textDim, Align::Left, (float)c.w, Role::Body);
            if (u.focused().empty()) u.focus("imp.cancel");
            if (u.button("imp.cancel", {c.right() - 180, by, 180, 44}, "cancel") || u.back()) job_.cancel = true;
            if (job_.done) {
                job_.join();
                job_.done = false;
                if (import_.ok) onImported();
                else {
                    check_.status = job_.cancel ? nt::DumpStatus::NotFound : nt::DumpStatus::Unreadable;
                    check_.message = job_.cancel ? "The import was cancelled. Nothing was changed." : import_.message;
                    wiz_ = Wiz::Result;
                    setFocus("wiz.other");
                }
            }
            break;
        }
        case Wiz::Setup: {
            title("quick setup");
            int y = c.y + 56;
            std::string done = std::to_string(import_.copied) + " files imported" +
                               (cfg_.game.dumpVerified ? " and verified." : " (unverified version).");
            theme().text(done, (float)c.x, (float)y, Theme::kBody + 2, pal::good, Align::Left, (float)c.w, Role::Body);
            y += 44;
            std::vector<std::string> presets{"window x2", "window x3", "fullscreen"};
            if (u.selector("setup.display", {c.x, y, c.w, kRowH}, "display", presets, setupPreset_,
                           "How the game window starts. Every display setting is in the display tab.")) {
                if (setupPreset_ == 2) cfg_.display.mode = "borderless";
                else {
                    cfg_.display.mode = "windowed";
                    cfg_.display.windowScale = setupPreset_ == 0 ? 2 : 3;
                    cfg_.display.customWidth = cfg_.display.customHeight = 0;
                }
                saveConfig();
            }
            y += kRowH + kRowGap;
            static const std::vector<std::string> orKeys{"landscape", "portrait", "landscape_flipped"};
            int oi = indexOf(orKeys, cfg_.game.orientation);
            if (u.selector("setup.orient", {c.x, y, c.w, kRowH}, "orientation", {"landscape", "portrait", "landscape flipped"},
                           oi, "How you hold the virtual iPhone. The title screen is always landscape, as on the iPhone.")) {
                cfg_.game.orientation = orKeys[oi];
                saveConfig();
            }
            y += kRowH + 18;
            std::string pad = input().gamepadName();
            theme().text(pad.empty() ? "no controller detected: mouse, keyboard and touch work too."
                                     : "controller detected: " + pad + ". The right stick spins the core.",
                         (float)c.x + 16, (float)y, Theme::kBody, pad.empty() ? pal::textDim : pal::good, Align::Left,
                         (float)c.w - 16, Role::Body);
            if (u.button("setup.next", {c.right() - 180, by, 180, 44}, "next")) {
                wiz_ = Wiz::Done;
                setFocus("done.play");
            }
            break;
        }
        case Wiz::Done: {
            title("all set");
            float lw = 404.0f * 90 / 148;
            theme().logo((float)c.cx() - lw / 2, (float)c.y + 70, 90);
            theme().text("Have fun. Every setting can be changed later from the tabs.", (float)c.x, (float)c.y + 190,
                         Theme::kBody, pal::textSoft, Align::Center, (float)c.w, Role::Body);
            if (u.bigButton("done.play", {c.cx() - 150, c.y + 236, 300, 90}, "play", "Start Newtonica.")) {
                screen_ = Screen::Main;
                tab_ = Home;
                play();
            }
            if (u.button("done.settings", {c.cx() - 120, by, 240, 44}, "settings", "Open the launcher's tabs.") || u.back()) {
                screen_ = Screen::Main;
                tab_ = Display;
                refreshDisplayLists();
            }
            break;
        }
    }
    footer(false);
}

// ------------------------------------------------------------------ main screen
void App::mainFrame() {
    UI& u = ui();
    static const std::vector<std::string> tabs{"play", "display", "audio", "controls", "game", "shortcuts", "data", "about"};
    int old = tab_;
    bool dialog = dlg_ != Dlg::None || u.modalOpen();
    u.tabBar("tabs", kTabBar, tabs, tab_);
    if (tab_ != old) {
        if (tab_ == Display) { refreshDisplayLists(); displayBefore_ = cfg_.display; }
        if (tab_ == Audio) refreshAudioDevices();
        if (tab_ == Shortcuts) refreshShortcuts();
        if (tab_ == Data) refreshSave();
        captureAction_.clear();
        restoreOpen_ = false;
        if (u.focused().rfind("tabs#", 0) != 0) u.focus("");
    }
    theme().panel(kPanel);
    Rect c = kContent;
    if (browser_.isOpen()) {   // built-in browser (no native dialogs on this system)
        if (browser_.frame(c)) {
            Pick k = browserKind_;
            browserKind_ = Pick::None;
            onPicked(k, browser_.result());
        }
        footer(false);
        return;
    }
    switch (tab_) {
        case Home: tabHome(c); break;
        case Display: tabDisplay(c); break;
        case Audio: tabAudio(c); break;
        case Controls: tabControls(c); break;
        case Game: tabGame(c); break;
        case Shortcuts: tabShortcuts(c); break;
        case Data: tabData(c); break;
        case About: tabAbout(c); break;
    }
    // Start = PLAY from anywhere (not while a dialog/capture is open)
    if (!dialog && captureAction_.empty() && !browser_.isOpen() && input().hit(Act::Start) && assetsReady()) play();
    // one-time photosensitivity notice for users who imported without the wizard
    if (dlg_ == Dlg::None && !cfg_.enhancements.photosensitivityNoticeShown && opt_.screen.empty()) dlg_ = Dlg::Notice;
    footer(true);
}

// Bottom button bar of a settings tab: a thin line and kBarH of space. Returns the rows' area.
Rect App::bottomBar(Rect c, int& barY) {
    barY = c.bottom() - kBarH + 4;
    gfx().fillF((float)c.x, (float)barY - 8, (float)c.w, 1, Color(255, 255, 255, 36));
    return {c.x, c.y, c.w, c.h - kBarH - 6};
}

bool App::defaultsButton(const std::string& id, Rect r, const char* section) {
    bool hit = ui().button(id, r, "defaults", "Resets this tab to the original game's behaviour.");
    if (!hit && !(input().hit(Act::Y) && dlg_ == Dlg::None && !ui().modalOpen() && captureAction_.empty())) return false;
    if (!hit) theme().sndConfirm();
    std::string s = section;
    if (s == "game") {
        cfg_.resetSection("game");
        cfg_.resetSection("enhancements");
        int ts = cfg_.launcher.textScale;
        std::string on = cfg_.launcher.onPlay;
        cfg_.resetSection("launcher");
        cfg_.launcher.textScale = ts;   // a launcher preference, not a game setting
        cfg_.launcher.onPlay = on;
    } else if (s == "input") {
        cfg_.resetSection("input");
    } else {
        cfg_.resetSection(s);
    }
    if (s == "audio") {
        bool m = cfg_.launcher.music;
        applyAudio();
        cfg_.launcher.music = m;
    }
    saveConfig();
    toast("defaults restored");
    return true;
}

// ------------------------------------------------------------------ dialogs
void App::overlays() {
    UI& u = ui();
    switch (dlg_) {
        case Dlg::None: break;
        case Dlg::Keep: {
            int left = std::max(0, (int)std::ceil(keepUntil_ - now_));
            int r = u.messageBox("keep", "keep these settings?",
                                 "The game ran with your new display settings. Keep them? They go back to the previous "
                                 "ones in " + std::to_string(left) + " s.",
                                 {"keep", "revert"});
            if (r == 1 || (r < 0 && now_ >= keepUntil_)) {
                cfg_.display = displayBefore_;
                saveConfig();
                toast("display settings reverted");
                dlg_ = Dlg::None;
            } else if (r == 0) {
                displayBefore_ = cfg_.display;
                dlg_ = Dlg::None;
            }
            break;
        }
        case Dlg::Crash: {
            std::string text = "Newtonica closed unexpectedly (exit code " + std::to_string(crashCode_) + ").";
            int from = std::max(0, (int)crashLines_.size() - 7);
            if (crashLines_.empty()) text += "\nNo log file was found.";
            else text += " Last lines of the log:";
            for (int i = from; i < (int)crashLines_.size(); i++)
                text += "\n" + shortPath(anonymizePath(crashLines_[i]), 84);
            int r = u.messageBox("crash", "closed unexpectedly", text, {"copy support info", "open log", "close"}, pal::focus);
            if (r == 0) { copySupportInfo(); dlg_ = Dlg::None; }
            else if (r == 1) {
                if (!crashLog_.empty()) SDL_OpenURL(("file:///" + crashLog_).c_str());
                else openFolder(nt::Paths::logsDir());
                dlg_ = Dlg::None;
            } else if (r == 2) dlg_ = Dlg::None;
            break;
        }
        case Dlg::ConfigError: {
            int r = u.messageBox("cfgerr", "settings not accepted",
                                 "The game could not use its settings file (exit code 3). Reset the display settings to "
                                 "the defaults and try again?",
                                 {"reset display", "close"}, pal::focus);
            if (r == 0) {
                cfg_.resetSection("display");
                saveConfig();
                toast("display settings reset");
            }
            if (r >= 0) dlg_ = Dlg::None;
            break;
        }
        case Dlg::RemoveFiles: {
            int r = u.messageBox("remove", "remove imported files?",
                                 "This deletes the game's pictures and sounds that were copied into the launcher's data "
                                 "folder. Your own copy and your saves are not touched. You can import again at any time.",
                                 {"remove", "cancel"});
            if (r == 0) {
                std::string dir = cfg_.assetsDir();
                // only ever delete the launcher-managed copy inside the data folder
                fs::path pd = fs::weakly_canonical(fs::u8path(dir)), dd = fs::weakly_canonical(fs::u8path(nt::Paths::dataDir()));
                std::string ps = pd.u8string(), ds = dd.u8string();
                bool ok = ps.rfind(ds, 0) == 0 && ps.size() > ds.size() && nt::removeImported(dir);
                cfg_.game.dumpVerified = false;
                cfg_.game.dumpVersion.clear();
                saveConfig();
                refreshAssets();
                reloadTheme(true);
                dlg_ = Dlg::None;
                if (!ok) toast("the files are outside the data folder and were not deleted", 6, true);
                enterWizard(Wiz::Welcome);
            } else if (r == 1) dlg_ = Dlg::None;
            break;
        }
        case Dlg::ClearScores1: {
            int r = u.messageBox("clear1", "clear high scores?",
                                 "All five high scores are deleted. A backup is made first.", {"continue", "cancel"});
            if (r == 0) dlg_ = Dlg::ClearScores2;
            else if (r == 1) dlg_ = Dlg::None;
            break;
        }
        case Dlg::ClearScores2: {
            int r = u.messageBox("clear2", "really clear them?", "This is the second confirmation. Clear the high scores now?",
                                 {"clear high scores", "cancel"}, pal::focus);
            if (r == 0) {
                std::string err;
                if (nt::SaveStore::clearHighScores(&err)) toast("high scores cleared (a backup was made)");
                else toast("could not clear: " + err, 6, true);
                refreshSave();
            }
            if (r >= 0) dlg_ = Dlg::None;
            break;
        }
        case Dlg::Discard: {
            int r = u.messageBox("discard", "discard the suspended game?",
                                 "The game you left in the middle is removed; your high scores stay. A backup is made first.",
                                 {"discard", "cancel"});
            if (r == 0) {
                std::string err;
                if (nt::SaveStore::discardSuspended(&err)) toast("suspended game discarded");
                else toast("could not discard: " + err, 6, true);
                refreshSave();
            }
            if (r >= 0) dlg_ = Dlg::None;
            break;
        }
        case Dlg::ImportSave: {
            std::string t = "High scores in this save: ";
            for (int i = 0; i < 5; i++) t += (i ? ", " : "") + std::to_string(pendingSave_.hiscore[i]);
            t += pendingSave_.suspended ? ". It holds a suspended game (level " + std::to_string(pendingSave_.level) + ")." : ".";
            t += " It replaces your current save; a backup of the current one is made first.";
            int r = u.messageBox("impsave", "import this save?", t, {"import", "cancel"});
            if (r == 0) {
                std::string err;
                if (nt::SaveStore::importFile(pendingSaveFile_, &err)) toast("save imported (the previous one was backed up)");
                else toast("could not import: " + err, 6, true);
                refreshSave();
            }
            if (r >= 0) dlg_ = Dlg::None;
            break;
        }
        case Dlg::Info: {
            if (u.messageBox("info", "note", dlgText_, {"ok"}) >= 0) dlg_ = Dlg::None;
            break;
        }
        case Dlg::Notice: {
            int r = u.messageBox("notice", "photosensitivity",
                                 "Newtonica flashes the screen white when you miss and when the game ends. If flashing "
                                 "lights affect you, turn on reduce flashing: it dims those flashes to 30 %.",
                                 {"reduce flashing", "ok"});
            if (r >= 0) {
                cfg_.enhancements.photosensitivityNoticeShown = true;
                if (r == 0) {
                    cfg_.enhancements.reduceFlashing = true;
                    if (cfg_.enhancements.preset == "original") cfg_.enhancements.preset = "custom";
                }
                saveConfig();
                dlg_ = Dlg::None;
            }
            break;
        }
    }
}

}  // namespace nl

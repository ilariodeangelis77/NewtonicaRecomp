#include "core/Config.h"

#include <SDL3/SDL.h>

#include <filesystem>

#include "core/FileIO.h"
#include "core/Paths.h"
#include "json.hpp"

using nlohmann::json;
namespace fs = std::filesystem;

namespace nt {
namespace {

template <class T>
void rd(const json& j, const char* k, T& v) {
    auto it = j.find(k);
    if (it == j.end()) return;
    try {
        v = it->get<T>();
    } catch (...) {
        SDL_Log("config: bad value for '%s', using default", k);
    }
}

json section(const json& root, const char* name) {
    auto it = root.find(name);
    return (it != root.end() && it->is_object()) ? *it : json::object();
}

json& obj(json& root, const char* name) {
    json& o = root[name];
    if (!o.is_object()) o = json::object();
    return o;
}

// version 1 (port 0.1): flat keys
void migrateV1(const json& r, Config& c) {
    rd(r, "windowMode", c.display.mode);
    if (c.display.mode == "fullscreen") c.display.mode = "borderless";
    rd(r, "windowScale", c.display.windowScale);
    rd(r, "renderMode", c.display.render);
    rd(r, "renderScale", c.display.renderScale);
    rd(r, "msaa", c.display.msaa);
    rd(r, "filter", c.display.filter);
    rd(r, "integerScaling", c.display.integerScaling);
    rd(r, "vsync", c.display.vsync);
    rd(r, "orientation", c.game.orientation);
    rd(r, "masterVolume", c.audio.master);
    rd(r, "musicVolume", c.audio.music);
    rd(r, "sfxVolume", c.audio.sfx);
    rd(r, "muteInBackground", c.audio.muteInBackground);
    rd(r, "pauseInBackground", c.game.pauseInBackground);
    rd(r, "audioDevice", c.audio.device);
    rd(r, "wheelPinchStep", c.input.wheelPinchStep);
    rd(r, "gamepad", c.input.gamepad.enabled);
    rd(r, "webButton", c.game.webButton);
    rd(r, "assetsDir", c.game.assetsDir);
    rd(r, "overrideDir", c.game.overrideDir);
    SDL_Log("config: migrated version-1 settings");
}

}  // namespace

Config& Config::get() {
    static Config c;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        c.load();
    }
    return c;
}

bool Config::load(const std::string& file, std::string* error) {
    std::string path = file.empty() ? Paths::configFile() : file;
    std::vector<uint8_t> d;
    if (!readFile(path, d)) {
        if (error) *error = "missing";
        return false;
    }
    raw.assign(d.begin(), d.end());
    json root = json::parse(raw, nullptr, false);
    if (root.is_discarded() || !root.is_object()) {
        SDL_Log("config: %s is not valid JSON, using defaults", path.c_str());
        if (error) *error = "invalid";
        raw.clear();
        return false;
    }
    int ver = 1;
    rd(root, "version", ver);
    if (ver < 2 && !root.contains("display")) {
        migrateV1(root, *this);
        raw = "{}";  // drop the flat keys on the next save
        version = 2;
        return true;
    }
    version = 2;
    json g = section(root, "game");
    rd(g, "dump_source", game.dumpSource);
    rd(g, "dump_version", game.dumpVersion);
    rd(g, "dump_verified", game.dumpVerified);
    rd(g, "assets_dir", game.assetsDir);
    rd(g, "override_dir", game.overrideDir);
    rd(g, "orientation", game.orientation);
    rd(g, "pause_in_background", game.pauseInBackground);
    rd(g, "web_button", game.webButton);
    json dsp = section(root, "display");
    rd(dsp, "mode", display.mode);
    rd(dsp, "monitor", display.monitor);
    rd(dsp, "window_scale", display.windowScale);
    rd(dsp, "custom_width", display.customWidth);
    rd(dsp, "custom_height", display.customHeight);
    rd(dsp, "fullscreen_resolution", display.fullscreenResolution);
    rd(dsp, "render", display.render);
    rd(dsp, "render_scale", display.renderScale);
    rd(dsp, "msaa", display.msaa);
    rd(dsp, "filter", display.filter);
    rd(dsp, "integer_scaling", display.integerScaling);
    rd(dsp, "borders", display.borders);
    rd(dsp, "vsync", display.vsync);
    rd(dsp, "show_fps", display.showFps);
    json a = section(root, "audio");
    rd(a, "master", audio.master);
    rd(a, "music", audio.music);
    rd(a, "sfx", audio.sfx);
    rd(a, "device", audio.device);
    rd(a, "mute_in_background", audio.muteInBackground);
    json in = section(root, "input");
    rd(in, "mouse_as_touch", input.mouseAsTouch);
    rd(in, "wheel_pinch_step", input.wheelPinchStep);
    json gp = section(in, "gamepad");
    auto& G = input.gamepad;
    rd(gp, "enabled", G.enabled);
    rd(gp, "guid", G.guid);
    rd(gp, "glyphs", G.glyphs);
    rd(gp, "spin", G.spin);
    rd(gp, "spin_sensitivity", G.spinSensitivity);
    rd(gp, "pointer_speed", G.pointerSpeed);
    rd(gp, "deadzone_inner", G.deadzoneInner);
    rd(gp, "deadzone_outer", G.deadzoneOuter);
    rd(gp, "curve", G.curve);
    rd(gp, "invert_x", G.invertX);
    rd(gp, "invert_y", G.invertY);
    rd(gp, "motion_tilt", G.motionTilt);
    rd(gp, "motion_sensitivity", G.motionSensitivity);
    rd(gp, "rumble", G.rumble);
    json gb = section(gp, "bindings");
    for (auto it = gb.begin(); it != gb.end(); ++it)
        if (it->is_string()) G.bindings[it.key()] = it->get<std::string>();
    json kb = section(section(in, "keyboard"), "keys");
    for (auto it = kb.begin(); it != kb.end(); ++it)
        if (it->is_string()) input.keyboard.keys[it.key()] = it->get<std::string>();
    json e = section(root, "enhancements");
    auto& E = enhancements;
    rd(e, "preset", E.preset);
    rd(e, "reduce_flashing", E.reduceFlashing);
    rd(e, "high_contrast_meteors", E.highContrastMeteors);
    rd(e, "infinite_life", E.infiniteLife);
    rd(e, "start_level", E.startLevel);
    rd(e, "slow_motion", E.slowMotion);
    rd(e, "fix_button_hitbox", E.fixButtonHitbox);
    rd(e, "fix_star_twinkle", E.fixStarTwinkle);
    rd(e, "dev_options", E.devOptions);
    rd(e, "show_touches", E.showTouches);
    rd(e, "fixed_seed", E.fixedSeed);
    rd(e, "photosensitivity_notice_shown", E.photosensitivityNoticeShown);
    json l = section(root, "launcher");
    rd(l, "on_play", launcher.onPlay);
    rd(l, "music", launcher.music);
    rd(l, "text_scale", launcher.textScale);
    rd(l, "static_background", launcher.staticBackground);
    rd(l, "shortcut_target", launcher.shortcutTarget);
    rd(l, "window_w", launcher.windowW);
    rd(l, "window_h", launcher.windowH);
    rd(l, "window_x", launcher.windowX);
    rd(l, "window_y", launcher.windowY);
    json x = section(root, "extras");
    rd(x, "update_check", extras.updateCheck);
    rd(x, "update_feed", extras.updateFeed);
    rd(x, "touchhle_path", extras.touchhlePath);
    // sanitize
    if (display.windowScale < 1) display.windowScale = 1;
    if (display.msaa < 0) display.msaa = 0;
    if (E.startLevel < 1) E.startLevel = 1;
    if (launcher.textScale < 1 || launcher.textScale > 2) launcher.textScale = 1;
    return true;
}

bool Config::save(const std::string& file) const {
    std::string path = file.empty() ? Paths::configFile() : file;
    json root = json::parse(raw.empty() ? "{}" : raw, nullptr, false);
    if (root.is_discarded() || !root.is_object()) root = json::object();
    root["version"] = 2;
    auto& g = obj(root, "game");
    g["dump_source"] = game.dumpSource;
    g["dump_version"] = game.dumpVersion;
    g["dump_verified"] = game.dumpVerified;
    g["assets_dir"] = game.assetsDir;
    g["override_dir"] = game.overrideDir;
    g["orientation"] = game.orientation;
    g["pause_in_background"] = game.pauseInBackground;
    g["web_button"] = game.webButton;
    auto& d = obj(root, "display");
    d["mode"] = display.mode;
    d["monitor"] = display.monitor;
    d["window_scale"] = display.windowScale;
    d["custom_width"] = display.customWidth;
    d["custom_height"] = display.customHeight;
    d["fullscreen_resolution"] = display.fullscreenResolution;
    d["render"] = display.render;
    d["render_scale"] = display.renderScale;
    d["msaa"] = display.msaa;
    d["filter"] = display.filter;
    d["integer_scaling"] = display.integerScaling;
    d["borders"] = display.borders;
    d["vsync"] = display.vsync;
    d["show_fps"] = display.showFps;
    auto& a = obj(root, "audio");
    a["master"] = audio.master;
    a["music"] = audio.music;
    a["sfx"] = audio.sfx;
    a["device"] = audio.device;
    a["mute_in_background"] = audio.muteInBackground;
    auto& in = obj(root, "input");
    in["mouse_as_touch"] = input.mouseAsTouch;
    in["wheel_pinch_step"] = input.wheelPinchStep;
    auto& gp = obj(in, "gamepad");
    const auto& G = input.gamepad;
    gp["enabled"] = G.enabled;
    gp["guid"] = G.guid;
    gp["glyphs"] = G.glyphs;
    gp["spin"] = G.spin;
    gp["spin_sensitivity"] = G.spinSensitivity;
    gp["pointer_speed"] = G.pointerSpeed;
    gp["deadzone_inner"] = G.deadzoneInner;
    gp["deadzone_outer"] = G.deadzoneOuter;
    gp["curve"] = G.curve;
    gp["invert_x"] = G.invertX;
    gp["invert_y"] = G.invertY;
    gp["motion_tilt"] = G.motionTilt;
    gp["motion_sensitivity"] = G.motionSensitivity;
    gp["rumble"] = G.rumble;
    gp["bindings"] = G.bindings;
    obj(in, "keyboard")["keys"] = input.keyboard.keys;
    auto& e = obj(root, "enhancements");
    const auto& E = enhancements;
    e["preset"] = E.preset;
    e["reduce_flashing"] = E.reduceFlashing;
    e["high_contrast_meteors"] = E.highContrastMeteors;
    e["infinite_life"] = E.infiniteLife;
    e["start_level"] = E.startLevel;
    e["slow_motion"] = E.slowMotion;
    e["fix_button_hitbox"] = E.fixButtonHitbox;
    e["fix_star_twinkle"] = E.fixStarTwinkle;
    e["dev_options"] = E.devOptions;
    e["show_touches"] = E.showTouches;
    e["fixed_seed"] = E.fixedSeed;
    e["photosensitivity_notice_shown"] = E.photosensitivityNoticeShown;
    auto& l = obj(root, "launcher");
    l["on_play"] = launcher.onPlay;
    l["music"] = launcher.music;
    l["text_scale"] = launcher.textScale;
    l["static_background"] = launcher.staticBackground;
    l["shortcut_target"] = launcher.shortcutTarget;
    l["window_w"] = launcher.windowW;
    l["window_h"] = launcher.windowH;
    l["window_x"] = launcher.windowX;
    l["window_y"] = launcher.windowY;
    auto& x = obj(root, "extras");
    x["update_check"] = extras.updateCheck;
    x["update_feed"] = extras.updateFeed;
    x["touchhle_path"] = extras.touchhlePath;

    std::string text = root.dump(2);
    std::string tmp = path + ".tmp";
    FILE* f = fopenU8(tmp, "wb");
    if (!f) {
        SDL_Log("config: cannot write %s", tmp.c_str());
        return false;
    }
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    ok = fclose(f) == 0 && ok;
    std::error_code ec;
    if (ok) fs::rename(u8p(tmp), u8p(path), ec);
    if (!ok || ec) {
        SDL_Log("config: could not write %s", path.c_str());
        return false;
    }
    const_cast<Config*>(this)->raw = text;
    return true;
}

std::string Config::assetsDir() const {
    return game.assetsDir.empty() ? Paths::defaultAssetsDir() : game.assetsDir;
}

void Config::resetSection(const std::string& s) {
    if (s == "display") display = DisplayCfg{};
    else if (s == "audio") audio = AudioCfg{};
    else if (s == "input") input = InputCfg{};
    else if (s == "launcher") launcher = LauncherCfg{};
    else if (s == "extras") extras = ExtrasCfg{};
    else if (s == "enhancements") {
        bool shown = enhancements.photosensitivityNoticeShown, dev = enhancements.devOptions;
        enhancements = EnhancementsCfg{};
        enhancements.photosensitivityNoticeShown = shown;
        enhancements.devOptions = dev;
    } else if (s == "game") {
        GameCfg keep = game;
        game = GameCfg{};
        game.dumpSource = keep.dumpSource;
        game.dumpVersion = keep.dumpVersion;
        game.dumpVerified = keep.dumpVerified;
        game.assetsDir = keep.assetsDir;
    }
}

void EnhancementsCfg::applyPreset(const std::string& p) {
    // Presets touch accessibility only; practice, bug fixes and developer settings are never changed.
    preset = p;
    if (p == "original") {
        reduceFlashing = false;
        highContrastMeteors = false;
    } else if (p == "recommended") {
        reduceFlashing = true;
        highContrastMeteors = false;
    }
}

std::map<std::string, std::string> GamepadCfg::defaultBindings() {
    return {{"touch", "a"},                 // finger down at the pointer
            {"zoom_in", "righttrigger"},    // pinch out
            {"zoom_out", "lefttrigger"},    // pinch in
            {"tilt_left", "leftshoulder"},  // turn the phone counter-clockwise
            {"tilt_right", "rightshoulder"},
            {"pause", "start"}};            // the game's own pause (tap on the pause area)
}
std::map<std::string, std::string> KeyboardCfg::defaultKeys() {
    return {{"touch", "Space"}, {"tilt_left", "Q"}, {"tilt_right", "E"}, {"zoom_in", "="}, {"zoom_out", "-"},
            {"spin_up", "Up"}, {"spin_down", "Down"}, {"spin_left", "Left"}, {"spin_right", "Right"}};
}

}  // namespace nt

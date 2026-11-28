// ntcore: config.json shared by the game and the launcher (schema: LAUNCHER_PLAN.md §9, version 2).
// Defaults reproduce the original game. Unknown keys are preserved on save. A version-1 (flat) file
// written by port 0.1 is migrated on load.
#pragma once
#include <map>
#include <string>

namespace nt {

struct GameCfg {
    std::string dumpSource;            // path the user selected (.ipa / .app / folder)
    std::string dumpVersion;           // CFBundleVersion, e.g. "1.0"
    bool dumpVerified = false;
    std::string assetsDir;             // empty = Paths::defaultAssetsDir()
    std::string overrideDir;           // loose-file overrides, empty = off
    std::string orientation = "landscape";  // landscape | portrait | landscape_flipped
    bool pauseInBackground = true;     // focus lost -> applicationWillResignActive (pause:1)
    std::string webButton = "archive"; // archive | original | off
};

struct DisplayCfg {
    std::string mode = "windowed";     // windowed | borderless | exclusive
    std::string monitor;               // display name, empty = primary
    int windowScale = 2;               // windowed size = 480x320 (portrait 320x480) * scale
    int customWidth = 0, customHeight = 0;  // >0 overrides windowScale
    std::string fullscreenResolution = "desktop";  // exclusive: "desktop" or "WxH" / "WxH@Hz"
    std::string render = "hd";         // hd | original
    int renderScale = 0;               // hd: 0 = automatic
    int msaa = 4;                      // hd: 0 2 4 8
    std::string filter = "linear";     // linear | nearest
    bool integerScaling = false;       // original mode only
    std::string borders = "black";     // black | stars | blur
    bool vsync = true;
    bool showFps = false;
};

struct AudioCfg {
    float master = 1.0f, music = 1.0f, sfx = 1.0f;
    std::string device = "default";
    bool muteInBackground = true;
};

// Controls (LAUNCHER_PLAN.md §7.4). Every device ends up as iOS touches / accelerometer samples.
struct GamepadCfg {
    bool enabled = true;
    std::string guid = "auto";         // "auto" = first/most recent pad, else SDL GUID string
    std::string glyphs = "auto";       // auto | xbox | playstation | nintendo
    std::string spin = "right_stick";  // right_stick (swipe gesture) | off
    float spinSensitivity = 1.0f;      // swipe length multiplier
    float pointerSpeed = 1.0f;         // left-stick finger cursor speed multiplier
    float deadzoneInner = 0.15f, deadzoneOuter = 0.95f;
    std::string curve = "linear";      // linear | quadratic
    bool invertX = false, invertY = false;
    bool motionTilt = false;           // pad accelerometer -> virtual accelerometer
    float motionSensitivity = 1.0f;
    float rumble = 0.0f;               // ENHANCEMENT: the original never vibrated -> default off
    // action -> SDL gamepad button/axis name ("a", "b", "x", "y", "back", "start", "leftshoulder",
    // "rightshoulder", "lefttrigger", "righttrigger", "leftstick", "rightstick", "dpup", ... "" = none)
    std::map<std::string, std::string> bindings;
    static std::map<std::string, std::string> defaultBindings();
};

struct KeyboardCfg {
    std::map<std::string, std::string> keys;  // action -> SDL key name
    static std::map<std::string, std::string> defaultKeys();
};

struct InputCfg {
    bool mouseAsTouch = true;
    float wheelPinchStep = 30.0f;      // points of finger spread per wheel notch / +-
    GamepadCfg gamepad;
    KeyboardCfg keyboard;
    InputCfg() {
        gamepad.bindings = GamepadCfg::defaultBindings();
        keyboard.keys = KeyboardCfg::defaultKeys();
    }
};

// Enhancements & accessibility (LAUNCHER_PLAN.md §7.9). Every default reproduces the original game.
struct EnhancementsCfg {
    std::string preset = "original";   // original | recommended | custom
    // accessibility
    bool reduceFlashing = false;       // dim the white miss flash / death flash to 30 %
    bool highContrastMeteors = false;  // outline red/blue meteors
    // practice (high scores are not saved while any is active)
    bool infiniteLife = false;
    int startLevel = 1;                // 1 = original
    bool slowMotion = false;           // display timer at 20 Hz instead of 30 Hz
    // original-bug fixes (default = keep the bug)
    bool fixButtonHitbox = false;      // CButton hit box spans +-width (twice the drawn half-width)
    bool fixStarTwinkle = false;       // CBackground uses random() & 10 instead of % 10
    // developer
    bool devOptions = false;           // launcher: show the developer section
    bool showTouches = false;          // draw touch points
    int fixedSeed = 0;                 // 0 = mach_absolute_time
    bool photosensitivityNoticeShown = false;
    bool practiceActive() const { return infiniteLife || startLevel > 1 || slowMotion; }
    void applyPreset(const std::string& p);
};

struct LauncherCfg {
    std::string onPlay = "minimize";   // close | minimize | stay
    bool music = false;
    int textScale = 1;                 // 1 | 2 (larger launcher text)
    bool staticBackground = false;     // render the 3D core once instead of animating it
    std::string shortcutTarget = "launcher";  // launcher | game
    int windowW = 960, windowH = 640;
    int windowX = -1, windowY = -1;    // -1 = centred
};

struct ExtrasCfg {
    bool updateCheck = false;          // off by default; never downloads anything
    std::string updateFeed;            // empty = no release channel configured
    std::string touchhlePath;          // developer reference mode; empty = auto-detect
};

struct Config {
    int version = 2;
    GameCfg game;
    DisplayCfg display;
    AudioCfg audio;
    InputCfg input;
    EnhancementsCfg enhancements;
    LauncherCfg launcher;
    ExtrasCfg extras;

    static Config& get();                          // loaded lazily from Paths::configFile()
    // false (and defaults kept) when the file is missing or invalid; `error` = "missing" | "invalid".
    bool load(const std::string& file = "", std::string* error = nullptr);
    bool save(const std::string& file = "") const; // atomic (tmp + rename)
    std::string assetsDir() const;                 // resolved
    void resetSection(const std::string& section); // "display" / "audio" / ...
    std::string raw;                               // last loaded JSON text (keeps unknown keys)
};

}  // namespace nt

// Controller / keyboard -> iOS touches and accelerometer (LAUNCHER_PLAN.md §7.4).
// Pure logic, no SDL video or device calls: the platform layer samples the devices into a PadState
// and feeds key presses; everything else (gestures, deadzones, bindings, orientation) happens here,
// so tools/ntinputtest.cpp can drive it with synthetic input.
//
// Coordinates: "device points" are the iPhone's portrait 320x480 screen, origin top-left, as the
// game receives them in UITouch. "Screen space" is what the player sees in the window (x right,
// y down), which is the device screen rotated by the current display orientation.
#pragma once
#include <string>
#include <vector>

#include "core/Config.h"

namespace plat {

// Device orientation as reported by the virtual accelerometer (game's mAccel.dir values).
enum class Orient { CW = 0, Portrait = 90, CCW = 180 };

struct TouchEvent {
    int phase;   // 0 began, 1 moved, 3 ended, 4 cancelled
    int finger;  // see kFinger* below; 2+ real touch screen fingers, 9 scripted (test hooks)
    float x, y;  // device points
};

namespace input {

constexpr int kFingerPointer = 0;  // mouse / left-stick pointer / keyboard touch (one at a time)
constexpr int kFingerPinch = 1;    // synthetic pinch partner
constexpr int kFingerSpin = 7;     // right-stick / arrow-key swipe
constexpr float kDevW = 320.0f, kDevH = 480.0f;
constexpr float kCenterX = 160.0f, kCenterY = 240.0f;
constexpr float kSpinRadius = 110.0f;      // (legacy) arrow-key swipe reference length
// Right stick = "drag the core": while the stick is deflected the virtual finger keeps moving in that
// direction at kSpinHoldSpeed x deflection x spinSensitivity points per 60 Hz step (the game turns
// the core by half the last step per frame). A short push-and-release (<= kFlickTicks) ends with a
// fling step of kFlickStep x peak deflection x spinSensitivity (the game's own 0.99-damped fling);
// releasing after a longer hold lifts without a fling, so the core stops where you leave it.
constexpr float kSpinHoldSpeed = 20.0f;
constexpr float kFlickStep = 8.0f;
constexpr int kFlickTicks = 15;            // 0.25 s
constexpr int kReboundTicks = 6;           // 0.1 s: ignore the stick springing back the other way
constexpr float kPointerSpeed = 270.0f;    // points per second at full stick (x pointerSpeed)
constexpr double kSpinTick = 1.0 / 60.0;   // gesture sampling rate (the iPhone delivered ~60 Hz)

// ---- bindings
enum Action { ActTouch, ActZoomIn, ActZoomOut, ActTiltLeft, ActTiltRight, ActPause, ActCount };
const char* actionName(int a);  // config key: "touch", "zoom_in", ...
struct Binding {
    enum Kind { None, Button, Axis } kind = None;
    int code = -1;  // SDL_GamepadButton or SDL_GamepadAxis
};
// SDL gamepad button / axis name ("a", "leftshoulder", "righttrigger", ...). Case and '_' are
// ignored ("left_shoulder" == "leftshoulder"). "" / unknown -> None.
Binding parseBinding(const std::string& name);

// Keyboard actions (config input.keyboard.keys, SDL key names)
enum KeyAction { KeyTouch, KeyTiltLeft, KeyTiltRight, KeyZoomIn, KeyZoomOut, KeySpinUp, KeySpinDown,
                 KeySpinLeft, KeySpinRight, KeyPause, KeyActionCount };
const char* keyActionName(int a);  // "touch", "tilt_left", ... "spin_right", "pause"
int parseKey(const std::string& name);  // SDL_Keycode, 0 if unknown

// ---- stick shaping
// Radial deadzone: |v| <= inner -> 0, |v| >= outer -> 1, linear (or quadratic) in between.
float shapeMagnitude(float mag, float inner, float outer, bool quadratic);
// Raw stick (-1..1, SDL convention: y down) -> shaped vector (same direction, shaped magnitude).
void shapeStick(float x, float y, float inner, float outer, bool quadratic, float& ox, float& oy);

// ---- orientation
// A vector in screen space -> the same vector in device points, for the given display orientation
// (inverse rotation of the presentation in Platform.cpp's deviceFromLogical).
void screenToDevice(Orient o, float sx, float sy, float& dx, float& dy);
void deviceToScreen(Orient o, float dx, float dy, float& sx, float& sy);

// ---- motion tilt
// SDL gamepad accelerometer sample (m/s^2, pad frame: +X right, +Y up out of the face of a pad lying
// flat, +Z toward the player; at rest it reads +9.81 "up") -> iPhone UIAcceleration (units of g,
// iPhone frame: +x right, +y top of the screen, +z out of the screen; it reports gravity itself,
// so upright portrait = (0,-1,0) and flat face up = (0,0,-1)).
// The pad is treated as a phone standing in front of the player: the pad's face normal plays the
// phone's "top" axis, so holding the pad normally = phone upright, and rolling it like a steering
// wheel = turning the phone. `neutral` is the orientation a pad held level should give (the
// configured start orientation); `sensitivity` multiplies the roll angle.
// The axis table kPadToPhone in InputMapper.cpp is the one place to adjust for odd controllers.
void padAccelToPhone(const float sdl[3], Orient neutral, float sensitivity, float out[3]);

// ---- the mapper
struct PadState {
    bool connected = false;
    float lx = 0, ly = 0, rx = 0, ry = 0;  // -1..1, y down
    float lt = 0, rt = 0;                  // 0..1
    bool button[32] = {};                  // indexed by SDL_GamepadButton
};

struct Output {
    std::vector<TouchEvent> touches;
    int rotate = 0;     // -1 tilt left / +1 tilt right
    float pinch = 0;    // requested pinch (points of finger spread, + = zoom in)
    bool pause = false; // pause binding pressed
};

class InputMapper {
public:
    void configure(const nt::InputCfg& cfg);
    const nt::InputCfg& config() const { return cfg_; }
    Binding binding(int action) const { return bind_[action]; }
    int key(int keyAction) const { return keys_[keyAction]; }

    // Other pointer sources (mouse button held, synthetic pinch running): the mapper then starts
    // no new finger of its own.
    void setExternalBusy(bool busy) { externalBusy_ = busy; }
    bool fingerDown() const { return pointerDown_ || spinDown_; }

    // Per pump: pad state, display orientation, elapsed seconds.
    void update(const PadState& pad, Orient o, double dt, Output& out);
    // Keyboard (SDL_Keycode, no repeats). Returns true if the key was mapped.
    bool keyDown(int keycode, Orient o, Output& out);
    bool keyUp(int keycode, Orient o, Output& out);

    // Pointer (the ring drawn by the platform), device points
    float pointerX() const { return px_; }
    float pointerY() const { return py_; }
    bool pointerPressed() const { return pointerDown_; }
    double sinceActive() const { return sinceActive_; }  // seconds since the pad pointer was used
    bool spinActive() const { return spinDown_; }
    float spinX() const { return sx_; }
    float spinY() const { return sy_; }

private:
    void pointerPress(bool down, Output& out);
    void spinTick(float vx, float vy, Orient o, Output& out);  // one 60 Hz gesture step
    void keySwipeTick(Orient o, Output& out);

    nt::InputCfg cfg_;
    Binding bind_[ActCount];
    int keys_[KeyActionCount] = {};
    bool externalBusy_ = false;
    bool held_[ActCount] = {};     // pad action edge detection
    bool keyTouchHeld_ = false, padTouchHeld_ = false;
    // pointer
    float px_ = kCenterX, py_ = kCenterY;
    bool pointerDown_ = false;
    double sinceActive_ = 1e9;
    // spin finger
    bool spinDown_ = false;
    bool spinFromKeys_ = false;
    float sx_ = kCenterX, sy_ = kCenterY;  // finger position (device)
    float peak_ = 0;                        // largest stick magnitude of this gesture
    float lastDx_ = 0, lastDy_ = 0;         // last non-zero step
    int ticksSinceMove_ = 1000;
    int gestureTicks_ = 0;                  // ticks since the finger went down
    int ticksSinceLift_ = 1000;
    float liftDirX_ = 0, liftDirY_ = 0;     // stick direction of the last gesture (screen space)
    double spinAccum_ = 0;
    // arrow-key swipes: queued screen directions
    struct Swipe { float x, y; };
    std::vector<Swipe> swipeQueue_;
    int swipeStep_ = 0;
    Swipe swipe_{0, 0};
};

}  // namespace input
}  // namespace plat

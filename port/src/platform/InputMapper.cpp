// See InputMapper.h. Platform-layer code (not part of the original game).
#include "platform/InputMapper.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cctype>
#include <cmath>

namespace plat {
namespace input {

static const char* const kActionNames[ActCount] = {"touch", "zoom_in", "zoom_out", "tilt_left", "tilt_right", "pause"};
static const char* const kKeyNames[KeyActionCount] = {"touch", "tilt_left", "tilt_right", "zoom_in", "zoom_out",
                                                      "spin_up", "spin_down", "spin_left", "spin_right", "pause"};
const char* actionName(int a) { return a >= 0 && a < ActCount ? kActionNames[a] : ""; }
const char* keyActionName(int a) { return a >= 0 && a < KeyActionCount ? kKeyNames[a] : ""; }

static std::string normalize(const std::string& s) {
    std::string r;
    for (char c : s)
        if (c != '_' && c != ' ' && c != '-') r += (char)std::tolower((unsigned char)c);
    return r;
}

Binding parseBinding(const std::string& name) {
    Binding b;
    std::string n = normalize(name);
    if (n.empty()) return b;
    // a few friendly aliases on top of SDL's names
    if (n == "lt" || n == "l2") n = "lefttrigger";
    if (n == "rt" || n == "r2") n = "righttrigger";
    if (n == "lb" || n == "l1") n = "leftshoulder";
    if (n == "rb" || n == "r1") n = "rightshoulder";
    SDL_GamepadButton btn = SDL_GetGamepadButtonFromString(n.c_str());
    if (btn != SDL_GAMEPAD_BUTTON_INVALID) {
        b.kind = Binding::Button;
        b.code = (int)btn;
        return b;
    }
    SDL_GamepadAxis ax = SDL_GetGamepadAxisFromString(n.c_str());
    if (ax == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || ax == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) {
        b.kind = Binding::Axis;
        b.code = (int)ax;
    }
    return b;
}

int parseKey(const std::string& name) {
    if (name.empty()) return 0;
    SDL_Keycode k = SDL_GetKeyFromName(name.c_str());
    if (k == SDLK_UNKNOWN && name.size() == 1) k = (SDL_Keycode)std::tolower((unsigned char)name[0]);
    return (int)k;
}

// ---------------------------------------------------------------- shaping
float shapeMagnitude(float mag, float inner, float outer, bool quadratic) {
    inner = std::clamp(inner, 0.0f, 0.9f);
    outer = std::clamp(outer, inner + 0.05f, 1.0f);
    if (mag <= inner) return 0.0f;
    float t = std::min(1.0f, (mag - inner) / (outer - inner));
    return quadratic ? t * t : t;
}

void shapeStick(float x, float y, float inner, float outer, bool quadratic, float& ox, float& oy) {
    float m = std::sqrt(x * x + y * y);
    float s = shapeMagnitude(m, inner, outer, quadratic);
    if (s <= 0.0f || m <= 0.0f) { ox = oy = 0.0f; return; }
    ox = x / m * s;
    oy = y / m * s;
}

// ---------------------------------------------------------------- orientation
void screenToDevice(Orient o, float sx, float sy, float& dx, float& dy) {
    switch (o) {
    case Orient::Portrait: dx = sx; dy = sy; break;
    case Orient::CW: dx = sy; dy = -sx; break;   // device x runs down the window, y right-to-left
    case Orient::CCW: default: dx = -sy; dy = sx; break;  // device x runs up the window, y left-to-right
    }
}
void deviceToScreen(Orient o, float dx, float dy, float& sx, float& sy) {
    switch (o) {
    case Orient::Portrait: sx = dx; sy = dy; break;
    case Orient::CW: sx = -dy; sy = dx; break;
    case Orient::CCW: default: sx = dy; sy = -dx; break;
    }
}

// ---------------------------------------------------------------- motion tilt
// phone axis i = sum_j kPadToPhone[i][j] * pad axis j (before the sign flip from "reaction force"
// to "gravity"). Identity = the pad's X/Y/Z are the phone's x/y/z (see InputMapper.h). If a
// controller reports its axes differently, change this table (or add a per-type table).
static const float kPadToPhone[3][3] = {
    {1, 0, 0},
    {0, 1, 0},
    {0, 0, 1},
};

void padAccelToPhone(const float sdl[3], Orient neutral, float sensitivity, float out[3]) {
    const float g = 9.80665f;
    float p[3];
    for (int i = 0; i < 3; i++)
        p[i] = -(kPadToPhone[i][0] * sdl[0] + kPadToPhone[i][1] * sdl[1] + kPadToPhone[i][2] * sdl[2]) / g;
    // Roll of the pad in its X/Y plane, 0 when level (gravity along -y).
    const float kPi = 3.14159265f;
    float r = std::sqrt(p[0] * p[0] + p[1] * p[1]);
    float roll = std::atan2(p[1], p[0]) + kPi * 0.5f;
    if (roll > kPi) roll -= 2 * kPi;
    // Phone angle a level pad gives. The game only reads the lower half-plane (y < 0), so the two
    // landscape poses sit slightly inside it (like main.cpp's virtual accelerometer).
    float base = neutral == Orient::Portrait ? -kPi * 0.5f : neutral == Orient::CW ? -0.1f : -kPi + 0.1f;
    float a = base + roll * sensitivity;
    out[0] = r * std::cos(a);
    out[1] = r * std::sin(a);
    out[2] = p[2];
}

// ---------------------------------------------------------------- mapper
void InputMapper::configure(const nt::InputCfg& cfg) {
    cfg_ = cfg;
    for (int a = 0; a < ActCount; a++) {
        auto it = cfg.gamepad.bindings.find(kActionNames[a]);
        bind_[a] = it != cfg.gamepad.bindings.end() ? parseBinding(it->second) : Binding();
    }
    for (int a = 0; a < KeyActionCount; a++) {
        auto it = cfg.keyboard.keys.find(kKeyNames[a]);
        keys_[a] = it != cfg.keyboard.keys.end() ? parseKey(it->second) : 0;
    }
}

static bool bindingHeld(const Binding& b, const PadState& p, bool wasHeld) {
    if (b.kind == Binding::Button) return b.code >= 0 && b.code < 32 && p.button[b.code];
    if (b.kind == Binding::Axis) {
        float v = b.code == SDL_GAMEPAD_AXIS_LEFT_TRIGGER ? p.lt : p.rt;
        return wasHeld ? v > 0.35f : v > 0.5f;  // hysteresis
    }
    return false;
}

void InputMapper::pointerPress(bool down, Output& out) {
    if (down && !pointerDown_) {
        if (externalBusy_ || spinDown_) return;  // one finger at a time
        pointerDown_ = true;
        out.touches.push_back({0, kFingerPointer, px_, py_});
        sinceActive_ = 0;
    } else if (!down && pointerDown_) {
        pointerDown_ = false;
        out.touches.push_back({3, kFingerPointer, px_, py_});
    }
}

void InputMapper::update(const PadState& pad, Orient o, double dt, Output& out) {
    sinceActive_ += dt;
    const nt::GamepadCfg& g = cfg_.gamepad;
    bool quad = g.curve == "quadratic";
    if (pad.connected && g.enabled) {
        // actions (edge triggered)
        for (int a = 0; a < ActCount; a++) {
            bool h = bindingHeld(bind_[a], pad, held_[a]);
            bool pressed = h && !held_[a];
            held_[a] = h;
            switch (a) {
            case ActTouch:
                if (h != padTouchHeld_) {
                    padTouchHeld_ = h;
                    if (!keyTouchHeld_) pointerPress(h, out);
                }
                break;
            case ActZoomIn: if (pressed) out.pinch += cfg_.wheelPinchStep; break;
            case ActZoomOut: if (pressed) out.pinch -= cfg_.wheelPinchStep; break;
            case ActTiltLeft: if (pressed) out.rotate = -1; break;
            case ActTiltRight: if (pressed) out.rotate = +1; break;
            case ActPause: if (pressed) out.pause = true; break;
            default: break;
            }
        }
        // left stick: pointer
        float vx, vy;
        shapeStick(pad.lx, pad.ly, g.deadzoneInner, g.deadzoneOuter, quad, vx, vy);
        if (g.invertX) vx = -vx;
        if (g.invertY) vy = -vy;
        if (vx != 0 || vy != 0) {
            float sp = (float)(kPointerSpeed * std::max(0.05f, g.pointerSpeed) * dt);
            float ddx, ddy;
            screenToDevice(o, vx * sp, vy * sp, ddx, ddy);
            px_ = std::clamp(px_ + ddx, 0.0f, kDevW - 1);
            py_ = std::clamp(py_ + ddy, 0.0f, kDevH - 1);
            if (pointerDown_) out.touches.push_back({1, kFingerPointer, px_, py_});
            sinceActive_ = 0;
        }
        if (pointerDown_) sinceActive_ = 0;
    }
    // right stick spin / arrow-key swipes, sampled at 60 Hz
    float rx = 0, ry = 0;
    if (pad.connected && g.enabled && g.spin == "right_stick") {
        rx = g.invertX ? -pad.rx : pad.rx;
        ry = g.invertY ? -pad.ry : pad.ry;
    }
    spinAccum_ = std::min(spinAccum_ + dt, kSpinTick * 3);
    while (spinAccum_ >= kSpinTick) {
        spinAccum_ -= kSpinTick;
        if (spinFromKeys_ || (!spinDown_ && !swipeQueue_.empty() && rx * rx + ry * ry < 0.04f))
            keySwipeTick(o, out);
        else
            spinTick(rx, ry, o, out);
    }
}

// Right stick = dragging the core (see InputMapper.h): the finger starts at the screen centre and keeps
// moving in the stick direction while the stick is deflected, so holding the stick spins the core
// continuously (speed ~ deflection) and stops it when released. A quick push-and-release is a flick:
// the finger lifts with one more step, which the game's touchesEnded turns into its damped fling and
// one of the NE/NW/SE/SW spin sounds. The finger is not clamped to the screen: during play the game
// only uses the deltas between touch positions.
void InputMapper::spinTick(float rawX, float rawY, Orient o, Output& out) {
    const nt::GamepadCfg& g = cfg_.gamepad;
    float vx, vy;
    shapeStick(rawX, rawY, g.deadzoneInner, g.deadzoneOuter, g.curve == "quadratic", vx, vy);
    float mag = std::sqrt(vx * vx + vy * vy);
    float sens = std::max(0.05f, g.spinSensitivity);
    if (!spinDown_) {
        if (ticksSinceLift_ < 1000) ticksSinceLift_++;
        if (mag <= 0.0f || externalBusy_ || pointerDown_) return;
        // the stick springing back past the centre right after a flick is not a new gesture
        if (ticksSinceLift_ <= kReboundTicks && (vx * liftDirX_ + vy * liftDirY_) / mag < 0.3f) return;
        spinDown_ = true;
        spinFromKeys_ = false;
        peak_ = 0;
        gestureTicks_ = 0;
        sx_ = kCenterX;
        sy_ = kCenterY;
        lastDx_ = lastDy_ = 0;
        ticksSinceMove_ = 1000;
        out.touches.push_back({0, kFingerSpin, sx_, sy_});
    }
    gestureTicks_++;
    if (mag <= 0.0f) {
        float ex = sx_, ey = sy_;
        if (gestureTicks_ <= kFlickTicks + 1 && peak_ > 0.0f) {  // flick: lift with a fling step
            float lm = std::sqrt(liftDirX_ * liftDirX_ + liftDirY_ * liftDirY_);
            if (lm > 0.0f) {
                float step = kFlickStep * peak_ * sens, ddx, ddy;
                screenToDevice(o, liftDirX_ / lm * step, liftDirY_ / lm * step, ddx, ddy);
                ex += ddx;
                ey += ddy;
            }
        }
        out.touches.push_back({3, kFingerSpin, ex, ey});
        spinDown_ = false;
        ticksSinceLift_ = 0;
        return;
    }
    peak_ = std::max(peak_, mag);
    liftDirX_ = vx / mag;
    liftDirY_ = vy / mag;
    float step = kSpinHoldSpeed * mag * sens, ddx, ddy;
    screenToDevice(o, vx / mag * step, vy / mag * step, ddx, ddy);
    sx_ += ddx;
    sy_ += ddy;
    lastDx_ = ddx;
    lastDy_ = ddy;
    ticksSinceMove_ = 0;
    out.touches.push_back({1, kFingerSpin, sx_, sy_});
}

// Arrow keys: a short swipe from the centre in that screen direction (5 steps of 10 pt x
// spinSensitivity, then lift with one more step = a fling of ~10).
void InputMapper::keySwipeTick(Orient o, Output& out) {
    const int kSteps = 5;
    if (!spinFromKeys_) {
        if (swipeQueue_.empty() || externalBusy_ || pointerDown_ || spinDown_) return;
        swipe_ = swipeQueue_.front();
        swipeQueue_.erase(swipeQueue_.begin());
        spinDown_ = spinFromKeys_ = true;
        swipeStep_ = 0;
        sx_ = kCenterX;
        sy_ = kCenterY;
        out.touches.push_back({0, kFingerSpin, sx_, sy_});
        return;
    }
    float step = 10.0f * std::max(0.05f, cfg_.gamepad.spinSensitivity);
    float ddx, ddy;
    screenToDevice(o, swipe_.x * step, swipe_.y * step, ddx, ddy);
    sx_ = std::clamp(sx_ + ddx, 0.0f, kDevW - 1);
    sy_ = std::clamp(sy_ + ddy, 0.0f, kDevH - 1);
    if (++swipeStep_ <= kSteps) {
        out.touches.push_back({1, kFingerSpin, sx_, sy_});
    } else {
        out.touches.push_back({3, kFingerSpin, sx_, sy_});
        spinDown_ = spinFromKeys_ = false;
    }
}

bool InputMapper::keyDown(int k, Orient o, Output& out) {
    (void)o;
    if (k == 0) return false;
    bool mapped = false;
    for (int a = 0; a < KeyActionCount; a++) {
        if (keys_[a] != k) continue;
        mapped = true;
        switch (a) {
        case KeyTouch:
            keyTouchHeld_ = true;
            if (!padTouchHeld_) pointerPress(true, out);
            break;
        case KeyTiltLeft: out.rotate = -1; break;
        case KeyTiltRight: out.rotate = +1; break;
        case KeyZoomIn: out.pinch += cfg_.wheelPinchStep; break;
        case KeyZoomOut: out.pinch -= cfg_.wheelPinchStep; break;
        case KeySpinUp: case KeySpinDown: case KeySpinLeft: case KeySpinRight:
            if (swipeQueue_.size() < 2)
                swipeQueue_.push_back(a == KeySpinUp ? Swipe{0, -1} : a == KeySpinDown ? Swipe{0, 1}
                                      : a == KeySpinLeft ? Swipe{-1, 0} : Swipe{1, 0});
            break;
        case KeyPause: out.pause = true; break;
        default: break;
        }
    }
    return mapped;
}

bool InputMapper::keyUp(int k, Orient o, Output& out) {
    (void)o;
    if (k == 0 || keys_[KeyTouch] != k) return false;
    keyTouchHeld_ = false;
    if (!padTouchHeld_) pointerPress(false, out);
    return true;
}

}  // namespace input
}  // namespace plat

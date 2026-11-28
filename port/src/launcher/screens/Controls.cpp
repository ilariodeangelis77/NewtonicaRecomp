// CONTROLS tab (LAUNCHER_PLAN.md §7.4): sticks & feel, pad buttons, keyboard, live test area.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <map>

#include "launcher/App.h"
#include "launcher/Layout.h"

using namespace nui;

namespace nl {
namespace {

const std::vector<std::string> kPadNames{"a", "b", "x", "y", "leftshoulder", "rightshoulder", "lefttrigger", "righttrigger",
                                         "leftstick", "rightstick", "back", "start", "dpup", "dpdown", "dpleft", "dpright", ""};
const std::vector<std::pair<std::string, std::string>> kPadActions{
    {"touch", "touch"}, {"zoom_in", "zoom in"}, {"zoom_out", "zoom out"},
    {"tilt_left", "tilt left"}, {"tilt_right", "tilt right"}, {"pause", "pause"}};
const std::vector<std::pair<std::string, std::string>> kKeyActions{
    {"touch", "touch"}, {"spin_up", "spin up"}, {"spin_down", "spin down"}, {"spin_left", "spin left"},
    {"spin_right", "spin right"}, {"tilt_left", "tilt left"}, {"tilt_right", "tilt right"},
    {"zoom_in", "zoom in"}, {"zoom_out", "zoom out"}};

std::string padLabel(const std::string& n, Device d) {
    if (n.empty()) return "none";
    bool ps = d == Device::PlayStation, nin = d == Device::Nintendo;
    static const std::map<std::string, std::vector<const char*>> m{
        // xbox, playstation, nintendo
        {"a", {"a", "cross", "b"}}, {"b", {"b", "circle", "a"}}, {"x", {"x", "square", "y"}}, {"y", {"y", "triangle", "x"}},
        {"leftshoulder", {"lb", "l1", "l"}}, {"rightshoulder", {"rb", "r1", "r"}},
        {"lefttrigger", {"lt", "l2", "zl"}}, {"righttrigger", {"rt", "r2", "zr"}},
        {"leftstick", {"left stick click", "l3", "left stick click"}}, {"rightstick", {"right stick click", "r3", "right stick click"}},
        {"back", {"view", "create", "minus"}}, {"start", {"menu", "options", "plus"}},
        {"dpup", {"d-pad up", "d-pad up", "d-pad up"}}, {"dpdown", {"d-pad down", "d-pad down", "d-pad down"}},
        {"dpleft", {"d-pad left", "d-pad left", "d-pad left"}}, {"dpright", {"d-pad right", "d-pad right", "d-pad right"}}};
    auto it = m.find(n);
    if (it == m.end()) return n;
    return it->second[ps ? 1 : nin ? 2 : 0];
}

float applyDeadzone(float v, float inner, float outer) {
    float a = std::fabs(v);
    if (a < inner) return 0;
    float t = std::clamp((a - inner) / std::max(0.01f, outer - inner), 0.0f, 1.0f);
    return v < 0 ? -t : t;
}

// wireframe core for the test area (rotation around x and y)
void wireCore(float cx, float cy, float r, float rx, float ry, float alpha) {
    auto& g = gfx();
    const int lat = 8, lon = 12, seg = 36;
    auto proj = [&](float x, float y, float z, float& sx, float& sy, float& d) {
        float x1 = x * std::cos(ry) + z * std::sin(ry), z1 = -x * std::sin(ry) + z * std::cos(ry);
        float y2 = y * std::cos(rx) - z1 * std::sin(rx), z2 = y * std::sin(rx) + z1 * std::cos(rx);
        sx = cx + x1 * r;
        sy = cy + y2 * r;
        d = z2;
    };
    auto seg3 = [&](float ax, float ay, float az, float bx, float by, float bz, Color c) {
        float x0, y0, d0, x1, y1, d1;
        proj(ax, ay, az, x0, y0, d0);
        proj(bx, by, bz, x1, y1, d1);
        float k = 0.25f + 0.75f * ((d0 + d1) * 0.25f + 0.5f);
        g.line(x0, y0, x1, y1, 1.2f, c.fade(k * alpha));
    };
    for (int i = 1; i < lat; i++) {
        float phi = -1.5707963f + 3.14159265f * i / lat, y = std::sin(phi), rr = std::cos(phi);
        for (int s = 0; s < seg; s++) {
            float a0 = 6.2831853f * s / seg, a1 = 6.2831853f * (s + 1) / seg;
            seg3(rr * std::cos(a0), y, rr * std::sin(a0), rr * std::cos(a1), y, rr * std::sin(a1), pal::pink);
        }
    }
    for (int j = 0; j < lon; j++) {
        float th = 3.14159265f * j / lon;
        for (int s = 0; s < seg; s++) {
            float p0 = 6.2831853f * s / seg, p1 = 6.2831853f * (s + 1) / seg;
            seg3(std::cos(p0) * std::cos(th), std::sin(p0), std::cos(p0) * std::sin(th), std::cos(p1) * std::cos(th),
                 std::sin(p1), std::cos(p1) * std::sin(th), pal::purple);
        }
    }
}
}  // namespace

void App::controlsTest(Rect a) {
    auto& gp = cfg_.input.gamepad;
    Uint64 ns = SDL_GetTicksNS();
    float dt = testLastNs_ ? (float)((ns - testLastNs_) / 1e9) : 1.0f / 60;
    testLastNs_ = ns;
    dt = std::min(dt, 0.1f);
    float lx = 0, ly = 0, rx = 0, ry = 0, lt = 0, rt = 0;
    bool touch = false;
    if (SDL_Gamepad* p = input().activePad()) {
        auto ax = [&](SDL_GamepadAxis x) { return SDL_GetGamepadAxis(p, x) / 32767.0f; };
        lx = applyDeadzone(ax(SDL_GAMEPAD_AXIS_LEFTX), gp.deadzoneInner, gp.deadzoneOuter);
        ly = applyDeadzone(ax(SDL_GAMEPAD_AXIS_LEFTY), gp.deadzoneInner, gp.deadzoneOuter);
        rx = applyDeadzone(ax(SDL_GAMEPAD_AXIS_RIGHTX), gp.deadzoneInner, gp.deadzoneOuter);
        ry = applyDeadzone(ax(SDL_GAMEPAD_AXIS_RIGHTY), gp.deadzoneInner, gp.deadzoneOuter);
        lt = std::max(0.0f, ax(SDL_GAMEPAD_AXIS_LEFT_TRIGGER));
        rt = std::max(0.0f, ax(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER));
        auto it = gp.bindings.find("touch");
        if (it != gp.bindings.end() && !it->second.empty()) {
            SDL_GamepadButton b = SDL_GetGamepadButtonFromString(it->second.c_str());
            if (b != SDL_GAMEPAD_BUTTON_INVALID) touch = SDL_GetGamepadButton(p, b);
        }
    }
    if (gp.curve == "quadratic") {
        rx *= std::fabs(rx); ry *= std::fabs(ry); lx *= std::fabs(lx); ly *= std::fabs(ly);
    }
    if (gp.invertX) rx = -rx;
    if (gp.invertY) ry = -ry;
    // keyboard spin keys
    const bool* ks = SDL_GetKeyboardState(nullptr);
    auto key = [&](const char* act) {
        auto it = cfg_.input.keyboard.keys.find(act);
        if (it == cfg_.input.keyboard.keys.end()) return false;
        SDL_Scancode sc = SDL_GetScancodeFromName(it->second.c_str());
        return sc != SDL_SCANCODE_UNKNOWN && ks[sc];
    };
    if (gp.spin == "off") rx = ry = 0;
    float kx = (key("spin_right") ? 1.f : 0.f) - (key("spin_left") ? 1.f : 0.f);
    float ky = (key("spin_down") ? 1.f : 0.f) - (key("spin_up") ? 1.f : 0.f);
    float sx = std::clamp(rx + kx, -1.0f, 1.0f), sy = std::clamp(ry + ky, -1.0f, 1.0f);
    // spin: the stick drags a virtual finger from the centre; the core turns with the drag
    testRotY_ += sx * gp.spinSensitivity * dt * 3.0f;
    testRotX_ += sy * gp.spinSensitivity * dt * 3.0f;
    testRotY_ += 0.15f * dt;
    testZoom_ = std::clamp(testZoom_ + (rt - lt) * dt * 0.8f, 0.6f, 1.5f);
    testPx_ = std::clamp(testPx_ + lx * gp.pointerSpeed * dt * 0.6f, 0.0f, 1.0f);
    testPy_ = std::clamp(testPy_ + ly * gp.pointerSpeed * dt * 0.6f, 0.0f, 1.0f);
    Input& in = input();
    if (in.pointerDown && in.usingPointer && a.contains(in.px, in.py)) {
        testPx_ = (in.px - a.x) / a.w;
        testPy_ = (in.py - a.y) / a.h;
        touch = true;
    }
    if (key("touch")) touch = true;
    // draw
    auto& g = gfx();
    g.fill(a, Color(0, 0, 0, 200));
    g.frame(a, 1, Color(255, 255, 255, 50));
    g.pushClip(a);
    float cx = (float)a.cx(), cy = (float)a.cy(), r = a.h * 0.32f * testZoom_;
    theme().glow(cx, cy, r * 2.8f, pal::purple.fade(0.25f));
    wireCore(cx, cy, r, testRotX_, testRotY_, 0.95f);
    if (std::fabs(sx) > 0.01f || std::fabs(sy) > 0.01f) {   // the virtual swipe
        float L = a.h * 0.4f * gp.spinSensitivity;
        g.line(cx, cy, cx + sx * L, cy + sy * L, 2.0f, pal::rippleRed.fade(0.9f), Blend::Add);
        g.fillEllipse(cx + sx * L, cy + sy * L, 6, 6, pal::rippleRed, 20);
    }
    float px = a.x + testPx_ * a.w, py = a.y + testPy_ * a.h;
    g.ellipse(px, py, 14, 14, 1.6f, touch ? pal::focus : pal::text.fade(0.8f), 32);
    if (touch) g.fillEllipse(px, py, 6, 6, pal::focus, 20);
    g.popClip();
    char buf[96];
    snprintf(buf, sizeof buf, "spin %+.2f %+.2f   pointer %.2f %.2f   zoom %.2f", sx, sy, testPx_, testPy_, testZoom_);
    theme().text(buf, (float)a.x + 10, (float)a.bottom() - 26, Theme::kSmall, pal::textDim, Align::Left, (float)a.w - 20,
                 Role::Body);
}

void App::tabControls(Rect c) {
    UI& u = ui();
    auto& in = cfg_.input;
    auto& gp = in.gamepad;
    bool ch = false;
    // glyph override for the launcher's own prompts
    if (gp.glyphs == "xbox") input().forceDevice(Device::Xbox);
    else if (gp.glyphs == "playstation") input().forceDevice(Device::PlayStation);
    else if (gp.glyphs == "nintendo") input().forceDevice(Device::Nintendo);
    else input().clearForcedDevice();

    // ---- button / key capture (replaces the page while waiting, 5 s timeout)
    if (!captureAction_.empty()) {
        bool isKey = captureAction_.rfind("key:", 0) == 0;
        std::string action = captureAction_.substr(4);
        int left = std::max(0, (int)std::ceil(captureUntil_ - now_));
        theme().text(isKey ? "press a key for" : "press a controller button for", (float)c.x, (float)c.y + 110,
                     Theme::kLabel, pal::textSoft, Align::Center, (float)c.w);
        theme().text(action, (float)c.x, (float)c.y + 150, Theme::kTitle, pal::focus, Align::Center, (float)c.w);
        theme().text(std::to_string(left) + " s   ·   esc cancels", (float)c.x, (float)c.y + 210, Theme::kBody,
                     pal::textDim, Align::Center, (float)c.w, Role::Body);
        std::string got;
        bool armed = now_ > captureUntil_ - 4.85;   // ignore the press that opened the capture
        if (isKey) {
            for (SDL_Keycode k : input().keys) {
                if (k == SDLK_ESCAPE) {
                    captureAction_.clear();
                    theme().sndBack();
                    return;
                }
                if (armed) got = SDL_GetKeyName(k);
            }
            if (!got.empty()) in.keyboard.keys[action] = got;
        } else {
            if (input().key(SDLK_ESCAPE)) {
                captureAction_.clear();
                theme().sndBack();
                return;
            }
            if (armed)
                for (int b : input().padButtons)
                    if (const char* n = SDL_GetGamepadStringForButton((SDL_GamepadButton)b)) got = n;
            if (SDL_Gamepad* p = input().activePad()) {
                bool l = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) > 16000;
                bool r = SDL_GetGamepadAxis(p, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) > 16000;
                if (armed && l && !captureTrigL_) got = "lefttrigger";
                if (armed && r && !captureTrigR_) got = "righttrigger";
                captureTrigL_ = l;
                captureTrigR_ = r;
            }
            if (!got.empty()) gp.bindings[action] = got;
        }
        if (!got.empty()) {
            saveConfig();
            theme().sndConfirm();
            captureAction_.clear();
        } else if (now_ > captureUntil_) {
            captureAction_.clear();
            theme().sndBack();
        }
        return;
    }

    if (u.selector("c.page", {c.x, c.y, c.w, kRowH}, "page", {"sticks & feel", "controller buttons", "keyboard", "test area"},
                   ctlPage_, "Left / right switches the page."))
        u.resetScroll("controls");
    int barY;
    Rect body{c.x, c.y + kRowH + 10, c.w, c.h - kRowH - 10};
    Rect view = bottomBar(body, barY);
    auto startCapture = [&](const std::string& what) {
        captureAction_ = what;
        captureUntil_ = now_ + 5;
        captureTrigL_ = captureTrigR_ = true;   // a trigger already held does not count
    };

    if (ctlPage_ == 3) {
        u.textBlock({view.x, view.y, view.w, 50},
                    "Try the feel before playing: the right stick spins the core (as a swipe), the left stick moves the "
                    "finger, the touch button touches, the triggers zoom. The mouse works here too.",
                    Theme::kSmall + 1, pal::textSoft);
        Rect area{view.x + (view.w - 420) / 2, view.y + 52, 420, view.h - 52};
        if (u.area("c.testarea", area, "Test area: sticks and buttons act here. Back (b / esc) leaves it.") && u.back()) {
            u.focus("c.page");
            theme().sndBack();
        }
        controlsTest(area);
    } else {
        int off = u.beginScroll("controls", view);
        int y = view.y;
        auto row = [&]() { Rect r{view.x, y - off, view.w, kRowH}; y += kRowH + kRowGap; return r; };
        if (ctlPage_ == 0) {
            std::vector<std::string> devs{"automatic"}, guids{"auto"};
            for (SDL_Gamepad* p : input().pads()) {
                char buf[64];
                SDL_GUIDToString(SDL_GetJoystickGUIDForID(SDL_GetGamepadID(p)), buf, sizeof buf);
                devs.push_back(lowerAscii(SDL_GetGamepadName(p) ? SDL_GetGamepadName(p) : "?"));
                guids.push_back(buf);
            }
            int di = indexOf(guids, gp.guid);
            u.dynamicValues(true);
            if (u.selector("c.dev", row(), "controller", devs, di, "Player 1's controller: automatic = the last one used.")) {
                gp.guid = guids[di];
                ch = true;
            }
            u.dynamicValues(false);
            static const std::vector<std::string> glyphKeys{"auto", "xbox", "playstation", "nintendo"};
            int gi = indexOf(glyphKeys, gp.glyphs);
            if (u.selector("c.glyph", row(), "button symbols", {"automatic", "xbox", "playstation", "nintendo"}, gi,
                           "Which button names and symbols are shown.")) {
                gp.glyphs = glyphKeys[gi];
                ch = true;
            }
            int sp = gp.spin == "off" ? 1 : 0;
            if (u.selector("c.spin", row(), "spin", {"right stick", "off"}, sp,
                           "Right stick: hold to spin the core (speed follows the stick), flick for a fling like on the iPhone.")) {
                gp.spin = sp ? "off" : "right_stick";
                ch = true;
            }
            if (u.slider("c.spinsens", row(), "spin sensitivity", gp.spinSensitivity, 0.25f, 3.0f, 0.25f,
                         "How fast holding the stick spins the core, and how strong a flick is.", fmtX(gp.spinSensitivity))) ch = true;
            if (u.slider("c.ptr", row(), "pointer speed", gp.pointerSpeed, 0.25f, 3.0f, 0.25f,
                         "Speed of the finger cursor on the left stick.", fmtX(gp.pointerSpeed))) ch = true;
            if (u.slider("c.dzi", row(), "inner deadzone", gp.deadzoneInner, 0.0f, 0.5f, 0.05f,
                         "Stick movement ignored around the centre.", pct(gp.deadzoneInner))) ch = true;
            if (u.slider("c.dzo", row(), "outer deadzone", gp.deadzoneOuter, 0.5f, 1.0f, 0.05f,
                         "Where the stick counts as fully pushed.", pct(gp.deadzoneOuter))) ch = true;
            int ci = gp.curve == "quadratic" ? 1 : 0;
            if (u.selector("c.curve", row(), "response curve", {"linear", "quadratic"}, ci,
                           "Quadratic gives finer control near the centre.")) {
                gp.curve = ci ? "quadratic" : "linear";
                ch = true;
            }
            if (u.toggle("c.ix", row(), "invert x", gp.invertX, "Swaps left and right on the sticks.")) ch = true;
            if (u.toggle("c.iy", row(), "invert y", gp.invertY, "Swaps up and down on the sticks.")) ch = true;
            if (u.toggle("c.tilt", row(), "motion tilt", gp.motionTilt,
                         "Pads with a motion sensor (DualSense, DualShock 4, Switch Pro, Steam Deck) tilt the phone for real."))
                ch = true;
            u.setDisabled(!gp.motionTilt);
            if (u.slider("c.tiltsens", row(), "motion sensitivity", gp.motionSensitivity, 0.25f, 3.0f, 0.25f,
                         "How strongly tilting the controller turns the phone.", fmtX(gp.motionSensitivity))) ch = true;
            u.setDisabled(false);
            if (u.slider("c.rumble", row(), "rumble", gp.rumble, 0.0f, 1.0f, 0.1f,
                         "Enhancement (the iPhone never vibrated): a pulse on hits, misses and at the end.",
                         gp.rumble <= 0 ? std::string("off") : pct(gp.rumble))) ch = true;
            std::string pad = input().gamepadName();
            if (u.action("c.rtest", row(), "test rumble", pad.empty() ? "no controller" : "press to feel it",
                         "A short pulse at the chosen strength.")) {
                if (gp.rumble <= 0) toast("rumble is off");
                else if (pad.empty()) toast("no controller connected", 3, true);
                else input().rumble(gp.rumble, 350);
            }
            if (u.toggle("c.mouse", row(), "mouse as touch", in.mouseAsTouch, "The left mouse button touches the screen."))
                ch = true;
            if (u.slider("c.wheel", row(), "wheel zoom step", in.wheelPinchStep, 10, 80, 10,
                         "How far one mouse-wheel notch (or + / -) pinches.", std::to_string((int)in.wheelPinchStep))) ch = true;
        } else if (ctlPage_ == 1) {
            std::map<std::string, int> uses;
            std::vector<std::string> labels;
            for (auto& n : kPadNames) labels.push_back(padLabel(n, input().device));
            for (auto& [act, name] : kPadActions) {
                std::string b = gp.bindings[act];
                if (!b.empty()) uses[b]++;
                int bi = indexOf(kPadNames, b, (int)kPadNames.size() - 1);
                std::string id = "c.pad." + act;
                if (u.selector(id, row(), name, labels, bi, "Left / right picks a button; x (or enter) waits for a press.")) {
                    gp.bindings[act] = kPadNames[bi];
                    ch = true;
                }
                if (u.isFocused(id) && (input().hit(Act::X) || input().key(SDLK_RETURN))) startCapture("pad:" + act);
            }
            y += 8;
            for (auto& [b, n] : uses)
                if (n > 1) {
                    theme().text("conflict: " + padLabel(b, input().device) + " is used by more than one action", (float)view.x + 16,
                                 (float)(y - off), Theme::kBody, pal::warn, Align::Left, (float)view.w - 32, Role::Body);
                    y += 26;
                }
            y += u.textBlock({view.x + 16, y - off, view.w - 32, 60},
                             "The left stick moves the finger and the right stick spins; they are not remappable.",
                             Theme::kSmall + 1, pal::textDim);
        } else {
            std::map<std::string, int> uses;
            for (auto& [act, name] : kKeyActions) {
                std::string k = in.keyboard.keys[act];
                if (!k.empty()) uses[k]++;
                std::string id = "c.key." + act;
                if (u.action(id, row(), name, k.empty() ? "none" : lowerAscii(k), "Enter, then press the new key.")) startCapture("key:" + act);
            }
            y += 8;
            for (auto& [k, n] : uses)
                if (n > 1) {
                    theme().text("conflict: " + lowerAscii(k) + " is used by more than one action", (float)view.x + 16,
                                 (float)(y - off), Theme::kBody, pal::warn, Align::Left, (float)view.w - 32, Role::Body);
                    y += 26;
                }
        }
        u.endScroll(y - view.y);
    }
    if (ch) saveConfig();
    if (u.focused().empty()) u.focus("c.page");
    defaultsButton("c.defaults", {c.right() - 200, barY, 200, 40}, "input");
}

}  // namespace nl

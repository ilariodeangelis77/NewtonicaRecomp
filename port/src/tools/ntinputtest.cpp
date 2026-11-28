// ntinputtest: headless self-test of the controller / keyboard -> touch mapping (plat::input).
// Drives InputMapper with synthetic pad states and key presses, then checks the touches against
// what the game makes of them (its own fling formula from -[newtonica touchesEnded:withEvent:] and
// its tilt logic from -[newtonica setAcceleration:::]).
// Prints "ntinputtest P/N"; exit code 0 when all pass.
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "core/Config.h"
#include "game/mathlib.h"
#include "platform/InputMapper.h"

using namespace plat;
using namespace plat::input;

static int g_pass = 0, g_total = 0;
static void check(bool ok, const std::string& what) {
    g_total++;
    if (ok) g_pass++;
    else printf("FAIL: %s\n", what.c_str());
}
static bool approx(float a, float b, float eps = 1e-3f) { return std::fabs(a - b) <= eps; }
static const char* oname(Orient o) { return o == Orient::CCW ? "landscape" : o == Orient::Portrait ? "portrait" : "landscape_flipped"; }

// Platform.cpp's deviceFromLogical (window/logical point -> device point), copied as the reference
static void deviceFromLogical(Orient o, float wx, float wy, float& dx, float& dy) {
    switch (o) {
    case Orient::Portrait: dx = wx; dy = wy; break;
    case Orient::CW: dx = wy; dy = 480.0f - wx; break;
    default: dx = 320.0f - wy; dy = wx; break;
    }
}

// -[newtonica touchesEnded:withEvent:] fling: speed and spin sound (12 NW, 13 NE, 14 SE, 15 SW)
static int gameFlingSound(Orient o, float prevX, float prevY, float x, float y, float* speed) {
    const float H = 480.0f;
    float p0x = x, p0y = H - y, p1x = prevX, p1y = H - prevY;  // GL y
    float v[3] = {p1y - p0y, -(p1x - p0x), 0.0f};
    *speed = std::sqrt(v[0] * v[0] + v[1] * v[1]);
    if (*speed <= 0) return -1;
    float m[16];
    float rot = (float)((double)(int)o * 3.141592653589793 / 180.0);
    MTXRotRad(m, 'z', (float)((double)rot - 1.5707963267948966));
    float w[3];
    MTXMultVec(m, v, w);
    double a = (double)atan2f(w[0], w[1]) + 3.141592653589793;
    return a < 1.5707963267948966 ? 12 : a < 3.141592653589793 ? 13 : a < 4.71238898038469 ? 14 : 15;
}

// -[newtonica setAcceleration:::] orientation state machine
static int gameDir(int old, const float a[3]) {
    bool flat = a[2] < 0 ? a[2] < -0.95f : a[2] > 0.95f;
    if (flat) return old;
    float ang = -atan2f(a[1], a[0]);
    if (ang < 0) return old;
    double d = ang;
    if (old == 0) { if (d > 2.356194490192345) return 180; if (d > 1.0471975511965976) return 90; }
    else if (old == 90) { if (d > 2.356194490192345) return 180; if (d < 0.7853981633974483) return 0; }
    else if (old == 180) { if (d < 0.7853981633974483) return 0; if (d < 2.0943951023931953) return 90; }
    return old;
}

struct Rec {
    std::vector<TouchEvent> ev;
    void add(Output& o) { ev.insert(ev.end(), o.touches.begin(), o.touches.end()); }
};

static InputMapper makeMapper(const nt::InputCfg& cfg) {
    InputMapper m;
    m.configure(cfg);
    return m;
}

// Run a right-stick gesture: ramp out along (dx,dy) in `rampTicks`, hold `holdTicks`, release.
static Rec spinGesture(InputMapper& m, Orient o, float dx, float dy, int rampTicks, int holdTicks) {
    Rec r;
    PadState p;
    p.connected = true;
    for (int i = 1; i <= rampTicks + holdTicks; i++) {
        float k = std::min(1.0f, (float)i / rampTicks);
        p.rx = dx * k;
        p.ry = dy * k;
        Output out;
        m.update(p, o, kSpinTick, out);
        r.add(out);
    }
    p.rx = p.ry = 0;
    for (int i = 0; i < 2; i++) {
        Output out;
        m.update(p, o, kSpinTick, out);
        r.add(out);
    }
    return r;
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    nt::InputCfg cfg;  // defaults (config.json v2)
    const Orient orients[3] = {Orient::CCW, Orient::Portrait, Orient::CW};

    // ---- bindings
    {
        InputMapper m = makeMapper(cfg);
        check(m.binding(ActTouch).kind == Binding::Button && m.binding(ActTouch).code == SDL_GAMEPAD_BUTTON_SOUTH, "touch = a (south)");
        check(m.binding(ActZoomIn).kind == Binding::Axis && m.binding(ActZoomIn).code == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, "zoom_in = right trigger");
        check(m.binding(ActZoomOut).kind == Binding::Axis && m.binding(ActZoomOut).code == SDL_GAMEPAD_AXIS_LEFT_TRIGGER, "zoom_out = left trigger");
        check(m.binding(ActTiltLeft).code == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && m.binding(ActTiltRight).code == SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, "tilt = shoulders");
        check(m.binding(ActPause).code == SDL_GAMEPAD_BUTTON_START, "pause = start");
        Binding a = parseBinding("left_shoulder"), b = parseBinding("LeftShoulder"), c = parseBinding("right_trigger");
        check(a.kind == Binding::Button && a.code == SDL_GAMEPAD_BUTTON_LEFT_SHOULDER && b.code == a.code, "names: '_' and case ignored");
        check(c.kind == Binding::Axis && c.code == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, "right_trigger (plan spelling)");
        check(parseBinding("").kind == Binding::None && parseBinding("bogus").kind == Binding::None && parseBinding("leftx").kind == Binding::None, "empty / unknown / stick axis -> none");
        check(parseBinding("dpup").code == SDL_GAMEPAD_BUTTON_DPAD_UP && parseBinding("y").code == SDL_GAMEPAD_BUTTON_NORTH, "dpup, y");
        check(m.key(KeyTouch) == SDLK_SPACE && m.key(KeyTiltLeft) == SDLK_Q && m.key(KeyTiltRight) == SDLK_E, "keys: Space, Q, E");
        check(m.key(KeyZoomIn) == SDLK_EQUALS && m.key(KeyZoomOut) == SDLK_MINUS, "keys: = and -");
        check(m.key(KeySpinUp) == SDLK_UP && m.key(KeySpinDown) == SDLK_DOWN && m.key(KeySpinLeft) == SDLK_LEFT && m.key(KeySpinRight) == SDLK_RIGHT, "keys: arrows");
        nt::InputCfg c2 = cfg;
        c2.gamepad.bindings["touch"] = "x";
        c2.keyboard.keys["touch"] = "Return";
        InputMapper m2 = makeMapper(c2);
        check(m2.binding(ActTouch).code == SDL_GAMEPAD_BUTTON_WEST && m2.key(KeyTouch) == SDLK_RETURN, "remapped touch = x / Return");
    }

    // ---- deadzones and curve
    {
        check(shapeMagnitude(0.10f, 0.15f, 0.95f, false) == 0.0f && shapeMagnitude(0.15f, 0.15f, 0.95f, false) == 0.0f, "inside the inner deadzone -> 0");
        check(approx(shapeMagnitude(0.55f, 0.15f, 0.95f, false), 0.5f) && approx(shapeMagnitude(0.55f, 0.15f, 0.95f, true), 0.25f), "linear 0.5 / quadratic 0.25 at mid range");
        check(shapeMagnitude(0.95f, 0.15f, 0.95f, false) == 1.0f && shapeMagnitude(1.0f, 0.15f, 0.95f, false) == 1.0f, "outer deadzone -> 1");
        float ox, oy;
        shapeStick(0.3f, -0.4f, 0.15f, 0.95f, false, ox, oy);  // |v| = 0.5 -> 0.4375, same direction
        check(approx(std::sqrt(ox * ox + oy * oy), 0.4375f) && approx(ox / oy, 0.3f / -0.4f), "radial deadzone keeps the direction");
        InputMapper m = makeMapper(cfg);
        Rec r = spinGesture(m, Orient::CCW, 0.14f, 0.0f, 1, 10);
        check(r.ev.empty(), "stick inside the deadzone: no finger");
        nt::InputCfg c3 = cfg;
        c3.gamepad.deadzoneInner = 0.3f;
        InputMapper m3 = makeMapper(c3);
        r = spinGesture(m3, Orient::CCW, 0.25f, 0.0f, 1, 10);
        check(r.ev.empty(), "configured inner deadzone 0.3 respected");
    }

    // ---- right-stick spin: 4 diagonal flicks x 3 orientations
    {
        const float dirs[4][2] = {{0.7071f, -0.7071f}, {0.7071f, 0.7071f}, {-0.7071f, 0.7071f}, {-0.7071f, -0.7071f}};  // screen NE SE SW NW
        int sounds[3][4];
        std::vector<float> flingSpeeds;
        for (int oi = 0; oi < 3; oi++) {
            Orient o = orients[oi];
            for (int d = 0; d < 4; d++) {
                InputMapper m = makeMapper(cfg);
                Rec r = spinGesture(m, o, dirs[d][0], dirs[d][1], 2, 0);  // flick: out in 2 ticks, release
                std::string tag = std::string(oname(o)) + " dir " + std::to_string(d);
                bool shape = r.ev.size() >= 3 && r.ev.front().phase == 0 && r.ev.back().phase == 3;
                for (size_t i = 1; shape && i + 1 < r.ev.size(); i++) shape = r.ev[i].phase == 1;
                for (auto& e : r.ev) shape = shape && e.finger == kFingerSpin;
                check(shape, "spin " + tag + ": began / moved / ended on the spin finger");
                if (!shape) { sounds[oi][d] = -1; continue; }
                check(approx(r.ev.front().x, 160) && approx(r.ev.front().y, 240), "spin " + tag + ": starts at the centre");
                const TouchEvent& last = r.ev.back();
                const TouchEvent& prev = r.ev[r.ev.size() - 2];
                float ex, ey;  // expected device direction = the mouse path's mapping of the screen vector
                float ax, ay, bx, by;
                deviceFromLogical(o, 100, 100, ax, ay);
                deviceFromLogical(o, 100 + dirs[d][0], 100 + dirs[d][1], bx, by);
                ex = bx - ax;
                ey = by - ay;
                float mx = last.x - prev.x, my = last.y - prev.y;
                float ml = std::sqrt(mx * mx + my * my);
                check(ml > 1.0f && approx(mx / ml, ex, 0.01f) && approx(my / ml, ey, 0.01f),
                      "spin " + tag + ": release step points along the stick in device space");
                const TouchEvent& prev2 = r.ev[r.ev.size() - 3];
                float hx = prev.x - prev2.x, hy = prev.y - prev2.y;  // drag step at full deflection
                check(approx(std::sqrt(hx * hx + hy * hy), kSpinHoldSpeed, 0.5f), "spin " + tag + ": full deflection drags 20 pt per step");
                float speed;
                sounds[oi][d] = gameFlingSound(o, prev.x, prev.y, last.x, last.y, &speed);
                check(approx(speed, kFlickStep, 0.5f), "spin " + tag + ": a flick gives the game a fling of 8");
                flingSpeeds.push_back(speed);
            }
        }
        bool distinct = true, same = true;
        for (int d = 0; d < 4; d++)
            for (int e = d + 1; e < 4; e++) distinct = distinct && sounds[0][d] != sounds[0][e];
        for (int oi = 1; oi < 3; oi++)
            for (int d = 0; d < 4; d++) same = same && sounds[oi][d] == sounds[0][d];
        check(distinct, "4 flick directions -> 4 different spin sounds");
        check(same, "the same screen direction gives the same spin in every orientation");
        bool equal = !flingSpeeds.empty();
        for (float f : flingSpeeds) equal = equal && approx(f, flingSpeeds[0], 0.01f);
        check(equal, "up / down / left / right / diagonal flicks are equally strong in every orientation");
        printf("spin sounds (landscape) NE %d SE %d SW %d NW %d\n", sounds[0][0], sounds[0][1], sounds[0][2], sounds[0][3]);
    }

    // ---- spin details: holding drags continuously, release after a hold stops, stick rebound ignored
    {
        InputMapper m = makeMapper(cfg);
        Rec r = spinGesture(m, Orient::CCW, 1.0f, 0.0f, 2, 20);  // push, hold 20 ticks, release
        const TouchEvent& last = r.ev.back();
        const TouchEvent& prev = r.ev[r.ev.size() - 2];
        check(last.phase == 3 && approx(last.x, prev.x) && approx(last.y, prev.y), "held, then released: lifts in place (no fling, the core stops)");
        int moves = 0;
        for (auto& e : r.ev) moves += e.phase == 1;
        check(moves == 22, "holding the stick keeps dragging every step (continuous spin)");
        for (Orient o : orients) {
            float d[4];
            const float dirs[4][2] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};  // up right down left
            for (int k = 0; k < 4; k++) {
                InputMapper mk = makeMapper(cfg);
                Rec rk = spinGesture(mk, o, dirs[k][0], dirs[k][1], 1, 30);
                const TouchEvent& a = rk.ev.front();
                const TouchEvent& b = rk.ev.back();
                d[k] = std::sqrt((b.x - a.x) * (b.x - a.x) + (b.y - a.y) * (b.y - a.y));
            }
            check(approx(d[0], d[1], 0.5f) && approx(d[0], d[2], 0.5f) && approx(d[0], d[3], 0.5f) && d[0] > 500.0f,
                  std::string("hold ") + oname(o) + ": up/down drag as far as left/right (not clamped to the screen)");
        }
        InputMapper m2 = makeMapper(cfg);
        PadState p;
        p.connected = true;
        Output o1;
        p.rx = 1.0f;
        m2.update(p, Orient::Portrait, kSpinTick, o1);
        float x1 = m2.spinX();
        Output o2;
        p.rx = 0.5f;
        m2.update(p, Orient::Portrait, kSpinTick, o2);
        check(approx(x1 - 160, kSpinHoldSpeed) && approx(m2.spinX() - x1, kSpinHoldSpeed * (0.5f - 0.15f) / 0.8f, 0.2f),
              "half deflection drags about half as fast");
        Output o3;
        p.rx = 0;
        p.ry = 1.0f;  // swing round to "down"
        m2.update(p, Orient::Portrait, kSpinTick, o3);
        check(o3.touches.size() == 1 && approx(o3.touches[0].y - 240, kSpinHoldSpeed), "turning the stick changes the drag direction");
        nt::InputCfg c = cfg;
        c.gamepad.spinSensitivity = 0.5f;
        InputMapper m3 = makeMapper(c);
        Rec r3 = spinGesture(m3, Orient::Portrait, 1.0f, 0.0f, 1, 3);
        check(r3.ev.size() >= 2 && approx(r3.ev[1].x, 160 + kSpinHoldSpeed * 0.5f), "spinSensitivity 0.5 -> half speed");
        // flick right, the stick springs back to the left for a moment: no reverse gesture
        InputMapper m5 = makeMapper(cfg);
        Rec r5 = spinGesture(m5, Orient::Portrait, 1.0f, 0.0f, 2, 2);
        PadState q;
        q.connected = true;
        q.rx = -0.4f;
        Output o5;
        m5.update(q, Orient::Portrait, kSpinTick, o5);
        q.rx = 0;
        m5.update(q, Orient::Portrait, kSpinTick, o5);
        check(o5.touches.empty() && !m5.spinActive(), "stick rebound after a flick is ignored");
        for (int i = 0; i < kReboundTicks + 2; i++) m5.update(q, Orient::Portrait, kSpinTick, o5);
        q.rx = -1.0f;
        Output o6;
        m5.update(q, Orient::Portrait, kSpinTick, o6);
        check(!o6.touches.empty() && o6.touches[0].phase == 0, "a deliberate push the other way afterwards starts a new spin");
        nt::InputCfg c4 = cfg;
        c4.gamepad.spin = "off";
        InputMapper m4 = makeMapper(c4);
        check(spinGesture(m4, Orient::Portrait, 1.0f, 0.0f, 1, 3).ev.empty(), "spin off: right stick ignored");
    }

    // ---- one gesture at a time
    {
        InputMapper m = makeMapper(cfg);
        PadState p;
        p.connected = true;
        p.button[SDL_GAMEPAD_BUTTON_SOUTH] = true;  // pointer finger down
        Output o1;
        m.update(p, Orient::CCW, kSpinTick, o1);
        check(o1.touches.size() == 1 && o1.touches[0].phase == 0 && o1.touches[0].finger == kFingerPointer, "A: pointer finger down");
        p.rx = 1.0f;
        Output o2;
        m.update(p, Orient::CCW, kSpinTick, o2);
        check(o2.touches.empty() && !m.spinActive(), "right stick ignored while the pointer finger is down");
        InputMapper m2 = makeMapper(cfg);
        m2.setExternalBusy(true);  // mouse button held
        PadState q;
        q.connected = true;
        q.rx = 1.0f;
        q.button[SDL_GAMEPAD_BUTTON_SOUTH] = true;
        Output o3;
        m2.update(q, Orient::CCW, kSpinTick, o3);
        check(o3.touches.empty(), "no pad fingers while the mouse is down");
        InputMapper m3 = makeMapper(cfg);
        PadState s;
        s.connected = true;
        s.rx = 1.0f;
        Output o4;
        m3.update(s, Orient::CCW, kSpinTick, o4);
        s.button[SDL_GAMEPAD_BUTTON_SOUTH] = true;
        Output o5;
        m3.update(s, Orient::CCW, kSpinTick, o5);
        bool noPointer = true;
        for (auto& e : o5.touches) noPointer = noPointer && e.finger != kFingerPointer;
        check(m3.spinActive() && noPointer && kFingerSpin != kFingerPointer && kFingerSpin != kFingerPinch, "A ignored during a spin; finger ids distinct");
    }

    // ---- left-stick pointer
    {
        InputMapper m = makeMapper(cfg);
        PadState p;
        p.connected = true;
        p.lx = 1.0f;  // screen right for 0.5 s
        Output out;
        for (int i = 0; i < 30; i++) m.update(p, Orient::CCW, 1.0 / 60.0, out);
        // landscape (CCW): screen right = device +y
        check(approx(m.pointerX(), 160, 0.01f) && approx(m.pointerY(), 240 + kPointerSpeed * 0.5f, 0.5f), "pointer: 0.5 s full right = +135 pt (device +y in landscape)");
        nt::InputCfg c = cfg;
        c.gamepad.invertX = true;
        c.gamepad.pointerSpeed = 2.0f;
        InputMapper m2 = makeMapper(c);
        for (int i = 0; i < 15; i++) m2.update(p, Orient::Portrait, 1.0 / 60.0, out);
        check(approx(m2.pointerX(), 160 - kPointerSpeed * 0.5f, 0.5f), "pointer: invertX + speed 2");
        PadState q = p;
        q.lx = 0.1f;
        InputMapper m3 = makeMapper(cfg);
        for (int i = 0; i < 30; i++) m3.update(q, Orient::Portrait, 1.0 / 60.0, out);
        check(approx(m3.pointerX(), 160) && approx(m3.pointerY(), 240), "pointer: deadzone");
        // press, drag, release
        InputMapper m4 = makeMapper(cfg);
        PadState t;
        t.connected = true;
        t.button[SDL_GAMEPAD_BUTTON_SOUTH] = true;
        Rec r;
        Output a;
        m4.update(t, Orient::Portrait, 1.0 / 60.0, a);
        r.add(a);
        t.ly = 1.0f;
        Output b;
        m4.update(t, Orient::Portrait, 1.0 / 60.0, b);
        r.add(b);
        t.button[SDL_GAMEPAD_BUTTON_SOUTH] = false;
        t.ly = 0;
        Output c2;
        m4.update(t, Orient::Portrait, 1.0 / 60.0, c2);
        r.add(c2);
        check(r.ev.size() == 3 && r.ev[0].phase == 0 && r.ev[1].phase == 1 && r.ev[2].phase == 3 && r.ev[1].y > 240, "pointer: press, drag down, release");
    }

    // ---- triggers, shoulders, pause (edge triggered)
    {
        InputMapper m = makeMapper(cfg);
        PadState p;
        p.connected = true;
        p.rt = 0.6f;
        Output o1, o2, o3, o4;
        m.update(p, Orient::CCW, 0.01, o1);
        m.update(p, Orient::CCW, 0.01, o2);
        p.rt = 0.4f;  // still held (hysteresis)
        m.update(p, Orient::CCW, 0.01, o3);
        check(approx(o1.pinch, cfg.wheelPinchStep) && o2.pinch == 0 && o3.pinch == 0, "right trigger: one pinch-out step per press");
        p.rt = 0;
        p.lt = 1.0f;
        p.button[SDL_GAMEPAD_BUTTON_LEFT_SHOULDER] = true;
        p.button[SDL_GAMEPAD_BUTTON_START] = true;
        m.update(p, Orient::CCW, 0.01, o4);
        check(approx(o4.pinch, -cfg.wheelPinchStep) && o4.rotate == -1 && o4.pause, "left trigger = pinch in, LB = tilt left, start = pause");
    }

    // ---- keyboard
    {
        for (Orient o : orients) {
            InputMapper m = makeMapper(cfg);
            Output k;
            check(m.keyDown(SDLK_RIGHT, o, k) && k.touches.empty(), std::string("Right arrow mapped (") + oname(o) + ")");
            Rec r;
            for (int i = 0; i < 10; i++) {
                Output out;
                m.update(PadState(), o, kSpinTick, out);
                r.add(out);
            }
            bool shape = r.ev.size() == 7 && r.ev[0].phase == 0 && r.ev[6].phase == 3 && r.ev[0].finger == kFingerSpin;
            check(shape, std::string("Right arrow: a 5-step swipe from the centre (") + oname(o) + ")");
            if (shape) {
                float ax, ay, bx, by;
                deviceFromLogical(o, 100, 100, ax, ay);
                deviceFromLogical(o, 101, 100, bx, by);
                float mx = r.ev[6].x - r.ev[5].x, my = r.ev[6].y - r.ev[5].y;
                check(approx(mx, (bx - ax) * 10) && approx(my, (by - ay) * 10), std::string("Right arrow: swipes right on screen (") + oname(o) + ")");
            }
        }
        InputMapper m = makeMapper(cfg);
        Output a, b, c;
        m.keyDown(SDLK_SPACE, Orient::CCW, a);
        m.keyUp(SDLK_SPACE, Orient::CCW, b);
        m.keyDown(SDLK_E, Orient::CCW, c);
        check(a.touches.size() == 1 && a.touches[0].phase == 0 && b.touches.size() == 1 && b.touches[0].phase == 3 && c.rotate == 1,
              "Space = touch at the pointer, E = tilt right");
    }

    // ---- motion tilt
    {
        const float g = 9.80665f;
        auto pad = [g](float rollDeg, float out[3]) {  // pad rolled right-side-down by rollDeg
            float t = rollDeg * 3.14159265f / 180.0f;
            out[0] = -g * std::sin(t);
            out[1] = g * std::cos(t);
            out[2] = 0;
        };
        float s[3], ph[3];
        pad(0, s);
        padAccelToPhone(s, Orient::Portrait, 1.0f, ph);
        check(approx(ph[0], 0) && approx(ph[1], -1) && approx(ph[2], 0), "level pad, portrait neutral = iPhone upright (0,-1,0)");
        float flat[3] = {0, 0, g};  // pad standing on its grips, face towards the player
        padAccelToPhone(flat, Orient::CCW, 1.0f, ph);
        check(approx(ph[2], -1), "pad pitched 90 deg (|z| = 1g): like a phone lying flat, ignored by the game");
        int dir = 180;
        pad(0, s);
        padAccelToPhone(s, Orient::CCW, 1.0f, ph);
        dir = gameDir(dir, ph);
        check(dir == 180, "level pad keeps landscape (dir 180)");
        pad(60, s);
        padAccelToPhone(s, Orient::CCW, 1.0f, ph);
        dir = gameDir(dir, ph);
        check(dir == 90, "rolled 60 deg right -> portrait (dir 90)");
        pad(140, s);
        padAccelToPhone(s, Orient::CCW, 1.0f, ph);
        dir = gameDir(dir, ph);
        check(dir == 0, "rolled 140 deg right -> the other landscape (dir 0)");
        pad(0, s);
        padAccelToPhone(s, Orient::CCW, 1.0f, ph);
        dir = gameDir(dir, ph);
        check(dir == 180, "back to level -> landscape (dir 180)");
        pad(32, s);
        padAccelToPhone(s, Orient::CCW, 2.0f, ph);
        check(gameDir(180, ph) == 90, "motionSensitivity 2: 32 deg is enough for portrait");
    }

    printf("ntinputtest %d/%d\n", g_pass, g_total);
    return g_pass == g_total ? 0 : 1;
}

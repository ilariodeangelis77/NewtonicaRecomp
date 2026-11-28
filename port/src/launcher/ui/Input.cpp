#include "launcher/ui/Input.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "core/TestHooks.h"
#include "launcher/ui/Gfx.h"

namespace nui {

Input& input() {
    static Input i;
    return i;
}

void Input::beginFrame() {
    std::fill(std::begin(pressed), std::end(pressed), false);
    pointerMoved = pointerPressed = pointerReleased = false;
    wheel = 0;
    keys.clear();
    padButtons.clear();
    dropped.clear();
    focusLost = focusGained = false;
}

void Input::setDevice(SDL_Gamepad* p) {
    lastPad_ = p;
    usingPointer = false;
    if (forced_) return;
    switch (SDL_GetGamepadType(p)) {
        case SDL_GAMEPAD_TYPE_PS3:
        case SDL_GAMEPAD_TYPE_PS4:
        case SDL_GAMEPAD_TYPE_PS5: device = Device::PlayStation; break;
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_PRO:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_LEFT:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
        case SDL_GAMEPAD_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: device = Device::Nintendo; break;
        default: device = Device::Xbox; break;
    }
}

void Input::handle(const SDL_Event& e) {
    switch (e.type) {
        case SDL_EVENT_QUIT: quit = true; break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: focusLost = true; break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED: focusGained = true; break;
        case SDL_EVENT_DROP_FILE:
            if (e.drop.data) dropped = e.drop.data;
            break;
        case SDL_EVENT_GAMEPAD_ADDED: {
            if (SDL_Gamepad* p = SDL_OpenGamepad(e.gdevice.which)) pads_.push_back(p);
            break;
        }
        case SDL_EVENT_GAMEPAD_REMOVED: {
            for (size_t i = 0; i < pads_.size(); i++)
                if (SDL_GetGamepadID(pads_[i]) == e.gdevice.which) {
                    if (lastPad_ == pads_[i]) lastPad_ = nullptr;
                    SDL_CloseGamepad(pads_[i]);
                    pads_.erase(pads_.begin() + i);
                    break;
                }
            break;
        }
        case SDL_EVENT_KEY_DOWN: {
            if (!forced_) device = Device::Keyboard;
            usingPointer = false;
            keys.insert(e.key.key);
            switch (e.key.key) {
                case SDLK_UP: case SDLK_W: press(Act::Up); break;
                case SDLK_DOWN: case SDLK_S: press(Act::Down); break;
                case SDLK_LEFT: case SDLK_A: press(Act::Left); break;
                case SDLK_RIGHT: case SDLK_D: press(Act::Right); break;
                case SDLK_RETURN: case SDLK_KP_ENTER: case SDLK_SPACE: press(Act::Ok); break;
                case SDLK_ESCAPE: case SDLK_BACKSPACE: press(Act::Back); break;
                case SDLK_Q: case SDLK_PAGEUP: press(Act::TabPrev); break;
                case SDLK_E: case SDLK_PAGEDOWN: press(Act::TabNext); break;
                case SDLK_TAB: press((e.key.mod & SDL_KMOD_SHIFT) ? Act::Up : Act::Down); break;
                case SDLK_F5: press(Act::Start); break;
                case SDLK_R: press(Act::Y); break;
                case SDLK_X: press(Act::X); break;
                default: break;
            }
            break;
        }
        case SDL_EVENT_GAMEPAD_BUTTON_DOWN: {
            SDL_Gamepad* p = SDL_GetGamepadFromID(e.gbutton.which);
            if (p) setDevice(p);
            padButtons.push_back(e.gbutton.button);
            switch ((SDL_GamepadButton)e.gbutton.button) {
                case SDL_GAMEPAD_BUTTON_DPAD_UP: press(Act::Up); held_[0] = {true, 0}; break;
                case SDL_GAMEPAD_BUTTON_DPAD_DOWN: press(Act::Down); held_[1] = {true, 0}; break;
                case SDL_GAMEPAD_BUTTON_DPAD_LEFT: press(Act::Left); held_[2] = {true, 0}; break;
                case SDL_GAMEPAD_BUTTON_DPAD_RIGHT: press(Act::Right); held_[3] = {true, 0}; break;
                case SDL_GAMEPAD_BUTTON_SOUTH: press(Act::Ok); break;  // A / Cross / B (Nintendo, positional)
                case SDL_GAMEPAD_BUTTON_EAST: press(Act::Back); break;
                case SDL_GAMEPAD_BUTTON_WEST: press(Act::X); break;
                case SDL_GAMEPAD_BUTTON_NORTH: press(Act::Y); break;
                case SDL_GAMEPAD_BUTTON_LEFT_SHOULDER: press(Act::TabPrev); break;
                case SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER: press(Act::TabNext); break;
                case SDL_GAMEPAD_BUTTON_START: press(Act::Start); break;
                default: break;
            }
            break;
        }
        case SDL_EVENT_GAMEPAD_BUTTON_UP: {
            int b = e.gbutton.button;
            if (b >= SDL_GAMEPAD_BUTTON_DPAD_UP && b <= SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
                held_[b - SDL_GAMEPAD_BUTTON_DPAD_UP].down = false;
            break;
        }
        case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
            float v = e.gaxis.value / 32767.0f;
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTX) axisX_ = v;
            if (e.gaxis.axis == SDL_GAMEPAD_AXIS_LEFTY) axisY_ = v;
            if (std::fabs(v) > 0.5f)
                if (SDL_Gamepad* p = SDL_GetGamepadFromID(e.gaxis.which)) setDevice(p);
            break;
        }
        case SDL_EVENT_MOUSE_MOTION: {
            gfx().toCanvas(e.motion.x, e.motion.y, px, py);
            pointerMoved = true;
            usingPointer = true;
            break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
            if (e.button.button != SDL_BUTTON_LEFT) break;
            gfx().toCanvas(e.button.x, e.button.y, px, py);
            usingPointer = true;
            if (!forced_) device = Device::Keyboard;
            if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) { pointerDown = true; pointerPressed = true; }
            else { pointerDown = false; pointerReleased = true; }
            break;
        }
        case SDL_EVENT_MOUSE_WHEEL: wheel += e.wheel.y; usingPointer = true; break;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_MOTION: {
            int ww, wh;
            SDL_GetWindowSize(gfx().window(), &ww, &wh);
            gfx().toCanvas(e.tfinger.x * ww, e.tfinger.y * wh, px, py);
            usingPointer = true;
            pointerMoved = true;
            if (e.type == SDL_EVENT_FINGER_DOWN) { pointerDown = true; pointerPressed = true; }
            if (e.type == SDL_EVENT_FINGER_UP) { pointerDown = false; pointerReleased = true; }
            break;
        }
        default: break;
    }
}

namespace {
std::vector<std::pair<double, std::string>> parseScript(const char* s) {
    std::vector<std::pair<double, std::string>> out;
    if (!s) return out;
    std::string spec = s;
    size_t i = 0;
    while (i < spec.size()) {
        size_t j = spec.find(';', i);
        std::string item = spec.substr(i, j == std::string::npos ? std::string::npos : j - i);
        size_t c = item.find(':');
        if (c != std::string::npos) out.push_back({atof(item.substr(0, c).c_str()) / 1000.0, item.substr(c + 1)});
        if (j == std::string::npos) break;
        i = j + 1;
    }
    return out;
}

int padButtonFromName(const std::string& n) {
    static const struct { const char* n; SDL_GamepadButton b; } tbl[] = {
        {"a", SDL_GAMEPAD_BUTTON_SOUTH}, {"b", SDL_GAMEPAD_BUTTON_EAST}, {"x", SDL_GAMEPAD_BUTTON_WEST},
        {"y", SDL_GAMEPAD_BUTTON_NORTH}, {"lb", SDL_GAMEPAD_BUTTON_LEFT_SHOULDER},
        {"rb", SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER}, {"start", SDL_GAMEPAD_BUTTON_START},
        {"back", SDL_GAMEPAD_BUTTON_BACK}, {"guide", SDL_GAMEPAD_BUTTON_GUIDE},
        {"up", SDL_GAMEPAD_BUTTON_DPAD_UP}, {"down", SDL_GAMEPAD_BUTTON_DPAD_DOWN},
        {"left", SDL_GAMEPAD_BUTTON_DPAD_LEFT}, {"right", SDL_GAMEPAD_BUTTON_DPAD_RIGHT},
        {"ls", SDL_GAMEPAD_BUTTON_LEFT_STICK}, {"rs", SDL_GAMEPAD_BUTTON_RIGHT_STICK}};
    for (auto& t : tbl)
        if (n == t.n) return t.b;
    return -1;
}
}  // namespace

void Input::runPadStep(const std::string& w, double now) {
    if (!vpad_) {
        SDL_VirtualJoystickDesc d;
        SDL_INIT_INTERFACE(&d);
        d.type = SDL_JOYSTICK_TYPE_GAMEPAD;
        d.naxes = SDL_GAMEPAD_AXIS_COUNT;
        d.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
        d.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
        d.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
        d.name = "NUI test pad";
        SDL_JoystickID id = SDL_AttachVirtualJoystick(&d);
        if (id) vpad_ = SDL_OpenJoystick(id);
        if (!vpad_) {
            SDL_Log("nui: virtual pad: %s", SDL_GetError());
            return;
        }
        // the triggers rest at -1 on a raw joystick axis (= 0 on the gamepad axis)
        SDL_SetJoystickVirtualAxis(vpad_, SDL_GAMEPAD_AXIS_LEFT_TRIGGER, -32768);
        SDL_SetJoystickVirtualAxis(vpad_, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER, -32768);
    }
    size_t eq = w.find('=');
    if (eq != std::string::npos) {
        std::string ax = w.substr(0, eq);
        float v = std::clamp((float)atof(w.c_str() + eq + 1), -1.0f, 1.0f);
        int a = ax == "lx" ? SDL_GAMEPAD_AXIS_LEFTX : ax == "ly" ? SDL_GAMEPAD_AXIS_LEFTY
              : ax == "rx" ? SDL_GAMEPAD_AXIS_RIGHTX : ax == "ry" ? SDL_GAMEPAD_AXIS_RIGHTY
              : ax == "lt" ? SDL_GAMEPAD_AXIS_LEFT_TRIGGER : ax == "rt" ? SDL_GAMEPAD_AXIS_RIGHT_TRIGGER : -1;
        if (a < 0) return;
        Sint16 raw = (a == SDL_GAMEPAD_AXIS_LEFT_TRIGGER || a == SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)
                         ? (Sint16)std::lround(-32768 + v * 65535) : (Sint16)std::lround(v * 32767);
        SDL_SetJoystickVirtualAxis(vpad_, a, raw);
        return;
    }
    if (w.rfind("hold:", 0) == 0) {
        int b = padButtonFromName(w.substr(5));
        if (b >= 0) SDL_SetJoystickVirtualButton(vpad_, b, true);
    } else if (w.rfind("release:", 0) == 0) {
        int b = padButtonFromName(w.substr(8));
        if (b >= 0) SDL_SetJoystickVirtualButton(vpad_, b, false);
    } else {
        int b = padButtonFromName(w);
        if (b >= 0) {
            SDL_SetJoystickVirtualButton(vpad_, b, true);
            vpadRelease_.push_back({now + 0.08, b});
        }
    }
}

void Input::endFrame(double now) {
    // left stick as a d-pad with repeat; d-pad repeat
    const double first = 0.35, rep = 0.09;
    bool stick[4] = {axisY_ < -0.5f, axisY_ > 0.5f, axisX_ < -0.5f, axisX_ > 0.5f};
    static bool stickPrev[4] = {};
    static double stickNext[4] = {};
    for (int d = 0; d < 4; d++) {
        Act a = (Act)d;  // Up, Down, Left, Right share the order
        if (stick[d] && !stickPrev[d]) { press(a); stickNext[d] = now + first; }
        else if (stick[d] && now >= stickNext[d]) { press(a); stickNext[d] = now + rep; }
        stickPrev[d] = stick[d];
        if (held_[d].down) {
            if (held_[d].next == 0) held_[d].next = now + first;
            else if (now >= held_[d].next) { press(a); held_[d].next = now + rep; }
        }
    }
    // scripted input (tests)
    if (!scriptLoaded_) {
        scriptLoaded_ = true;
        for (auto& s : parseScript(nt::testEnv("NUI_KEYS"))) script_.push_back({s.first, s.second});
        for (auto& s : parseScript(nt::testEnv("NUI_PAD"))) padScript_.push_back({s.first, s.second});
    }
    if (start_ < 0) start_ = now;
    for (size_t i = 0; i < vpadRelease_.size();) {
        if (now >= vpadRelease_[i].first) {
            if (vpad_) SDL_SetJoystickVirtualButton(vpad_, vpadRelease_[i].second, false);
            vpadRelease_.erase(vpadRelease_.begin() + i);
        } else i++;
    }
    for (auto& st : padScript_) {
        if (st.done || now - start_ < st.t) continue;
        st.done = true;
        runPadStep(st.what, now);
    }
    for (auto& st : script_) {
        if (st.done || now - start_ < st.t) continue;
        st.done = true;
        const std::string& w = st.what;
        static const char* names[] = {"up", "down", "left", "right", "ok", "back", "lb", "rb", "start", "x", "y"};
        for (int a = 0; a < (int)Act::Count; a++)
            if (w == names[a]) { press((Act)a); usingPointer = false; }
        if (w.rfind("tap:", 0) == 0 || w.rfind("move:", 0) == 0) {
            bool tap = w[0] == 't';
            float x = 0, y = 0;
            sscanf(w.c_str() + (tap ? 4 : 5), "%f:%f", &x, &y);
            px = x;
            py = y;
            pointerMoved = true;
            if (tap) pointerPressed = pointerReleased = true;
            usingPointer = true;
        } else if (w.rfind("wheel:", 0) == 0) {
            wheel += (float)atof(w.c_str() + 6);
            usingPointer = true;
        } else if (w.rfind("key:", 0) == 0) {
            keys.insert(SDL_GetKeyFromName(w.c_str() + 4));
        } else if (w.rfind("drop:", 0) == 0) {
            dropped = w.substr(5);
        } else if (w.rfind("device:", 0) == 0) {
            std::string k = w.substr(7);
            device = k == "ps" ? Device::PlayStation : k == "nintendo" ? Device::Nintendo
                   : k == "xbox" ? Device::Xbox : Device::Keyboard;
            usingPointer = false;
        }
    }
}

void Input::rumble(float strength, int ms) {
    SDL_Gamepad* p = activePad();
    if (!p) return;
    Uint16 v = (Uint16)(std::clamp(strength, 0.0f, 1.0f) * 65535);
    SDL_RumbleGamepad(p, v, v, (Uint32)ms);
}

std::string Input::gamepadName() const {
    SDL_Gamepad* p = activePad();
    if (!p) return "";
    const char* n = SDL_GetGamepadName(p);
    return n ? n : "gamepad";
}

void Input::shutdown() {
    for (auto* p : pads_) SDL_CloseGamepad(p);
    pads_.clear();
    lastPad_ = nullptr;
    if (vpad_) {
        SDL_JoystickID id = SDL_GetJoystickID(vpad_);
        SDL_CloseJoystick(vpad_);
        SDL_DetachVirtualJoystick(id);
        vpad_ = nullptr;
    }
}

}  // namespace nui

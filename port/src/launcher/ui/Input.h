// NewtUI input (ported from ZigUI): keyboard, SDL3 gamepads, mouse and touch merged into navigation
// actions. LAUNCHER_PLAN.md §6.
// Test hooks (nt::testEnv, compiled out of release builds):
//   NUI_KEYS="ms:item;ms:item;..."   items: up down left right ok back lb rb start x y |
//            tap:X:Y (logical coords) | move:X:Y | wheel:N | key:<SDL key name> | drop:<path> |
//            device:keyboard|xbox|ps|nintendo
//   NUI_PAD="ms:item;..."            a real SDL virtual gamepad: a b x y lb rb start back guide
//            up down left right ls rs (press+release) | hold:<button> | release:<button> |
//            lx=V ly=V rx=V ry=V lt=V rt=V (axis value -1..1). The pad is attached at its first step and
//            needs a few frames to be opened: start the script with a dummy step (e.g. "100:lx=0").
#pragma once
#include <SDL3/SDL.h>

#include <set>
#include <string>
#include <vector>

namespace nui {

enum class Act { Up, Down, Left, Right, Ok, Back, TabPrev, TabNext, Start, X, Y, Count };
enum class Device { Keyboard, Xbox, PlayStation, Nintendo };

struct Input {
    bool pressed[(int)Act::Count] = {};
    // pointer (logical canvas coordinates)
    float px = -1, py = -1;
    bool pointerMoved = false, pointerDown = false, pointerPressed = false, pointerReleased = false;
    float wheel = 0;
    std::set<SDL_Keycode> keys;   // keys pressed this frame
    std::vector<int> padButtons;  // gamepad buttons pressed this frame (SDL_GamepadButton)
    std::string dropped;          // a file/folder dropped on the window this frame
    Device device = Device::Keyboard;
    bool usingPointer = false;    // last interaction was mouse/touch
    bool quit = false;
    bool focusLost = false, focusGained = false;

    bool hit(Act a) const { return pressed[(int)a]; }
    bool key(SDL_Keycode k) const { return keys.count(k) != 0; }
    bool anyKeyOrButton() const { return !keys.empty() || !padButtons.empty(); }

    void beginFrame();
    void handle(const SDL_Event& e);
    void endFrame(double now);
    void rumble(float strength, int ms);
    std::string gamepadName() const;
    SDL_Gamepad* activePad() const { return lastPad_ ? lastPad_ : (pads_.empty() ? nullptr : pads_.front()); }
    const std::vector<SDL_Gamepad*>& pads() const { return pads_; }
    void forceDevice(Device d) { device = d; forced_ = true; }
    void clearForcedDevice() { forced_ = false; }
    void shutdown();

private:
    struct Held { bool down = false; double next = 0; };
    Held held_[4];
    float axisX_ = 0, axisY_ = 0;
    std::vector<SDL_Gamepad*> pads_;
    SDL_Gamepad* lastPad_ = nullptr;
    bool forced_ = false;
    struct Step { double t; std::string what; bool done = false; };
    std::vector<Step> script_, padScript_;
    bool scriptLoaded_ = false;
    double start_ = -1;
    SDL_Joystick* vpad_ = nullptr;
    std::vector<std::pair<double, int>> vpadRelease_;
    void press(Act a) { pressed[(int)a] = true; }
    void setDevice(SDL_Gamepad* p);
    void runPadStep(const std::string& w, double now);
};

Input& input();

}  // namespace nui

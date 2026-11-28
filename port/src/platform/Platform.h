// SDL3 + OpenGL platform layer: plays the role of UIApplication + EAGLView + UIAccelerometer.
#pragma once
#include <SDL3/SDL.h>

#include <string>
#include <utility>
#include <vector>

#include "core/Config.h"
#include "platform/InputMapper.h"  // Orient, TouchEvent

namespace plat {

bool init(const nt::Config& cfg);
void shutdown();

// ---- rendering (EAGL framebuffer replacement)
void bindGameFramebuffer();      // before -[newtonica draw] (glBindFramebufferOES in drawView)
void present(int gameDir);       // presentRenderbuffer: rotate/scale the 320x480 frame into the window
bool readFrame(std::vector<uint8_t>& rgba, int& w, int& h, bool nativeSize);  // portrait, top row first
bool saveFramePNG(const std::string& file, bool nativeSize);
// The whole window as presented (letterbox, borders, overlays), top row first.
bool saveWindowPNG(const std::string& file);
void setDisplayOrientation(Orient o);  // window aspect + input mapping
Orient displayOrientation();
void toggleFullscreen();               // F11 / Alt+Enter: windowed <-> borderless (or the configured exclusive mode)
// Developer overlay (enhancements.showTouches): device points of the touches the game currently sees.
void setTouchOverlay(const std::vector<std::pair<float, float>>& pts);

// ---- input -> iOS touches (device points, portrait 320x480, origin top-left)
// Pump SDL events; returns false on quit. Touch events since the last call are appended to `out`.
bool pumpEvents(std::vector<TouchEvent>& out);
bool windowFocused();
// Hotkey state consumed by the main loop
struct Hotkeys {
    int rotate = 0;          // -1 / +1 requested orientation change
    bool screenshot = false;
    bool toggleOverlay = false;
    bool pause = false;      // gamepad/keyboard "pause" binding
};
Hotkeys takeHotkeys();
void drawOverlay(bool show, const char* text);

// Motion tilt: the controller's accelerometer as an iPhone UIAcceleration (g units, low-pass
// filtered). False when motion tilt is off or no controller with an accelerometer is in use.
bool motionAccel(double& x, double& y, double& z);
// Rumble (enhancement): strengths 0..1 (scaled by input.gamepad.rumble; no-op when that is 0).
void rumble(float low, float high, int ms);

void useGamepad(SDL_JoystickID id);  // test hook: make this the active controller

double nowSeconds();
void sleepUntil(double t);
SDL_Window* window();

}  // namespace plat

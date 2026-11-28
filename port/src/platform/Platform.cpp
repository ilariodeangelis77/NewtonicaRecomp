// SDL3 window + desktop OpenGL 2.1 compatibility context (GLES 1.1 fixed function, 1:1).
// The game renders into an off-screen framebuffer the size of the iPhone backing store
// (320x480 points; x renderScale in HD mode, optionally multisampled). present() draws that frame
// into the window rotated like the physical phone, letterboxed (black, a starfield or a blurred
// copy of the frame around it), plus the optional pad cursor / touch / FPS overlays.
#define GLES1_NO_WRAP
#include "platform/Platform.h"

#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/FileIO.h"
#include "ios/ios.h"
#include "stb_image_write.h"

// ---- GL 3.0 framebuffer entry points (loaded at runtime)
#ifndef APIENTRYP
#define APIENTRYP APIENTRY*
#endif
typedef void(APIENTRYP PFN_GenFramebuffers)(GLsizei, GLuint*);
typedef void(APIENTRYP PFN_DeleteFramebuffers)(GLsizei, const GLuint*);
typedef void(APIENTRYP PFN_BindFramebuffer)(GLenum, GLuint);
typedef void(APIENTRYP PFN_FramebufferTexture2D)(GLenum, GLenum, GLenum, GLuint, GLint);
typedef void(APIENTRYP PFN_FramebufferRenderbuffer)(GLenum, GLenum, GLenum, GLuint);
typedef void(APIENTRYP PFN_GenRenderbuffers)(GLsizei, GLuint*);
typedef void(APIENTRYP PFN_DeleteRenderbuffers)(GLsizei, const GLuint*);
typedef void(APIENTRYP PFN_BindRenderbuffer)(GLenum, GLuint);
typedef void(APIENTRYP PFN_RenderbufferStorageMultisample)(GLenum, GLsizei, GLenum, GLsizei, GLsizei);
typedef void(APIENTRYP PFN_BlitFramebuffer)(GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLint, GLbitfield, GLenum);
typedef GLenum(APIENTRYP PFN_CheckFramebufferStatus)(GLenum);
static PFN_GenFramebuffers pGenFramebuffers;
static PFN_DeleteFramebuffers pDeleteFramebuffers;
static PFN_BindFramebuffer pBindFramebuffer;
static PFN_FramebufferTexture2D pFramebufferTexture2D;
static PFN_FramebufferRenderbuffer pFramebufferRenderbuffer;
static PFN_GenRenderbuffers pGenRenderbuffers;
static PFN_DeleteRenderbuffers pDeleteRenderbuffers;
static PFN_BindRenderbuffer pBindRenderbuffer;
static PFN_RenderbufferStorageMultisample pRenderbufferStorageMultisample;
static PFN_BlitFramebuffer pBlitFramebuffer;
static PFN_CheckFramebufferStatus pCheckFramebufferStatus;
#define NT_FRAMEBUFFER 0x8D40
#define NT_READ_FRAMEBUFFER 0x8CA8
#define NT_DRAW_FRAMEBUFFER 0x8CA9
#define NT_RENDERBUFFER 0x8D41
#define NT_COLOR_ATTACHMENT0 0x8CE0
#define NT_DEPTH_ATTACHMENT 0x8D00
#define NT_DEPTH_COMPONENT24 0x81A6
#define NT_RGBA8 0x8058
#define NT_FRAMEBUFFER_COMPLETE 0x8CD5

namespace plat {
static const int kW = 320, kH = 480;  // backing store in points (portrait)

static nt::Config g_cfg;
static SDL_Window* g_win = nullptr;
static SDL_GLContext g_gl = nullptr;
static int g_scale = 1, g_msaa = 0;
static GLuint g_fbo = 0, g_colorRb = 0, g_depthRb = 0;  // render target (multisampled if msaa)
static GLuint g_resolveFbo = 0, g_resolveTex = 0;        // single-sample copy (present / copyTex)
static GLuint g_blurFbo[2] = {0, 0}, g_blurTex[2] = {0, 0};  // "blur" borders: 80x120, 20x30
static Orient g_orient = Orient::CCW;
static bool g_focused = true;
static Hotkeys g_hot;
static SDL_Gamepad* g_pad = nullptr;
static input::InputMapper g_map;
static std::vector<std::pair<float, float>> g_touchOverlay;

SDL_Window* window() { return g_win; }
double nowSeconds() { return (double)SDL_GetPerformanceCounter() / (double)SDL_GetPerformanceFrequency(); }
void sleepUntil(double t) {
    for (;;) {
        double d = t - nowSeconds();
        if (d <= 0) return;
        if (d > 0.002) SDL_DelayNS((Uint64)((d - 0.0015) * 1e9));
        else SDL_DelayNS(100000);
    }
}

template <class T> static void load(T& fn, const char* name) {
    fn = (T)SDL_GL_GetProcAddress(name);
    if (!fn) {
        std::string ext = std::string(name) + "EXT";
        fn = (T)SDL_GL_GetProcAddress(ext.c_str());
    }
}

static void logicalWindowSize(int& w, int& h) {
    if (g_orient == Orient::Portrait) { w = kW; h = kH; }
    else { w = kH; h = kW; }
}

static int autoScale() {
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(g_win, &ww, &wh);
    int lw, lh;
    logicalWindowSize(lw, lh);
    int s = (int)std::ceil(std::min((double)ww / lw, (double)wh / lh));
    return std::clamp(s, 1, 8);
}

static void destroyTargets() {
    if (g_fbo) pDeleteFramebuffers(1, &g_fbo);
    if (g_resolveFbo) pDeleteFramebuffers(1, &g_resolveFbo);
    if (g_colorRb) pDeleteRenderbuffers(1, &g_colorRb);
    if (g_depthRb) pDeleteRenderbuffers(1, &g_depthRb);
    if (g_resolveTex) glDeleteTextures(1, &g_resolveTex);
    for (int i = 0; i < 2; i++) {
        if (g_blurFbo[i]) pDeleteFramebuffers(1, &g_blurFbo[i]);
        if (g_blurTex[i]) glDeleteTextures(1, &g_blurTex[i]);
        g_blurFbo[i] = g_blurTex[i] = 0;
    }
    g_fbo = g_resolveFbo = g_colorRb = g_depthRb = g_resolveTex = 0;
}

static GLuint makeTexture(int w, int h) {
    GLint saveTex = 0;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &saveTex);
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, NT_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glBindTexture(GL_TEXTURE_2D, saveTex);
    return t;
}

static bool createTargets() {
    destroyTargets();
    int w = kW * g_scale, h = kH * g_scale;
    g_resolveTex = makeTexture(w, h);
    pGenFramebuffers(1, &g_resolveFbo);
    pBindFramebuffer(NT_FRAMEBUFFER, g_resolveFbo);
    pFramebufferTexture2D(NT_FRAMEBUFFER, NT_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_resolveTex, 0);
    if (g_cfg.display.borders == "blur") {
        const int bw[2] = {80, 20}, bh[2] = {120, 30};
        for (int i = 0; i < 2; i++) {
            g_blurTex[i] = makeTexture(bw[i], bh[i]);
            pGenFramebuffers(1, &g_blurFbo[i]);
            pBindFramebuffer(NT_FRAMEBUFFER, g_blurFbo[i]);
            pFramebufferTexture2D(NT_FRAMEBUFFER, NT_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_blurTex[i], 0);
        }
    }

    pGenFramebuffers(1, &g_fbo);
    pBindFramebuffer(NT_FRAMEBUFFER, g_fbo);
    pGenRenderbuffers(1, &g_colorRb);
    pBindRenderbuffer(NT_RENDERBUFFER, g_colorRb);
    pRenderbufferStorageMultisample(NT_RENDERBUFFER, g_msaa, NT_RGBA8, w, h);
    pFramebufferRenderbuffer(NT_FRAMEBUFFER, NT_COLOR_ATTACHMENT0, NT_RENDERBUFFER, g_colorRb);
    pGenRenderbuffers(1, &g_depthRb);
    pBindRenderbuffer(NT_RENDERBUFFER, g_depthRb);
    pRenderbufferStorageMultisample(NT_RENDERBUFFER, g_msaa, NT_DEPTH_COMPONENT24, w, h);
    pFramebufferRenderbuffer(NT_FRAMEBUFFER, NT_DEPTH_ATTACHMENT, NT_RENDERBUFFER, g_depthRb);
    GLenum st = pCheckFramebufferStatus(NT_FRAMEBUFFER);
    if (st != NT_FRAMEBUFFER_COMPLETE) {
        SDL_Log("platform: framebuffer incomplete 0x%x (scale %d, msaa %d)", st, g_scale, g_msaa);
        return false;
    }
    SDL_Log("platform: render target %dx%d (scale %d, msaa %d)", w, h, g_scale, g_msaa);
    return true;
}

static void resolve() {
    pBindFramebuffer(NT_READ_FRAMEBUFFER, g_fbo);
    pBindFramebuffer(NT_DRAW_FRAMEBUFFER, g_resolveFbo);
    int w = kW * g_scale, h = kH * g_scale;
    pBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
}

// ---------------------------------------------------------------- window / display mode
static SDL_DisplayID findDisplay(const std::string& name) {
    SDL_DisplayID found = 0;
    if (!name.empty()) {
        int n = 0;
        SDL_DisplayID* ids = SDL_GetDisplays(&n);
        for (int i = 0; ids && i < n; i++) {
            const char* dn = SDL_GetDisplayName(ids[i]);
            if (dn && name == dn) { found = ids[i]; break; }
        }
        SDL_free(ids);
        if (!found) {
            SDL_Log("platform: display \"%s\" not found, using the primary display", name.c_str());
            SDL_DisplayID* all = SDL_GetDisplays(&n);
            for (int i = 0; all && i < n; i++) SDL_Log("platform:   display %d: \"%s\"", i, SDL_GetDisplayName(all[i]));
            SDL_free(all);
        }
    }
    return found ? found : SDL_GetPrimaryDisplay();
}

// exclusive fullscreen: "desktop" or "WxH" / "WxH@Hz" on the window's display
static bool exclusiveMode(SDL_DisplayID d, SDL_DisplayMode& mode) {
    const std::string& r = g_cfg.display.fullscreenResolution;
    int w = 0, h = 0;
    float hz = 0;
    if (r != "desktop" && sscanf(r.c_str(), "%dx%d@%f", &w, &h, &hz) >= 2 && w > 0 && h > 0) {
        if (SDL_GetClosestFullscreenDisplayMode(d, w, h, hz, false, &mode)) return true;
        SDL_Log("platform: no display mode close to %s (%s), using the desktop mode", r.c_str(), SDL_GetError());
    }
    const SDL_DisplayMode* dm = SDL_GetDesktopDisplayMode(d);
    if (!dm) return false;
    mode = *dm;
    return true;
}

static void setFullscreen(bool on) {
    if (!on) {
        SDL_SetWindowFullscreen(g_win, false);
    } else {
        SDL_DisplayMode mode;
        SDL_DisplayID d = SDL_GetDisplayForWindow(g_win);
        if (g_cfg.display.mode == "exclusive" && exclusiveMode(d, mode)) {
            if (!SDL_SetWindowFullscreenMode(g_win, &mode)) SDL_Log("platform: SDL_SetWindowFullscreenMode: %s", SDL_GetError());
            else SDL_Log("platform: exclusive fullscreen %dx%d@%.0f", mode.w, mode.h, mode.refresh_rate);
        } else {
            SDL_SetWindowFullscreenMode(g_win, nullptr);  // borderless desktop
        }
        SDL_SetWindowFullscreen(g_win, true);
    }
    SDL_SyncWindow(g_win);
}

// ---------------------------------------------------------------- gamepad
static void openPad(SDL_JoystickID id) {
    if (g_pad || !g_cfg.input.gamepad.enabled) return;
    const std::string& want = g_cfg.input.gamepad.guid;
    if (want != "auto" && !want.empty()) {
        char buf[64];
        SDL_GUIDToString(SDL_GetGamepadGUIDForID(id), buf, sizeof buf);
        if (want != buf) return;
    }
    g_pad = SDL_OpenGamepad(id);
    if (!g_pad) return;
    SDL_Log("platform: controller \"%s\"", SDL_GetGamepadName(g_pad) ? SDL_GetGamepadName(g_pad) : "?");
    if (g_cfg.input.gamepad.motionTilt) {
        if (SDL_GamepadHasSensor(g_pad, SDL_SENSOR_ACCEL) && SDL_SetGamepadSensorEnabled(g_pad, SDL_SENSOR_ACCEL, true))
            SDL_Log("platform: motion tilt on (controller accelerometer)");
        else
            SDL_Log("platform: motion tilt requested, but the controller has no accelerometer");
    }
}

// Test hook: make this joystick the active controller (replaces a real pad).
void useGamepad(SDL_JoystickID id) {
    if (g_pad) SDL_CloseGamepad(g_pad);
    g_pad = nullptr;
    openPad(id);
}

bool init(const nt::Config& cfg) {
    g_cfg = cfg;
    g_map.configure(cfg.input);
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        SDL_Log("SDL_Init: %s", SDL_GetError());
        return false;
    }
    g_orient = cfg.game.orientation == "portrait" ? Orient::Portrait
             : cfg.game.orientation == "landscape_flipped" ? Orient::CW : Orient::CCW;
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 0);
    int lw, lh;
    logicalWindowSize(lw, lh);
    int s = std::max(1, cfg.display.windowScale);
    int winW = lw * s, winH = lh * s;
    if (cfg.display.customWidth > 0 && cfg.display.customHeight > 0) {
        winW = cfg.display.customWidth;
        winH = cfg.display.customHeight;
    }
    SDL_DisplayID disp = findDisplay(cfg.display.monitor);
    SDL_Rect usable;
    if (SDL_GetDisplayUsableBounds(disp, &usable) && cfg.display.mode == "windowed") {
        // keep the window on the screen (title bar included)
        float k = std::min(1.0f, std::min((float)(usable.w - 16) / winW, (float)(usable.h - 48) / winH));
        if (k < 1.0f) { winW = (int)(winW * k); winH = (int)(winH * k); }
    }
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY | SDL_WINDOW_HIDDEN;
    g_win = SDL_CreateWindow("Newtonica", winW, winH, flags);
    if (!g_win) {
        SDL_Log("SDL_CreateWindow: %s", SDL_GetError());
        return false;
    }
    SDL_SetWindowPosition(g_win, SDL_WINDOWPOS_CENTERED_DISPLAY(disp), SDL_WINDOWPOS_CENTERED_DISPLAY(disp));
    SDL_SetWindowMinimumSize(g_win, lw / 2, lh / 2);
    if (cfg.display.mode != "windowed") setFullscreen(true);
    SDL_ShowWindow(g_win);
    SDL_SyncWindow(g_win);
    {
        int wx = 0, wy = 0, ww = 0, wh = 0;
        SDL_GetWindowPosition(g_win, &wx, &wy);
        SDL_GetWindowSize(g_win, &ww, &wh);
        const char* dn = SDL_GetDisplayName(SDL_GetDisplayForWindow(g_win));
        SDL_Log("platform: %s window %dx%d at %d,%d on display \"%s\"", cfg.display.mode.c_str(), ww, wh, wx, wy, dn ? dn : "?");
    }
    g_gl = SDL_GL_CreateContext(g_win);
    if (!g_gl) {
        SDL_Log("SDL_GL_CreateContext: %s", SDL_GetError());
        return false;
    }
    SDL_GL_MakeCurrent(g_win, g_gl);
    SDL_GL_SetSwapInterval(cfg.display.vsync ? 1 : 0);
    SDL_Log("platform: OpenGL %s / %s", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER));
    load(pGenFramebuffers, "glGenFramebuffers");
    load(pDeleteFramebuffers, "glDeleteFramebuffers");
    load(pBindFramebuffer, "glBindFramebuffer");
    load(pFramebufferTexture2D, "glFramebufferTexture2D");
    load(pFramebufferRenderbuffer, "glFramebufferRenderbuffer");
    load(pGenRenderbuffers, "glGenRenderbuffers");
    load(pDeleteRenderbuffers, "glDeleteRenderbuffers");
    load(pBindRenderbuffer, "glBindRenderbuffer");
    load(pRenderbufferStorageMultisample, "glRenderbufferStorageMultisample");
    load(pBlitFramebuffer, "glBlitFramebuffer");
    load(pCheckFramebufferStatus, "glCheckFramebufferStatus");
    if (!pGenFramebuffers || !pBlitFramebuffer || !pRenderbufferStorageMultisample) {
        SDL_Log("platform: the OpenGL driver lacks framebuffer objects (GL 3.0 / ARB_framebuffer_object)");
        return false;
    }
    bool hd = cfg.display.render != "original";
    g_scale = hd ? (cfg.display.renderScale > 0 ? cfg.display.renderScale : autoScale()) : 1;
    g_msaa = hd ? std::clamp(cfg.display.msaa, 0, 16) : 0;
    GLint maxSamples = 0;
    glGetIntegerv(0x8D57 /*GL_MAX_SAMPLES*/, &maxSamples);
    g_msaa = std::min(g_msaa, (int)maxSamples);
    if (!createTargets()) {
        g_msaa = 0;
        if (!createTargets()) return false;
    }
    pBindFramebuffer(NT_FRAMEBUFFER, g_fbo);
    {  // pick up an already-connected controller
        int n = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&n);
        for (int i = 0; ids && i < n && !g_pad; i++) openPad(ids[i]);
        SDL_free(ids);
    }
    return true;
}

void shutdown() {
    if (g_pad) SDL_CloseGamepad(g_pad);
    g_pad = nullptr;
    destroyTargets();
    if (g_gl) SDL_GL_DestroyContext(g_gl);
    if (g_win) SDL_DestroyWindow(g_win);
    g_gl = nullptr;
    g_win = nullptr;
    SDL_Quit();
}

void bindGameFramebuffer() { pBindFramebuffer(NT_FRAMEBUFFER, g_fbo); }

// device point (portrait, top-left origin) for a point in the logical window (rotated)
static void deviceFromLogical(float wx, float wy, float& dx, float& dy) {
    dx = wx; dy = wy;
    switch (g_orient) {
    case Orient::Portrait: dx = wx; dy = wy; break;
    case Orient::CW: dx = wy; dy = (float)kH - wx; break;    // phone turned clockwise (right edge down)
    case Orient::CCW: dx = (float)kW - wy; dy = wx; break;   // phone turned counter-clockwise (left edge down)
    }
}
static void logicalFromDevice(float dx, float dy, float& wx, float& wy) {
    switch (g_orient) {
    case Orient::Portrait: wx = dx; wy = dy; break;
    case Orient::CW: wx = (float)kH - dy; wy = dx; break;
    default: wx = dy; wy = (float)kW - dx; break;
    }
}

struct Viewrect { float x, y, w, h; };
static Viewrect contentRect() {
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(g_win, &ww, &wh);
    int lw, lh;
    logicalWindowSize(lw, lh);
    double s = std::min((double)ww / lw, (double)wh / lh);
    if (g_cfg.display.render == "original" && g_cfg.display.integerScaling && s >= 1) s = std::floor(s);
    float w = (float)(lw * s), h = (float)(lh * s);
    return {(ww - w) * 0.5f, (wh - h) * 0.5f, w, h};
}

// The frame texture (portrait device image) drawn rotated into window rect r.
static void drawFrameQuad(const Viewrect& r) {
    int lw, lh;
    logicalWindowSize(lw, lh);
    const float cx[4] = {0, (float)lw, (float)lw, 0}, cy[4] = {0, 0, (float)lh, (float)lh};
    glBegin(GL_QUADS);
    for (int i = 0; i < 4; i++) {
        float dx, dy;
        deviceFromLogical(cx[i], cy[i], dx, dy);
        glTexCoord2f(dx / kW, 1.0f - dy / kH);  // GL origin = bottom-left of the portrait screen
        glVertex2f(r.x + cx[i] / lw * r.w, r.y + cy[i] / lh * r.h);
    }
    glEnd();
}

// ---------------------------------------------------------------- borders
// "stars": procedural white points, slowly twinkling (no game assets). Positions are normalised to
// the window so the field is stable across resizes.
static void drawStarBorders(int ww, int wh) {
    struct Star { float u, v, size, base, phase, speed; };
    static std::vector<Star> stars;
    if (stars.empty()) {
        uint32_t s = 0x2008u;
        auto rnd = [&s]() { s = s * 1664525u + 1013904223u; return (float)(s >> 8) / 16777216.0f; };
        for (int i = 0; i < 700; i++) {
            Star st;
            st.u = rnd();
            st.v = rnd();
            float k = rnd();
            st.size = k < 0.85f ? 1.0f : k < 0.97f ? 1.6f : 2.3f;
            st.base = 0.25f + 0.75f * rnd() * rnd();
            st.phase = rnd() * 6.2831853f;
            st.speed = 0.4f + 1.4f * rnd();
            stars.push_back(st);
        }
    }
    float t = (float)std::fmod(nowSeconds(), 10000.0);
    float px = std::max(1.0f, wh / 640.0f);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_POINT_SMOOTH);
    for (float sz : {1.0f, 1.6f, 2.3f}) {
        glPointSize(sz * px);
        glBegin(GL_POINTS);
        for (const Star& st : stars) {
            if (st.size != sz) continue;
            float a = st.base * (0.7f + 0.3f * std::sin(t * st.speed + st.phase));
            glColor4f(0.92f, 0.94f, 1.0f, a);
            glVertex2f(st.u * ww, st.v * wh);
        }
        glEnd();
    }
    glDisable(GL_POINT_SMOOTH);
    glDisable(GL_BLEND);
    glPointSize(1.0f);
}

// "blur": the frame downsampled twice (80x120, 20x30), stretched over the window and darkened.
static void drawBlurBorders(int ww, int wh) {
    if (!g_blurFbo[0]) return;
    const int bw[2] = {80, 20}, bh[2] = {120, 30};
    GLuint src = g_resolveTex;
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity(); glOrtho(0, 1, 0, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glColor4f(1, 1, 1, 1);
    for (int i = 0; i < 2; i++) {
        pBindFramebuffer(NT_FRAMEBUFFER, g_blurFbo[i]);
        glViewport(0, 0, bw[i], bh[i]);
        glBindTexture(GL_TEXTURE_2D, src);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glBegin(GL_QUADS);
        glTexCoord2f(0, 0); glVertex2f(0, 0);
        glTexCoord2f(1, 0); glVertex2f(1, 0);
        glTexCoord2f(1, 1); glVertex2f(1, 1);
        glTexCoord2f(0, 1); glVertex2f(0, 1);
        glEnd();
        src = g_blurTex[i];
    }
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    pBindFramebuffer(NT_FRAMEBUFFER, 0);
    glViewport(0, 0, ww, wh);
    // aspect-fill the window (slightly larger so the blurred edge never shows)
    int lw, lh;
    logicalWindowSize(lw, lh);
    float s = std::max((float)ww / lw, (float)wh / lh) * 1.08f;
    Viewrect r = {(ww - lw * s) * 0.5f, (wh - lh * s) * 0.5f, lw * s, lh * s};
    glBindTexture(GL_TEXTURE_2D, g_blurTex[1]);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    // 3x3 tent filter over the 20x30 texels (additive, onto the cleared black window), which hides
    // the bilinear blockiness of the 50x magnification
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glMatrixMode(GL_TEXTURE);
    const float wgt[3] = {0.25f, 0.5f, 0.25f};
    for (int j = -1; j <= 1; j++)
        for (int i = -1; i <= 1; i++) {
            float k = 0.40f * wgt[i + 1] * wgt[j + 1];
            glLoadIdentity();
            glTranslatef(i * 1.5f / bw[1], j * 1.5f / bh[1], 0.0f);
            glColor4f(k, k, k * 1.08f, 1.0f);
            drawFrameQuad(r);
        }
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glDisable(GL_BLEND);
    glColor4f(1, 1, 1, 1);
}

// ---------------------------------------------------------------- overlays
static void ring(float cx, float cy, float rad) {
    glBegin(GL_LINE_LOOP);
    for (int i = 0; i < 24; i++) glVertex2f(cx + rad * cosf(i * 0.2618f), cy + rad * sinf(i * 0.2618f));
    glEnd();
}
static void windowFromDevice(const Viewrect& r, float dx, float dy, float& x, float& y) {
    int lw, lh;
    logicalWindowSize(lw, lh);
    float wx, wy;
    logicalFromDevice(dx, dy, wx, wy);
    x = r.x + wx / lw * r.w;
    y = r.y + wy / lh * r.h;
}

// Pad / keyboard pointer: a small ring at the virtual finger (only while it is in use).
static void drawPadCursor(const Viewrect& r) {
    if (g_map.sinceActive() > 4.0) return;
    int lw, lh;
    logicalWindowSize(lw, lh);
    float cx, cy;
    windowFromDevice(r, g_map.pointerX(), g_map.pointerY(), cx, cy);
    float rad = r.w / lw * (g_map.pointerPressed() ? 7.0f : 10.0f);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(2.0f);
    glColor4f(1, 1, 1, 0.8f);
    ring(cx, cy, rad);
}

// enhancements.showTouches: pink rings at every touch the game sees
static void drawTouches(const Viewrect& r) {
    if (g_touchOverlay.empty()) return;
    int lw, lh;
    logicalWindowSize(lw, lh);
    float k = r.w / lw;
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glLineWidth(2.0f);
    for (auto& p : g_touchOverlay) {
        float x, y;
        windowFromDevice(r, p.first, p.second, x, y);
        glColor4f(1.0f, 0.35f, 0.75f, 0.9f);
        ring(x, y, 14.0f * k);
        glColor4f(1.0f, 0.35f, 0.75f, 0.5f);
        ring(x, y, 5.0f * k);
    }
}

// display.showFps: presented frames per second, 7-segment digits in the top-left corner.
static void drawFps(int wh) {
    static double t0 = 0;
    static int frames = 0;
    static int fps = 0;
    double now = nowSeconds();
    frames++;
    if (t0 == 0) t0 = now;
    if (now - t0 >= 0.5) {
        fps = (int)std::lround(frames / (now - t0));
        frames = 0;
        t0 = now;
    }
    static const uint8_t seg[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};  // gfedcba
    char buf[8];
    snprintf(buf, sizeof buf, "%d", std::min(fps, 9999));
    float h = std::max(10.0f, wh / 54.0f), w = h * 0.5f, t = std::max(1.5f, h / 8.0f), gap = h * 0.3f;
    float x0 = h * 0.5f, y0 = h * 0.5f;
    int n = (int)strlen(buf);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glColor4f(0, 0, 0, 0.55f);
    glRectf(x0 - t * 2, y0 - t * 2, x0 + n * (w + gap) - gap + t * 2, y0 + h + t * 2);
    glColor4f(0.55f, 1.0f, 0.6f, 0.95f);
    for (int i = 0; i < n; i++) {
        uint8_t m = seg[buf[i] - '0'];
        float x = x0 + i * (w + gap), y = y0, hh = h * 0.5f;
        if (m & 0x01) glRectf(x, y, x + w, y + t);                         // a
        if (m & 0x02) glRectf(x + w - t, y, x + w, y + hh);                // b
        if (m & 0x04) glRectf(x + w - t, y + hh, x + w, y + h);            // c
        if (m & 0x08) glRectf(x, y + h - t, x + w, y + h);                 // d
        if (m & 0x10) glRectf(x, y + hh, x + t, y + h);                    // e
        if (m & 0x20) glRectf(x, y, x + t, y + hh);                        // f
        if (m & 0x40) glRectf(x, y + hh - t * 0.5f, x + w, y + hh + t * 0.5f);  // g
    }
}

void present(int gameDir) {
    (void)gameDir;
    resolve();
    pBindFramebuffer(NT_FRAMEBUFFER, 0);
    int ww = 0, wh = 0;
    SDL_GetWindowSizeInPixels(g_win, &ww, &wh);
    glPushAttrib(GL_ALL_ATTRIB_BITS);
    glPushClientAttrib(GL_CLIENT_ALL_ATTRIB_BITS);
    glMatrixMode(GL_TEXTURE); glPushMatrix(); glLoadIdentity();
    glMatrixMode(GL_PROJECTION); glPushMatrix(); glLoadIdentity();
    glOrtho(0, ww, wh, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW); glPushMatrix(); glLoadIdentity();
    glViewport(0, 0, ww, wh);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_LIGHTING); glDisable(GL_DEPTH_TEST); glDisable(GL_BLEND); glDisable(GL_CULL_FACE);
    glDisable(GL_ALPHA_TEST); glDisable(GL_FOG); glDisable(GL_COLOR_MATERIAL);
    glDisableClientState(GL_VERTEX_ARRAY); glDisableClientState(GL_COLOR_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY); glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    Viewrect r = contentRect();
    bool letterbox = r.x >= 1.0f || r.y >= 1.0f;
    if (letterbox && g_cfg.display.borders == "stars") drawStarBorders(ww, wh);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    if (letterbox && g_cfg.display.borders == "blur") drawBlurBorders(ww, wh);
    glEnable(GL_TEXTURE_2D);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_REPLACE);
    glBindTexture(GL_TEXTURE_2D, g_resolveTex);
    GLint f = g_cfg.display.filter == "nearest" ? GL_NEAREST : GL_LINEAR;
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, f);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, f);
    glColor4f(1, 1, 1, 1);
    drawFrameQuad(r);
    glBindTexture(GL_TEXTURE_2D, 0);
    drawPadCursor(r);
    drawTouches(r);
    if (g_cfg.display.showFps) drawFps(wh);
    glMatrixMode(GL_TEXTURE); glPopMatrix();
    glMatrixMode(GL_PROJECTION); glPopMatrix();
    glMatrixMode(GL_MODELVIEW); glPopMatrix();
    glPopClientAttrib();
    glPopAttrib();
}

void setTouchOverlay(const std::vector<std::pair<float, float>>& pts) { g_touchOverlay = pts; }

void drawOverlay(bool show, const char* text) {
    (void)show; (void)text;  // reserved (debug overlay is drawn by the main loop via SDL title for now)
}

static bool writePNG(const std::string& file, const std::vector<uint8_t>& rgba, int w, int h) {
    std::vector<uint8_t> png;
    stbi_write_png_to_func([](void* ctx, void* data, int size) {
        auto* v = (std::vector<uint8_t>*)ctx;
        v->insert(v->end(), (uint8_t*)data, (uint8_t*)data + size);
    }, &png, w, h, 4, rgba.data(), w * 4);
    if (png.empty()) return false;
    FILE* f = nt::fopenU8(file, "wb");
    bool ok = f && fwrite(png.data(), 1, png.size(), f) == png.size();
    if (f) fclose(f);
    return ok;
}

bool readFrame(std::vector<uint8_t>& rgba, int& w, int& h, bool nativeSize) {
    resolve();
    int fw = kW * g_scale, fh = kH * g_scale;
    std::vector<uint8_t> px((size_t)fw * fh * 4);
    pBindFramebuffer(NT_FRAMEBUFFER, g_resolveFbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, fw, fh, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    pBindFramebuffer(NT_FRAMEBUFFER, g_fbo);
    int s = nativeSize ? g_scale : 1;
    w = fw / s;
    h = fh / s;
    rgba.assign((size_t)w * h * 4, 0);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            // box filter down to native size; flip to top-row-first
            unsigned acc[4] = {0, 0, 0, 0};
            for (int sy = 0; sy < s; sy++)
                for (int sx = 0; sx < s; sx++) {
                    const uint8_t* p = &px[(((size_t)(fh - 1 - (y * s + sy))) * fw + x * s + sx) * 4];
                    for (int c = 0; c < 4; c++) acc[c] += p[c];
                }
            for (int c = 0; c < 4; c++) rgba[((size_t)y * w + x) * 4 + c] = (uint8_t)(acc[c] / (s * s));
            rgba[((size_t)y * w + x) * 4 + 3] = 255;
        }
    return true;
}

bool saveFramePNG(const std::string& file, bool nativeSize) {
    std::vector<uint8_t> rgba;
    int w, h;
    if (!readFrame(rgba, w, h, nativeSize)) return false;
    return writePNG(file, rgba, w, h);
}

bool saveWindowPNG(const std::string& file) {
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(g_win, &w, &h);
    if (w <= 0 || h <= 0) return false;
    std::vector<uint8_t> px((size_t)w * h * 4), rgba((size_t)w * h * 4);
    pBindFramebuffer(NT_FRAMEBUFFER, 0);
    glReadBuffer(GL_BACK);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
    pBindFramebuffer(NT_FRAMEBUFFER, g_fbo);
    for (int y = 0; y < h; y++) memcpy(&rgba[(size_t)y * w * 4], &px[(size_t)(h - 1 - y) * w * 4], (size_t)w * 4);
    for (size_t i = 3; i < rgba.size(); i += 4) rgba[i] = 255;
    return writePNG(file, rgba, w, h);
}

void setDisplayOrientation(Orient o) {
    if (o == g_orient) return;
    bool wasPortrait = g_orient == Orient::Portrait;
    g_orient = o;
    if (wasPortrait != (o == Orient::Portrait)) {
        if (!(SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN)) {
            int w, h;
            SDL_GetWindowSize(g_win, &w, &h);
            SDL_SetWindowSize(g_win, h, w);
        }
        int lw, lh;
        logicalWindowSize(lw, lh);
        SDL_SetWindowMinimumSize(g_win, lw / 2, lh / 2);
    }
}
Orient displayOrientation() { return g_orient; }

void toggleFullscreen() {
    bool fs = (SDL_GetWindowFlags(g_win) & SDL_WINDOW_FULLSCREEN) != 0;
    setFullscreen(!fs);
}

// ---------------------------------------------------------------- input
static bool g_mouseDown = false;
static double g_lastPump = 0;
static bool g_accelValid = false;
static float g_accel[3] = {0, 0, 0};

static bool windowToDevice(float px, float py, float& dx, float& dy) {
    Viewrect r = contentRect();
    float pd = SDL_GetWindowPixelDensity(g_win);
    px *= pd; py *= pd;
    int lw, lh;
    logicalWindowSize(lw, lh);
    float lx = (px - r.x) / r.w * lw, ly = (py - r.y) / r.h * lh;
    deviceFromLogical(lx, ly, dx, dy);
    bool inside = dx >= 0 && dy >= 0 && dx < kW && dy < kH;
    dx = std::clamp(dx, 0.0f, (float)kW - 1);
    dy = std::clamp(dy, 0.0f, (float)kH - 1);
    return inside;
}

// Synthetic pinch: a second finger is placed around the primary (or the screen centre), moved
// apart/together over a few frames, then lifted. The game's own two-finger code does the zoom.
struct Pinch { bool active = false; int frame = 0, frames = 6; float cx = 160, cy = 240, d0 = 60, d1 = 60; };
static Pinch g_pinch;
static float g_pinchQueue = 0;

static void startPinch(float delta) {
    g_pinchQueue += delta;
}

static void stepPinch(std::vector<TouchEvent>& out) {
    if (!g_pinch.active) {
        if (g_pinchQueue == 0 || g_mouseDown || g_map.fingerDown()) return;
        g_pinch = Pinch();
        g_pinch.active = true;
        g_pinch.d0 = 60;
        g_pinch.d1 = std::clamp(60 + g_pinchQueue, 10.0f, 150.0f);
        g_pinchQueue = 0;
        out.push_back({0, 0, g_pinch.cx - g_pinch.d0, g_pinch.cy});
        out.push_back({0, 1, g_pinch.cx + g_pinch.d0, g_pinch.cy});
        return;
    }
    g_pinch.frame++;
    float t = std::min(1.0f, (float)g_pinch.frame / g_pinch.frames);
    float d = g_pinch.d0 + (g_pinch.d1 - g_pinch.d0) * t;
    if (g_pinch.frame <= g_pinch.frames) {
        out.push_back({1, 0, g_pinch.cx - d, g_pinch.cy});
        out.push_back({1, 1, g_pinch.cx + d, g_pinch.cy});
    } else {
        out.push_back({3, 0, g_pinch.cx - d, g_pinch.cy});
        out.push_back({3, 1, g_pinch.cx + d, g_pinch.cy});
        g_pinch.active = false;
    }
}

static void applyMapperOutput(input::Output& o, std::vector<TouchEvent>& out) {
    out.insert(out.end(), o.touches.begin(), o.touches.end());
    if (o.rotate) g_hot.rotate = o.rotate;
    if (o.pause) g_hot.pause = true;
    if (o.pinch != 0) startPinch(o.pinch);
    o = input::Output();
}

bool windowFocused() { return g_focused; }
Hotkeys takeHotkeys() { Hotkeys h = g_hot; g_hot = Hotkeys(); return h; }

bool pumpEvents(std::vector<TouchEvent>& out) {
    SDL_Event e;
    bool running = true;
    input::Output mo;
    g_map.setExternalBusy(g_mouseDown || g_pinch.active);
    const bool mouseTouch = g_cfg.input.mouseAsTouch;
    while (SDL_PollEvent(&e)) {
        switch (e.type) {
        case SDL_EVENT_QUIT: running = false; break;
        case SDL_EVENT_WINDOW_FOCUS_GAINED: g_focused = true; break;
        case SDL_EVENT_WINDOW_FOCUS_LOST: g_focused = false; break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
            if (e.button.which == SDL_TOUCH_MOUSEID || !mouseTouch) break;
            if (e.button.button == SDL_BUTTON_LEFT && !g_pinch.active && !g_map.fingerDown()) {
                float x, y;
                windowToDevice(e.button.x, e.button.y, x, y);
                g_mouseDown = true;
                g_map.setExternalBusy(true);
                out.push_back({0, 0, x, y});
            }
            break;
        case SDL_EVENT_MOUSE_MOTION:
            if (e.motion.which == SDL_TOUCH_MOUSEID) break;
            if (g_mouseDown) {
                float x, y;
                windowToDevice(e.motion.x, e.motion.y, x, y);
                out.push_back({1, 0, x, y});
            }
            break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
            if (e.button.which == SDL_TOUCH_MOUSEID) break;
            if (e.button.button == SDL_BUTTON_LEFT && g_mouseDown) {
                float x, y;
                windowToDevice(e.button.x, e.button.y, x, y);
                g_mouseDown = false;
                out.push_back({3, 0, x, y});
            }
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            startPinch(e.wheel.y * g_cfg.input.wheelPinchStep);
            break;
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED: {
            int ww, wh;
            SDL_GetWindowSize(g_win, &ww, &wh);
            float x, y;
            windowToDevice(e.tfinger.x * ww, e.tfinger.y * wh, x, y);
            int ph = e.type == SDL_EVENT_FINGER_DOWN ? 0 : e.type == SDL_EVENT_FINGER_MOTION ? 1
                   : e.type == SDL_EVENT_FINGER_UP ? 3 : 4;
            out.push_back({ph, 2 + (int)(e.tfinger.fingerID % 1000), x, y});
            break;
        }
        case SDL_EVENT_KEY_DOWN:
            if (e.key.repeat) break;
            switch (e.key.key) {
            case SDLK_F11: toggleFullscreen(); break;
            case SDLK_RETURN: if (e.key.mod & SDL_KMOD_ALT) toggleFullscreen(); break;
            case SDLK_PAGEUP: g_hot.rotate = -1; break;
            case SDLK_PAGEDOWN: g_hot.rotate = +1; break;
            case SDLK_KP_PLUS: startPinch(g_cfg.input.wheelPinchStep); break;
            case SDLK_KP_MINUS: startPinch(-g_cfg.input.wheelPinchStep); break;
            case SDLK_F12: g_hot.screenshot = true; break;
            case SDLK_F3: g_hot.toggleOverlay = true; break;
            default: g_map.keyDown((int)e.key.key, g_orient, mo); break;
            }
            break;
        case SDL_EVENT_KEY_UP:
            g_map.keyUp((int)e.key.key, g_orient, mo);
            break;
        case SDL_EVENT_GAMEPAD_ADDED:
            openPad(e.gdevice.which);
            break;
        case SDL_EVENT_GAMEPAD_REMOVED:
            if (g_pad && SDL_GetGamepadID(g_pad) == e.gdevice.which) {
                SDL_CloseGamepad(g_pad);
                g_pad = nullptr;
                g_accelValid = false;
            }
            break;
        default: break;
        }
    }
    double now = nowSeconds();
    double dt = g_lastPump > 0 ? std::clamp(now - g_lastPump, 0.0, 0.1) : 0.0;
    g_lastPump = now;
    // gamepad -> PadState -> InputMapper (pointer, spin, bindings)
    input::PadState ps;
    if (g_pad) {
        ps.connected = true;
        ps.lx = SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTX) / 32767.0f;
        ps.ly = SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFTY) / 32767.0f;
        ps.rx = SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHTX) / 32767.0f;
        ps.ry = SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHTY) / 32767.0f;
        ps.lt = SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER) / 32767.0f;
        ps.rt = SDL_GetGamepadAxis(g_pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER) / 32767.0f;
        for (int b = 0; b < SDL_GAMEPAD_BUTTON_COUNT && b < 32; b++) ps.button[b] = SDL_GetGamepadButton(g_pad, (SDL_GamepadButton)b);
        // motion tilt: low-pass filtered accelerometer, mapped to the iPhone convention
        if (g_cfg.input.gamepad.motionTilt && SDL_GamepadSensorEnabled(g_pad, SDL_SENSOR_ACCEL)) {
            float raw[3] = {0, 0, 0};
            if (SDL_GetGamepadSensorData(g_pad, SDL_SENSOR_ACCEL, raw, 3) && (raw[0] != 0 || raw[1] != 0 || raw[2] != 0)) {
                Orient neutral = g_cfg.game.orientation == "portrait" ? Orient::Portrait
                               : g_cfg.game.orientation == "landscape_flipped" ? Orient::CW : Orient::CCW;
                float ph[3];
                input::padAccelToPhone(raw, neutral, g_cfg.input.gamepad.motionSensitivity, ph);
                float k = g_accelValid ? (float)(1.0 - std::exp(-dt / 0.15)) : 1.0f;  // ~0.15 s time constant
                for (int i = 0; i < 3; i++) g_accel[i] += (ph[i] - g_accel[i]) * k;
                g_accelValid = true;
            }
        }
    }
    g_map.setExternalBusy(g_mouseDown || g_pinch.active);
    g_map.update(ps, g_orient, dt, mo);
    applyMapperOutput(mo, out);
    stepPinch(out);
    return running;
}

bool motionAccel(double& x, double& y, double& z) {
    if (!g_cfg.input.gamepad.motionTilt || !g_pad || !g_accelValid) return false;
    x = g_accel[0];
    y = g_accel[1];
    z = g_accel[2];
    return true;
}

void rumble(float low, float high, int ms) {
    float k = std::clamp(g_cfg.input.gamepad.rumble, 0.0f, 1.0f);
    if (!g_pad || k <= 0.0f) return;
    auto u16 = [k](float v) { return (Uint16)std::lround(std::clamp(v * k, 0.0f, 1.0f) * 65535.0f); };
    SDL_RumbleGamepad(g_pad, u16(low), u16(high), (Uint32)std::max(0, ms));
}

}  // namespace plat

// ---------------------------------------------------------------- gles1 shim (see ios/gles1.h)
namespace gles1 {
float renderScale() { return (float)plat::g_scale; }
void Viewport(GLint x, GLint y, GLsizei w, GLsizei h) {
    int s = plat::g_scale;
    glViewport(x * s, y * s, w * s, h * s);
}
void Scissor(GLint x, GLint y, GLsizei w, GLsizei h) {
    int s = plat::g_scale;
    glScissor(x * s, y * s, w * s, h * s);
}
void CopyTexImage2D(GLenum target, GLint level, GLenum ifmt, GLint x, GLint y, GLsizei w, GLsizei h, GLint border) {
    int s = plat::g_scale;
    // the game framebuffer may be multisampled: copy from the resolved image
    plat::resolve();
    pBindFramebuffer(NT_READ_FRAMEBUFFER, plat::g_resolveFbo);
    glCopyTexImage2D(target, level, ifmt, x * s, y * s, w * s, h * s, border);
    pBindFramebuffer(NT_FRAMEBUFFER, plat::g_fbo);
}
void LineWidth(GLfloat w) { glLineWidth(w * plat::g_scale); }
void PointSize(GLfloat sz) { glPointSize(sz * plat::g_scale); }
void Enable(GLenum cap) {
    glEnable(cap);
    if (glGetError() == GL_INVALID_ENUM) { /* e.g. glEnable(GL_VIEWPORT): ignored like on the device */ }
}
void Disable(GLenum cap) {
    glDisable(cap);
    (void)glGetError();
}
void GetIntegerv(GLenum pname, GLint* params) {
    glGetIntegerv(pname, params);
    if (pname == GL_VIEWPORT || pname == GL_SCISSOR_BOX)
        for (int i = 0; i < 4; i++) params[i] /= plat::g_scale;
}
}  // namespace gles1

// NewtUI graphics layer (LAUNCHER_PLAN.md §3, §4): an SDL3 window with an OpenGL 2.1 compatibility
// context (the same kind of context the game uses, so the game's CoreScene can draw into it).
// Everything is laid out on a logical 960x640 canvas that is scaled smoothly to the window and
// letterboxed; the letterbox area stays drawable (visible()) so the starfield can fill it.
// All colours/textures use premultiplied alpha. A colour with blend Add is drawn additively.
#pragma once
#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <vector>

namespace nui {

constexpr int kW = 960, kH = 640;

struct Color {
    uint8_t r = 255, g = 255, b = 255, a = 255;
    constexpr Color() = default;
    constexpr Color(uint8_t r_, uint8_t g_, uint8_t b_, uint8_t a_ = 255) : r(r_), g(g_), b(b_), a(a_) {}
    static constexpr Color hex(uint32_t rgb, uint8_t a = 255) {
        return Color((uint8_t)(rgb >> 16), (uint8_t)(rgb >> 8), (uint8_t)rgb, a);
    }
    Color withAlpha(uint8_t na) const { return Color(r, g, b, na); }
    Color fade(float f) const;                       // alpha * f
    static Color lerp(Color a, Color b, float t);
};

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    Rect inset(int d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }
    int cx() const { return x + w / 2; }
    int cy() const { return y + h / 2; }
    int right() const { return x + w; }
    int bottom() const { return y + h; }
    bool intersects(const Rect& o) const { return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h; }
};

struct RectF {
    float x = 0, y = 0, w = 0, h = 0;
};

// CPU-side RGBA image, premultiplied alpha, top row first.
struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> px;
    bool load(const std::string& path);              // CgBI or standard PNG (ios::loadImage)
    uint8_t* at(int x, int y) { return &px[(size_t)(y * w + x) * 4]; }
    const uint8_t* at(int x, int y) const { return &px[(size_t)(y * w + x) * 4]; }
    Image crop(int x, int y, int cw, int ch) const;
    Image rotatedCCW() const;                        // 90 degrees counter-clockwise
    void alphaFromLuminance();                       // white lines on black -> white on transparent
    void allocate(int nw, int nh) { w = nw; h = nh; px.assign((size_t)nw * nh * 4, 0); }
};

struct Tex {
    unsigned id = 0;
    int w = 0, h = 0;
    explicit operator bool() const { return id != 0; }
};

enum class Blend { Alpha, Add };

class Gfx {
public:
    // w/h = initial window size in screen points; hidden = off-screen test window.
    bool init(const char* title, int w, int h, bool fullscreen, bool hidden);
    void shutdown();
    SDL_Window* window() { return win_; }
    const std::string& glRenderer() const { return glRenderer_; }

    Tex texture(const Image& img, bool mipmap = false, bool linear = true);
    void destroy(Tex& t);

    void begin();        // clears, sets up the logical projection for this frame
    void begin2DState(); // re-applies the 2D state (after foreign GL code such as the CoreScene)
    void present();

    // ---- drawing in logical coordinates
    void fill(Rect r, Color c, Blend b = Blend::Alpha) { fillF((float)r.x, (float)r.y, (float)r.w, (float)r.h, c, b); }
    void fillF(float x, float y, float w, float h, Color c, Blend b = Blend::Alpha);
    void gradientH(Rect r, Color left, Color right);
    void gradientV(Rect r, Color top, Color bottom);
    void line(float x0, float y0, float x1, float y1, float width, Color c, Blend b = Blend::Alpha);
    void polyline(const float* xy, int n, float width, Color c, bool closed, Blend b = Blend::Alpha);
    void ellipse(float cx, float cy, float rx, float ry, float width, Color c, int segs = 48, Blend b = Blend::Alpha);
    void fillEllipse(float cx, float cy, float rx, float ry, Color c, int segs = 48, Blend b = Blend::Alpha);
    void frame(Rect r, float width, Color c);   // rectangle outline
    void draw(const Tex& t, float x, float y, float w, float h, Color tint = {}, Blend b = Blend::Alpha);
    // src in texels; rot = radians around the centre of dst
    void drawRegion(const Tex& t, RectF src, RectF dst, Color tint = {}, Blend b = Blend::Alpha, float rot = 0);
    void drawCentered(const Tex& t, float cx, float cy, float w, float h, float rot, Color tint = {},
                      Blend b = Blend::Alpha);

    // Clipping (logical rect). push intersects with the current clip.
    void pushClip(Rect r);
    void popClip();
    const Rect* clip() const { return clips_.empty() ? nullptr : &clips_.back(); }

    float pixelScale() const { return scale_; }    // physical pixels per logical pixel
    RectF visible() const;                         // logical area covered by the whole window
    // GL viewport (pixels, origin bottom-left) for a logical rect — for the CoreScene.
    void toPixels(RectF logical, int& x, int& y, int& w, int& h) const;
    void toCanvas(float wx, float wy, float& cx, float& cy) const;   // window points -> logical

    // Read back the logical canvas, resampled to w x h (default 960x640).
    bool readCanvas(Image& out, int w = kW, int h = kH);
    bool saveCanvasPNG(const std::string& file);
    Tex canvasSnapshot();

    void toggleFullscreen();
    bool fullscreen() const { return fullscreen_; }

private:
    void applyScissor();
    SDL_Window* win_ = nullptr;
    SDL_GLContext ctx_ = nullptr;
    int pw_ = 0, ph_ = 0;           // drawable size in pixels
    float scale_ = 1, ox_ = 0, oy_ = 0;  // logical -> pixel: px = ox + x*scale
    float winScale_ = 1;            // pixels per window point
    bool fullscreen_ = false;
    std::vector<Rect> clips_;
    std::string glRenderer_;
};

Gfx& gfx();

}  // namespace nui

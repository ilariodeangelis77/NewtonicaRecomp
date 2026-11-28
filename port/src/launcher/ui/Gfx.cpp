#include "launcher/ui/Gfx.h"

#include <SDL3/SDL_opengl.h>

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/AppIcon.h"
#include "ios/Image.h"
#include "stb_image_write.h"  // implementation in core/StbImage.cpp

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D
#endif
#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

namespace nui {

Gfx& gfx() {
    static Gfx g;
    return g;
}

// ------------------------------------------------------------------ colours / images
Color Color::fade(float f) const {
    f = std::clamp(f, 0.0f, 1.0f);
    return Color(r, g, b, (uint8_t)std::lround(a * f));
}

Color Color::lerp(Color x, Color y, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    auto m = [&](uint8_t p, uint8_t q) { return (uint8_t)std::lround(p + (q - p) * t); };
    return Color(m(x.r, y.r), m(x.g, y.g), m(x.b, y.b), m(x.a, y.a));
}

bool Image::load(const std::string& path) {
    ios::ImageRGBA img;
    if (!ios::loadImage(path, img) || img.w <= 0 || img.h <= 0) {
        w = h = 0;
        px.clear();
        return false;
    }
    w = img.w;
    h = img.h;
    px = std::move(img.rgba);
    if (!img.premultiplied) {
        for (size_t i = 0; i + 3 < px.size(); i += 4) {
            unsigned a = px[i + 3];
            for (int k = 0; k < 3; k++) px[i + k] = (uint8_t)((px[i + k] * a + 127) / 255);
        }
    }
    return true;
}

Image Image::crop(int x, int y, int cw, int ch) const {
    Image o;
    o.allocate(cw, ch);
    for (int j = 0; j < ch; j++)
        for (int i = 0; i < cw; i++) {
            int sx = x + i, sy = y + j;
            if (sx < 0 || sy < 0 || sx >= w || sy >= h) continue;
            memcpy(o.at(i, j), at(sx, sy), 4);
        }
    return o;
}

Image Image::rotatedCCW() const {
    Image o;
    o.allocate(h, w);
    // source (x, y) -> destination (y, w-1-x)
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) memcpy(o.at(y, w - 1 - x), at(x, y), 4);
    return o;
}

void Image::alphaFromLuminance() {
    for (size_t i = 0; i + 3 < px.size(); i += 4) {
        uint8_t l = std::max(px[i], std::max(px[i + 1], px[i + 2]));
        px[i] = px[i + 1] = px[i + 2] = l;  // premultiplied white
        px[i + 3] = l;
    }
}

// ------------------------------------------------------------------ window / context
bool Gfx::init(const char* title, int w, int h, bool fullscreen, bool hidden) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_COMPATIBILITY);
    SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    SDL_WindowFlags flags = SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (hidden) flags |= SDL_WINDOW_HIDDEN;
    for (int attempt = 0; attempt < 2 && !ctx_; attempt++) {
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, attempt == 0 ? 1 : 0);
        SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, attempt == 0 ? 4 : 0);
        win_ = SDL_CreateWindow(title, w, h, flags);
        if (!win_) continue;
        ctx_ = SDL_GL_CreateContext(win_);
        if (!ctx_) {
            SDL_Log("nui: GL context (attempt %d): %s", attempt, SDL_GetError());
            SDL_DestroyWindow(win_);
            win_ = nullptr;
        }
    }
    if (!win_ || !ctx_) {
        SDL_Log("nui: cannot create an OpenGL window: %s", SDL_GetError());
        return false;
    }
    SDL_GL_MakeCurrent(win_, ctx_);
    SDL_GL_SetSwapInterval(1);
    nt::setWindowIcon(win_);
    SDL_SetWindowMinimumSize(win_, kW / 2, kH / 2);
    if (const char* r = (const char*)glGetString(GL_RENDERER)) glRenderer_ = r;
    if (const char* v = (const char*)glGetString(GL_VERSION)) glRenderer_ += std::string(" / GL ") + v;
    SDL_Log("nui: %s", glRenderer_.c_str());
    if (fullscreen) toggleFullscreen();
    return true;
}

void Gfx::shutdown() {
    if (ctx_) SDL_GL_DestroyContext(ctx_);
    if (win_) SDL_DestroyWindow(win_);
    ctx_ = nullptr;
    win_ = nullptr;
}

void Gfx::toggleFullscreen() {
    fullscreen_ = !fullscreen_;
    SDL_SetWindowFullscreen(win_, fullscreen_);
}

// ------------------------------------------------------------------ textures
Tex Gfx::texture(const Image& img, bool mipmap, bool linear) {
    Tex t;
    if (img.w <= 0 || img.h <= 0) return t;
    GLuint id = 0;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, linear ? GL_LINEAR : GL_NEAREST);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, img.w, img.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, img.px.data());
    int levels = 0;
    if (mipmap) {
        // Box-filtered mip chain built on the CPU (GL 1.1 entry points only, no extension loading).
        std::vector<uint8_t> cur = img.px;
        int cw = img.w, ch = img.h;
        while (cw > 1 || ch > 1) {
            int nw = std::max(1, cw / 2), nh = std::max(1, ch / 2);
            std::vector<uint8_t> nx((size_t)nw * nh * 4);
            for (int y = 0; y < nh; y++)
                for (int x = 0; x < nw; x++)
                    for (int c = 0; c < 4; c++) {
                        int x0 = std::min(cw - 1, x * 2), x1 = std::min(cw - 1, x * 2 + 1);
                        int y0 = std::min(ch - 1, y * 2), y1 = std::min(ch - 1, y * 2 + 1);
                        unsigned s = cur[((size_t)y0 * cw + x0) * 4 + c] + cur[((size_t)y0 * cw + x1) * 4 + c] +
                                     cur[((size_t)y1 * cw + x0) * 4 + c] + cur[((size_t)y1 * cw + x1) * 4 + c];
                        nx[((size_t)y * nw + x) * 4 + c] = (uint8_t)((s + 2) / 4);
                    }
            levels++;
            glTexImage2D(GL_TEXTURE_2D, levels, GL_RGBA, nw, nh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nx.data());
            cur.swap(nx);
            cw = nw;
            ch = nh;
        }
    }
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, levels);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                    mipmap ? (linear ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST) : (linear ? GL_LINEAR : GL_NEAREST));
    glBindTexture(GL_TEXTURE_2D, 0);
    t.id = id;
    t.w = img.w;
    t.h = img.h;
    return t;
}

void Gfx::destroy(Tex& t) {
    if (t.id) {
        GLuint id = t.id;
        glDeleteTextures(1, &id);
    }
    t = {};
}

// ------------------------------------------------------------------ frame
void Gfx::begin() {
    SDL_GetWindowSizeInPixels(win_, &pw_, &ph_);
    int ww = 1, wh = 1;
    SDL_GetWindowSize(win_, &ww, &wh);
    winScale_ = ww > 0 ? (float)pw_ / ww : 1.0f;
    if (pw_ <= 0 || ph_ <= 0) { pw_ = kW; ph_ = kH; }
    scale_ = std::min(pw_ / (float)kW, ph_ / (float)kH);
    ox_ = (pw_ - kW * scale_) * 0.5f;
    oy_ = (ph_ - kH * scale_) * 0.5f;
    glViewport(0, 0, pw_, ph_);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    clips_.clear();
    begin2DState();
}

void Gfx::begin2DState() {
    glViewport(0, 0, pw_, ph_);
    glMatrixMode(GL_TEXTURE);
    glLoadIdentity();
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(-ox_ / scale_, (pw_ - ox_) / scale_, (ph_ - oy_) / scale_, -oy_ / scale_, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glEnable(GL_MULTISAMPLE);
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_FOG);
    glShadeModel(GL_SMOOTH);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    applyScissor();
}

void Gfx::present() { SDL_GL_SwapWindow(win_); }

RectF Gfx::visible() const {
    return {-ox_ / scale_, -oy_ / scale_, pw_ / scale_, ph_ / scale_};
}

void Gfx::toPixels(RectF r, int& x, int& y, int& w, int& h) const {
    x = (int)std::lround(ox_ + r.x * scale_);
    w = (int)std::lround(r.w * scale_);
    h = (int)std::lround(r.h * scale_);
    y = (int)std::lround(ph_ - (oy_ + (r.y + r.h) * scale_));
}

void Gfx::toCanvas(float wx, float wy, float& cx, float& cy) const {
    float px = wx * winScale_, py = wy * winScale_;
    cx = (px - ox_) / scale_;
    cy = (py - oy_) / scale_;
}

// ------------------------------------------------------------------ primitives
namespace {
inline void color(Color c, Blend b) {
    float a = c.a / 255.0f;
    glColor4f(c.r / 255.0f * a, c.g / 255.0f * a, c.b / 255.0f * a, b == Blend::Add ? 0.0f : a);
}
}  // namespace

void Gfx::fillF(float x, float y, float w, float h, Color c, Blend b) {
    if (w <= 0 || h <= 0 || c.a == 0) return;
    glDisable(GL_TEXTURE_2D);
    color(c, b);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}

void Gfx::gradientH(Rect r, Color l, Color rr) {
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    color(l, Blend::Alpha);
    glVertex2f((float)r.x, (float)r.y);
    color(rr, Blend::Alpha);
    glVertex2f((float)(r.x + r.w), (float)r.y);
    glVertex2f((float)(r.x + r.w), (float)(r.y + r.h));
    color(l, Blend::Alpha);
    glVertex2f((float)r.x, (float)(r.y + r.h));
    glEnd();
}

void Gfx::gradientV(Rect r, Color t, Color bt) {
    glDisable(GL_TEXTURE_2D);
    glBegin(GL_QUADS);
    color(t, Blend::Alpha);
    glVertex2f((float)r.x, (float)r.y);
    glVertex2f((float)(r.x + r.w), (float)r.y);
    color(bt, Blend::Alpha);
    glVertex2f((float)(r.x + r.w), (float)(r.y + r.h));
    glVertex2f((float)r.x, (float)(r.y + r.h));
    glEnd();
}

void Gfx::line(float x0, float y0, float x1, float y1, float width, Color c, Blend b) {
    float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
    if (len < 1e-4f || c.a == 0) return;
    float nx = -dy / len * width * 0.5f, ny = dx / len * width * 0.5f;
    glDisable(GL_TEXTURE_2D);
    color(c, b);
    glBegin(GL_QUADS);
    glVertex2f(x0 + nx, y0 + ny);
    glVertex2f(x1 + nx, y1 + ny);
    glVertex2f(x1 - nx, y1 - ny);
    glVertex2f(x0 - nx, y0 - ny);
    glEnd();
}

void Gfx::polyline(const float* xy, int n, float width, Color c, bool closed, Blend b) {
    if (n < 2) return;
    int segs = closed ? n : n - 1;
    for (int i = 0; i < segs; i++) {
        int j = (i + 1) % n;
        line(xy[i * 2], xy[i * 2 + 1], xy[j * 2], xy[j * 2 + 1], width, c, b);
    }
    // round-ish joints: small squares at the vertices hide the gaps of thin quads
    if (width > 1.5f)
        for (int i = 0; i < n; i++) fillF(xy[i * 2] - width * 0.35f, xy[i * 2 + 1] - width * 0.35f, width * 0.7f, width * 0.7f, c, b);
}

void Gfx::ellipse(float cx, float cy, float rx, float ry, float width, Color c, int segs, Blend b) {
    if (c.a == 0) return;
    glDisable(GL_TEXTURE_2D);
    color(c, b);
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= segs; i++) {
        float a = (float)i / segs * 6.2831853f, ca = std::cos(a), sa = std::sin(a);
        glVertex2f(cx + ca * (rx + width * 0.5f), cy + sa * (ry + width * 0.5f));
        glVertex2f(cx + ca * std::max(0.0f, rx - width * 0.5f), cy + sa * std::max(0.0f, ry - width * 0.5f));
    }
    glEnd();
}

void Gfx::fillEllipse(float cx, float cy, float rx, float ry, Color c, int segs, Blend b) {
    if (c.a == 0) return;
    glDisable(GL_TEXTURE_2D);
    color(c, b);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(cx, cy);
    for (int i = 0; i <= segs; i++) {
        float a = (float)i / segs * 6.2831853f;
        glVertex2f(cx + std::cos(a) * rx, cy + std::sin(a) * ry);
    }
    glEnd();
}

void Gfx::frame(Rect r, float w, Color c) {
    fillF((float)r.x, (float)r.y, (float)r.w, w, c);
    fillF((float)r.x, (float)(r.y + r.h) - w, (float)r.w, w, c);
    fillF((float)r.x, (float)r.y + w, w, (float)r.h - 2 * w, c);
    fillF((float)(r.x + r.w) - w, (float)r.y + w, w, (float)r.h - 2 * w, c);
}

void Gfx::draw(const Tex& t, float x, float y, float w, float h, Color tint, Blend b) {
    if (!t) return;
    drawRegion(t, {0, 0, (float)t.w, (float)t.h}, {x, y, w, h}, tint, b);
}

void Gfx::drawRegion(const Tex& t, RectF s, RectF d, Color tint, Blend b, float rot) {
    if (!t || tint.a == 0) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
    color(tint, b);
    float u0 = s.x / t.w, v0 = s.y / t.h, u1 = (s.x + s.w) / t.w, v1 = (s.y + s.h) / t.h;
    float cx = d.x + d.w * 0.5f, cy = d.y + d.h * 0.5f, hw = d.w * 0.5f, hh = d.h * 0.5f;
    float ca = std::cos(rot), sa = std::sin(rot);
    auto v = [&](float lx, float ly, float u, float vv) {
        glTexCoord2f(u, vv);
        glVertex2f(cx + lx * ca - ly * sa, cy + lx * sa + ly * ca);
    };
    glBegin(GL_QUADS);
    v(-hw, -hh, u0, v0);
    v(hw, -hh, u1, v0);
    v(hw, hh, u1, v1);
    v(-hw, hh, u0, v1);
    glEnd();
    glDisable(GL_TEXTURE_2D);
}

void Gfx::drawCentered(const Tex& t, float cx, float cy, float w, float h, float rot, Color tint, Blend b) {
    if (!t) return;
    drawRegion(t, {0, 0, (float)t.w, (float)t.h}, {cx - w / 2, cy - h / 2, w, h}, tint, b, rot);
}

// ------------------------------------------------------------------ clipping
void Gfx::applyScissor() {
    if (clips_.empty()) {
        glDisable(GL_SCISSOR_TEST);
        return;
    }
    const Rect& r = clips_.back();
    int x, y, w, h;
    toPixels({(float)r.x, (float)r.y, (float)r.w, (float)r.h}, x, y, w, h);
    glEnable(GL_SCISSOR_TEST);
    glScissor(x, y, std::max(0, w), std::max(0, h));
}

void Gfx::pushClip(Rect r) {
    if (!clips_.empty()) {
        const Rect& c = clips_.back();
        int x0 = std::max(r.x, c.x), y0 = std::max(r.y, c.y);
        int x1 = std::min(r.x + r.w, c.x + c.w), y1 = std::min(r.y + r.h, c.y + c.h);
        r = {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
    }
    clips_.push_back(r);
    applyScissor();
}

void Gfx::popClip() {
    if (!clips_.empty()) clips_.pop_back();
    applyScissor();
}

// ------------------------------------------------------------------ read back
bool Gfx::readCanvas(Image& out, int w, int h) {
    int x, y, cw, ch;
    toPixels({0, 0, (float)kW, (float)kH}, x, y, cw, ch);
    x = std::max(0, x);
    y = std::max(0, y);
    cw = std::min(cw, pw_ - x);
    ch = std::min(ch, ph_ - y);
    if (cw <= 0 || ch <= 0) return false;
    std::vector<uint8_t> raw((size_t)cw * ch * 4);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadBuffer(GL_BACK);
    glReadPixels(x, y, cw, ch, GL_RGBA, GL_UNSIGNED_BYTE, raw.data());
    if (w <= 0 || h <= 0) { w = cw; h = ch; }
    out.allocate(w, h);
    // bilinear resample + vertical flip (GL rows are bottom-up)
    for (int j = 0; j < h; j++) {
        float sy = (j + 0.5f) * ch / h - 0.5f;
        int y0 = std::clamp((int)std::floor(sy), 0, ch - 1), y1 = std::min(ch - 1, y0 + 1);
        float fy = std::clamp(sy - y0, 0.0f, 1.0f);
        for (int i = 0; i < w; i++) {
            float sx = (i + 0.5f) * cw / w - 0.5f;
            int x0 = std::clamp((int)std::floor(sx), 0, cw - 1), x1 = std::min(cw - 1, x0 + 1);
            float fx = std::clamp(sx - x0, 0.0f, 1.0f);
            uint8_t* d = out.at(i, j);
            for (int c = 0; c < 3; c++) {
                auto P = [&](int xx, int yy) { return (float)raw[((size_t)(ch - 1 - yy) * cw + xx) * 4 + c]; };
                float v = (P(x0, y0) * (1 - fx) + P(x1, y0) * fx) * (1 - fy) + (P(x0, y1) * (1 - fx) + P(x1, y1) * fx) * fy;
                d[c] = (uint8_t)std::clamp((int)std::lround(v), 0, 255);
            }
            d[3] = 255;
        }
    }
    return true;
}

bool Gfx::saveCanvasPNG(const std::string& file) {
    Image img;
    if (!readCanvas(img)) return false;
    return stbi_write_png(file.c_str(), img.w, img.h, 4, img.px.data(), img.w * 4) != 0;
}

Tex Gfx::canvasSnapshot() {
    Image img;
    if (!readCanvas(img, 0, 0)) return {};
    return texture(img, false, true);
}

}  // namespace nui

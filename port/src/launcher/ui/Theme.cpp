#include "launcher/ui/Theme.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <set>

#include "core/Paths.h"
#include "core/TestHooks.h"
#include "launcher/ui/Audio.h"

namespace nui {

Theme& theme() {
    static Theme t;
    return t;
}

namespace {
const char* kGlyphs = "abcdefghijklmnopqrstuvwxyz0123456789";

// 5-pointed star, white, anti-aliased by 4x4 supersampling.
Image makeStar(int n) {
    Image img;
    img.allocate(n, n);
    float cx = n / 2.0f, cy = n / 2.0f + n * 0.04f, R = n * 0.48f, r = R * 0.42f;
    float vx[10], vy[10];
    for (int i = 0; i < 10; i++) {
        float a = -1.5707963f + i * 3.14159265f / 5;
        float rr = (i % 2) ? r : R;
        vx[i] = cx + std::cos(a) * rr;
        vy[i] = cy + std::sin(a) * rr;
    }
    auto inside = [&](float x, float y) {
        bool in = false;
        for (int i = 0, j = 9; i < 10; j = i++)
            if (((vy[i] > y) != (vy[j] > y)) && (x < (vx[j] - vx[i]) * (y - vy[i]) / (vy[j] - vy[i]) + vx[i])) in = !in;
        return in;
    };
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            int cnt = 0;
            for (int sy = 0; sy < 4; sy++)
                for (int sx = 0; sx < 4; sx++) cnt += inside(x + (sx + 0.5f) / 4, y + (sy + 0.5f) / 4);
            uint8_t a = (uint8_t)(cnt * 255 / 16);
            uint8_t* p = img.at(x, y);
            p[0] = p[1] = p[2] = p[3] = a;
        }
    return img;
}

Image makeGlow(int n) {
    Image img;
    img.allocate(n, n);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float dx = (x + 0.5f) / n * 2 - 1, dy = (y + 0.5f) / n * 2 - 1;
            float d = std::sqrt(dx * dx + dy * dy);
            float v = std::max(0.0f, 1 - d);
            v = v * v * (3 - 2 * v);
            uint8_t a = (uint8_t)std::lround(v * 255);
            uint8_t* p = img.at(x, y);
            p[0] = p[1] = p[2] = p[3] = a;
        }
    return img;
}

std::string upperAscii(std::string s) {
    for (auto& c : s)
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    return s;
}
}  // namespace

void Theme::release() {
    for (Tex* t : {&logo_, &caption_, &star_, &glow_, &band_, &waku_, &naka_, &chick_, &rocket_, &feather_, &energy_})
        if (*t) gfx().destroy(*t);
    game_.release();
}

void Theme::load(const std::string& assetsDir, const std::string& fontsDir) {
    release();
    real_ = false;
    dir_ = assetsDir;
    if (!dir_.empty() && dir_.back() != '/' && dir_.back() != '\\') dir_ += '/';
    if (!poiret_.loaded()) {
        poiret_.loadTTF(fontsDir + "PoiretOne-Regular.ttf");
        josefin_.loadTTF(fontsDir + "JosefinSans-Light.ttf");
        josefin_.fallback = &poiret_;
        poiret_.tracking = 0.06f;
        if (!poiret_.loaded()) SDL_Log("nui: OFL font missing in %s", fontsDir.c_str());
    }
    if (!pStar_) buildProcedural();
    if (!dir_.empty() && nt::fileExists(dir_ + "font.png") && nt::fileExists(dir_ + "title.png")) buildReal();
}

void Theme::buildProcedural() {
    pStar_ = gfx().texture(makeStar(64), true, true);
    pGlow_ = gfx().texture(makeGlow(64), true, true);
}

void Theme::buildReal() {
    Image font;
    if (!font.load(dir_ + "font.png") || !game_.loadBitmap(font, 25, kGlyphs)) return;
    game_.fallback = &poiret_;
    game_.tracking = 0.2f;
    Image title;
    if (title.load(dir_ + "title.png") && title.w >= 290 && title.h >= 440) {
        // title.png is portrait (320x480): the lettering runs top to bottom; rotate it for landscape.
        Image l = title.crop(100, 38, 148, 404).rotatedCCW();
        l.alphaFromLuminance();
        logo_ = gfx().texture(l, true, true);
        Image c = title.crop(258, 172, 24, 136).rotatedCCW();
        c.alphaFromLuminance();
        caption_ = gfx().texture(c, true, true);
    }
    auto tex = [&](const char* f, Tex& t, bool mip) {
        Image img;
        if (img.load(dir_ + f)) t = gfx().texture(img, mip, true);
    };
    tex("panel.png", star_, true);
    tex("particle.png", glow_, true);
    tex("background.png", band_, false);
    tex("newlife_waku.png", waku_, true);
    tex("newlife_naka.png", naka_, true);
    tex("space_hiyoko(32pix).png", chick_, true);
    tex("hiyoko_rocket.png", rocket_, true);
    tex("hane.png", feather_, true);
    tex("core_energy.png", energy_, true);
    real_ = (bool)logo_;
}

// ------------------------------------------------------------------ text
float Theme::poiretSize(float ss) const {
    float cap = poiret_.capHeight(1.0f);
    return cap > 0 ? ss * 0.80f / cap : ss;
}

const Font& Theme::font(Role r) const {
    if (r == Role::Body) return josefin_;
    return real() ? game_ : poiret_;
}

float Theme::textW(const std::string& s, float size, Role r) const {
    size = sz(size, r);
    if (r == Role::Display && !real()) return poiret_.width(upperAscii(s), poiretSize(size));
    return font(r).width(s, size);
}

float Theme::lineH(float size, Role r) const {
    size = sz(size, r);
    return r == Role::Display ? size * 1.3f : font(r).lineHeight(size);
}

std::string Theme::ellipsize(const std::string& s, float size, float maxW, Role r, bool left) const {
    if (textW(s, size, r) <= maxW) return s;
    std::string t = s;
    while (t.size() > 1) {
        // drop whole UTF-8 characters
        if (left) {
            size_t k = 1;
            while (k < t.size() && ((unsigned char)t[k] & 0xC0) == 0x80) k++;
            t.erase(0, k);
            if (textW("..." + t, size, r) <= maxW) return "..." + t;
        } else {
            size_t k = t.size() - 1;
            while (k > 0 && ((unsigned char)t[k] & 0xC0) == 0x80) k--;
            t.erase(k);
            if (textW(t + "...", size, r) <= maxW) return t + "...";
        }
    }
    return "...";
}

void Theme::fit(const char* ctx, const std::string& s, float size, float maxW, Role r) const {
    static const bool on = nt::testEnv("NUI_OVERFLOW_LOG") != nullptr;
    if (!on || s.empty()) return;
    float w = textW(s, size, r);
    if (w <= maxW + 0.5f) return;
    static std::set<std::string> seen;
    if (!seen.insert(std::string(ctx) + "|" + s).second) return;
    SDL_Log("NUI-OVERFLOW [%s] %.0fpx > %.0fpx: %s", ctx, w, maxW, s.c_str());
}

void Theme::text(const std::string& s, float x, float y, float size, Color c, Align a, float boxW, Role r) const {
    if (s.empty() || c.a == 0) return;
    float w = textW(s, size, r);
    if (boxW > 0) fit("box", s, size, boxW, r);
    float dx = a == Align::Center ? (boxW - w) / 2 : a == Align::Right ? boxW - w : 0;
    float ss = sz(size, r);
    if (r == Role::Display && !real()) {
        // Poiret One capitals stand in for the game's unicase glyphs (cap height ~ the game's glyph height)
        float ps = poiretSize(ss);
        float top = y + (ss * 0.98f - poiret_.ascent(ps));   // share the game font's baseline
        poiret_.draw(upperAscii(s), x + dx, top, ps, c);
        return;
    }
    if (r == Role::Display) {
        font(r).draw(s, x + dx, y, ss, c);
        return;
    }
    font(r).draw(s, x + dx, y, ss, c);
}

void Theme::textMid(const std::string& s, float x, float y, float h, float size, Color c, Align a, float boxW,
                    Role r) const {
    float ss = sz(size, r);
    // centre the cap height (display) / the x-height-ish box (body) in the row
    float top = r == Role::Display ? y + (h - ss * 0.92f) / 2 - ss * 0.06f
                                   : y + (h - josefin_.lineHeight(ss)) / 2 + ss * 0.08f;
    text(s, x, top, size, c, a, boxW, r);
}

// ------------------------------------------------------------------ widget pieces
void Theme::band(Rect r, bool focused, float alpha) const {
    float a = (focused ? 0.34f : 0.16f) * alpha;
    if (real() && band_) gfx().draw(band_, (float)r.x, (float)r.y, (float)r.w, (float)r.h, Color(255, 255, 255).fade(a));
    else gfx().fill(r, pal::band.fade(a));
}

void Theme::panel(Rect r) const {
    gfx().fill(r, Color(0, 0, 0, 150));
    band(r, false, 0.45f);
    gfx().fillF((float)r.x, (float)r.y, (float)r.w, 1, Color(255, 255, 255, 60));
    gfx().fillF((float)r.x, (float)(r.y + r.h - 1), (float)r.w, 1, Color(255, 255, 255, 60));
}

void Theme::gauge(float x, float y, float ow, int lit, bool focused, float alpha) const {
    float k = ow / 16.6f, h = 12 * k;
    if (real() && waku_ && naka_) {
        gfx().draw(waku_, x, y, 166 * k, h, Color(255, 255, 255).fade(alpha * (focused ? 1.0f : 0.75f)));
        for (int i = 0; i < 10 && i < lit; i++) {
            float s0 = std::round(i * 16.6f), s1 = std::round((i + 1) * 16.6f);
            gfx().drawRegion(naka_, {s0, 0, s1 - s0, 12}, {x + s0 * k, y, (s1 - s0) * k, h},
                             Color(255, 255, 255).fade(alpha));
        }
        return;
    }
    for (int i = 0; i < 10; i++) {
        float cx = x + (i + 0.5f) * ow, cy = y + h / 2, rx = ow * 0.42f, ry = h * 0.42f;
        if (i < lit) gfx().fillEllipse(cx, cy, rx, ry, pal::gauge[i].fade(alpha), 24);
        gfx().ellipse(cx, cy, rx, ry, 1.2f, Color(190, 190, 190).fade(alpha * (focused ? 1.0f : 0.7f)), 24);
    }
}

void Theme::oval(float x, float y, float ow, bool on, bool focused, float alpha) const {
    float k = ow / 16.6f, h = 12 * k;
    if (real() && waku_ && naka_) {
        // one oval from each strip: outline = off, filled (green, the gauge's healthy end) = on
        gfx().drawRegion(waku_, {33, 0, 17, 12}, {x, y, 17 * k, h}, Color(255, 255, 255).fade(alpha * (focused ? 1.0f : 0.75f)));
        if (on) gfx().drawRegion(naka_, {17, 0, 16, 12}, {x, y, 16 * k, h}, Color(255, 255, 255).fade(alpha));
        return;
    }
    float cx = x + ow / 2, cy = y + h / 2;
    if (on) gfx().fillEllipse(cx, cy, ow * 0.42f, h * 0.42f, pal::gauge[1].fade(alpha), 24);
    gfx().ellipse(cx, cy, ow * 0.42f, h * 0.42f, 1.2f, Color(190, 190, 190).fade(alpha * (focused ? 1.0f : 0.7f)), 24);
}

void Theme::chevron(float cx, float cy, float h, bool right, double t, Color c) const {
    float off = (float)std::sin(t * 6.0) * 2.0f * (right ? 1 : -1);
    float w = h * 0.45f, x = cx + off;
    float d = right ? 1.0f : -1.0f;
    gfx().line(x - d * w / 2, cy - h / 2, x + d * w / 2, cy, 1.4f, c);
    gfx().line(x + d * w / 2, cy, x - d * w / 2, cy + h / 2, 1.4f, c);
}

void Theme::star(float cx, float cy, float size, Color c, float rot, Blend b) const {
    const Tex& t = (real() && star_) ? star_ : pStar_;
    gfx().drawCentered(t, cx, cy, size, size, rot, c, b);
}

void Theme::glow(float cx, float cy, float size, Color c) const {
    const Tex& t = (real() && glow_) ? glow_ : pGlow_;
    gfx().drawCentered(t, cx, cy, size, size, 0, c, Blend::Add);
}

float Theme::logo(float x, float y, float h, float alpha) const {
    if (real() && logo_) {
        float w = h * logo_.w / logo_.h;
        gfx().draw(logo_, x, y, w, h, Color(255, 255, 255).fade(alpha));
        return w;
    }
    // fallback: spaced OFL lettering with a thin underline star
    float size = h * 0.62f;
    std::string s = "n e w t o n i c a";
    float w = poiret_.width(s, size);
    poiret_.draw(s, x, y + (h - poiret_.lineHeight(size)) / 2, size, pal::text.fade(alpha));
    return w;
}

void Theme::caption(float x, float y, float h, float alpha) const {
    if (real() && caption_) {
        gfx().draw(caption_, x, y, h * caption_.w / caption_.h, h, Color(255, 255, 255).fade(alpha));
        return;
    }
    poiret_.draw("newtonica", x, y, h, pal::textDim.fade(alpha));
}

// ------------------------------------------------------------------ sounds
std::string Theme::asset(const std::string& f) const { return dir_ + f; }
void Theme::sndMove() const { if (realAvailable()) audio::play(dir_ + "nc_SE_touch2.caf", 0.35f); }
void Theme::sndConfirm() const { if (realAvailable()) audio::play(dir_ + "nc_SE_kettei.caf", 0.6f); }
void Theme::sndBack() const { if (realAvailable()) audio::play(dir_ + "nc_SE_quit.caf", 0.5f); }
void Theme::sndError() const { if (realAvailable()) audio::play(dir_ + "nc_SE_NGhit.caf", 0.5f); }
void Theme::sndStep() const { if (realAvailable()) audio::play(dir_ + "nc_SE_text2.caf", 0.4f); }
void Theme::sndRocket() const { if (realAvailable()) audio::play(dir_ + "nc_SE_hiyokorocket2.caf", 0.7f); }
std::string Theme::musicPath() const { return realAvailable() ? dir_ + "nc_title_fine.caf" : ""; }

}  // namespace nui

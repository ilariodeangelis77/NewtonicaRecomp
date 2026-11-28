// NewtUI theme (LAUNCHER_PLAN.md §4): palette, fonts, the game-style widget pieces and UI sounds.
//   Real     - built at runtime from the user's imported Newtonica files (nothing bundled):
//              font.png, title.png (logo), panel.png (star), background.png (band),
//              newlife_waku/naka.png (life-gauge sliders), particle.png (glow), menu sounds.
//   Fallback - procedural look-alike (line-drawn ovals, generated star/glow) + the SIL OFL fonts.
#pragma once
#include <string>

#include "launcher/ui/Font.h"
#include "launcher/ui/Gfx.h"

namespace nui {

namespace pal {
constexpr Color black = Color::hex(0x000000);
constexpr Color text = Color::hex(0xFFFFFF), textDim = Color::hex(0x8C8C8C), textSoft = Color::hex(0xC8C8C8);
constexpr Color focus = Color::hex(0xFF0000);                 // CButton highlight (cdata 0x1f144)
constexpr Color pink = Color::hex(0xFF00A6), purple = Color::hex(0xA600FF);   // core diffuse
constexpr Color rippleRed = Color::hex(0xDA003D), rippleBlue = Color::hex(0x4100D6);
constexpr Color meteorRed = Color::hex(0xC93578), meteorBlue = Color::hex(0x812EF5);
constexpr Color band = Color::hex(0x9E9A8F);
constexpr Color ok = Color::hex(0x1491A3), good = Color::hex(0x6B9560), warn = Color::hex(0xE01760);
constexpr Color gauge[10] = {Color::hex(0x6B9560), Color::hex(0x109B7E), Color::hex(0x1491A3), Color::hex(0x10719F),
                             Color::hex(0x5A5EA1), Color::hex(0xAC6998), Color::hex(0xC3506F), Color::hex(0xD23573),
                             Color::hex(0xE01760), Color::hex(0xE81033)};
}  // namespace pal

enum class Role { Display, Body };   // Display: game font (+OFL fallback); Body: OFL text font

class Theme {
public:
    // assetsDir: imported game files (may be empty/missing); fontsDir: folder with the OFL TTFs.
    void load(const std::string& assetsDir, const std::string& fontsDir);
    void useFallback(bool on) { forceFallback_ = on; }
    bool real() const { return real_ && !forceFallback_; }
    bool realAvailable() const { return real_; }
    const std::string& assetsDir() const { return dir_; }
    void setTextScale(int s) { textScale_ = s >= 2 ? 1.18f : 1.0f; }
    float textScale() const { return textScale_; }

    // sizes in logical px (960x640 canvas)
    static constexpr float kLabel = 16, kValue = 17, kTab = 20, kTitle = 30, kBody = 16, kSmall = 14, kPlay = 64;
    float sz(float size, Role r) const { return r == Role::Body ? size * textScale_ : size * (1 + (textScale_ - 1) * 0.5f); }

    const Font& font(Role r) const;
    float textW(const std::string& s, float size, Role r = Role::Display) const;
    float lineH(float size, Role r = Role::Display) const;
    // (x, y) = top-left of the line box; boxW > 0 aligns inside a box of that width (and logs overflow)
    void text(const std::string& s, float x, float y, float size, Color c = pal::text, Align a = Align::Left,
              float boxW = 0, Role r = Role::Display) const;
    // Vertically centred in a row of height h.
    void textMid(const std::string& s, float x, float y, float h, float size, Color c, Align a = Align::Left,
                 float boxW = 0, Role r = Role::Display) const;
    // shortens s with "..." (at the end, or at the start for paths) so it fits maxW
    std::string ellipsize(const std::string& s, float size, float maxW, Role r, bool left = false) const;
    void fit(const char* ctx, const std::string& s, float size, float maxW, Role r = Role::Display) const;

    // ---- widget pieces
    void band(Rect r, bool focused, float alpha = 1.0f) const;          // translucent grey tally band
    void panel(Rect r) const;                                           // content area
    // life gauge: 10 ovals at (x, y), each oval `ow` wide; lit = filled ovals (0..10)
    void gauge(float x, float y, float ow, int lit, bool focused, float alpha = 1.0f) const;
    float gaugeW(float ow) const { return ow * 10; }
    void oval(float x, float y, float ow, bool on, bool focused, float alpha = 1.0f) const;  // toggle (one gauge oval)
    void chevron(float cx, float cy, float h, bool right, double t, Color c) const;
    void star(float cx, float cy, float size, Color c, float rot = 0, Blend b = Blend::Alpha) const;
    void glow(float cx, float cy, float size, Color c) const;          // additive
    float logo(float x, float y, float h, float alpha = 1.0f) const;   // returns drawn width
    void caption(float x, float y, float h, float alpha = 1.0f) const; // small "newtonica" lettering
    // mascot sprites (real theme only)
    const Tex& chick() const { return chick_; }
    const Tex& rocket() const { return rocket_; }
    const Tex& feather() const { return feather_; }
    const Tex& energy() const { return energy_; }

    // ---- sounds (real theme only: no game audio before import)
    void sndMove() const;
    void sndConfirm() const;
    void sndBack() const;
    void sndError() const;
    void sndStep() const;
    void sndRocket() const;
    std::string asset(const std::string& file) const;   // dir_ + file
    std::string musicPath() const;

private:
    float poiretSize(float ss) const;   // Poiret One size whose capitals match the game glyphs
    void buildProcedural();
    void buildReal();
    void release();
    Font game_, poiret_, josefin_;
    Tex logo_, caption_, star_, glow_, band_, waku_, naka_, chick_, rocket_, feather_, energy_;
    Tex pStar_, pGlow_;   // procedural
    std::string dir_;
    bool real_ = false, forceFallback_ = false;
    float textScale_ = 1.0f;
};

Theme& theme();

}  // namespace nui

// NewtUI text (LAUNCHER_PLAN.md §4.2). Two font sources behind one interface:
//   * Bitmap: the game's own font.png (36 glyphs a-z 0-9 in 25 px cells, unicase; upper case input is
//     drawn with the same glyphs). Repacked into a padded, mip-mapped atlas and drawn with linear
//     filtering, so it stays smooth at any size. Proportional advance from each glyph's ink width.
//   * TrueType (stb_truetype): the bundled SIL OFL fonts, rasterised at the window's real pixel size.
// Characters a font cannot draw go to `fallback` (per character), scaled so cap heights match and
// sharing the baseline: "volume: 80%" mixes the game font and the OFL font seamlessly.
// Sizes are logical pixels (960x640 canvas). For the bitmap font, size = glyph cell height.
#pragma once
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "launcher/ui/Gfx.h"

namespace nui {

enum class Align { Left, Center, Right };

class Font {
public:
    bool loadTTF(const std::string& path);
    bool loadBitmap(const Image& strip, int cell, const std::string& chars);
    bool loaded() const { return bitmap_ ? (bool)atlas_ : !data_.empty(); }
    bool isBitmap() const { return bitmap_; }
    void release();

    float width(const std::string& utf8, float size) const;
    float lineHeight(float size) const;
    float ascent(float size) const;     // baseline below the top of the line box
    // (x, y) = top-left of the line box. Returns the drawn width.
    float draw(const std::string& utf8, float x, float y, float size, Color c) const;
    std::vector<std::string> wrap(const std::string& utf8, float size, float maxWidth) const;
    bool has(uint32_t cp) const;
    float capHeight(float size) const;  // logical px

    const Font* fallback = nullptr;
    float tracking = 0;      // extra advance per glyph, as a fraction of size
    float sizeScale = 1.0f;  // TrueType em multiplier

private:
    // single glyph (fallback resolved); baseline = y of the baseline
    float advance(uint32_t cp, uint32_t next, float size) const;
    void drawGlyph(uint32_t cp, float x, float baseline, float size, Color c) const;
    float fallbackSize(float size) const;

    // ---- bitmap
    bool bitmap_ = false;
    Tex atlas_;
    int cell_ = 25, slot_ = 32, cols_ = 8;
    struct BGlyph { int slot = -1; int ink0 = 0, ink1 = 0; };
    std::map<uint32_t, BGlyph> bglyphs_;

    // ---- TrueType
    struct TGlyph { Tex tex; float xoff = 0, yoff = 0, w = 0, h = 0; };  // physical px
    const TGlyph& tglyph(uint32_t cp, float physSize) const;
    std::vector<unsigned char> data_;
    std::shared_ptr<void> info_;  // stbtt_fontinfo
    mutable std::map<std::pair<int, uint32_t>, TGlyph> cache_;
};

std::vector<uint32_t> utf8Decode(const std::string& s);

}  // namespace nui

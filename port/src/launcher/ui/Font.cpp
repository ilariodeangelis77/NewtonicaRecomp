#include "launcher/ui/Font.h"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "core/FileIO.h"

#define STB_TRUETYPE_IMPLEMENTATION  // the only stb_truetype user in the project
#include "stb_truetype.h"

namespace nui {

std::vector<uint32_t> utf8Decode(const std::string& s) {
    std::vector<uint32_t> out;
    for (size_t i = 0; i < s.size();) {
        unsigned char c = (unsigned char)s[i];
        uint32_t cp;
        int n;
        if (c < 0x80) { cp = c; n = 1; }
        else if ((c >> 5) == 6) { cp = c & 31; n = 2; }
        else if ((c >> 4) == 14) { cp = c & 15; n = 3; }
        else { cp = c & 7; n = 4; }
        for (int k = 1; k < n && i + k < s.size(); k++) cp = (cp << 6) | ((unsigned char)s[i + k] & 63);
        out.push_back(cp);
        i += n;
    }
    return out;
}

namespace {
stbtt_fontinfo* fi(const std::shared_ptr<void>& p) { return (stbtt_fontinfo*)p.get(); }
uint32_t foldCase(uint32_t cp) { return (cp >= 'A' && cp <= 'Z') ? cp + 32 : cp; }
}  // namespace

void Font::release() {
    if (atlas_) gfx().destroy(atlas_);
    for (auto& kv : cache_) gfx().destroy(kv.second.tex);
    cache_.clear();
    bglyphs_.clear();
    data_.clear();
    info_.reset();
    bitmap_ = false;
}

// ------------------------------------------------------------------ loading
bool Font::loadTTF(const std::string& path) {
    release();
    std::vector<uint8_t> bytes;
    if (!nt::readFile(path, bytes) || bytes.empty()) return false;
    data_.assign(bytes.begin(), bytes.end());
    auto info = std::make_shared<stbtt_fontinfo>();
    if (!stbtt_InitFont(info.get(), data_.data(), stbtt_GetFontOffsetForIndex(data_.data(), 0))) {
        data_.clear();
        return false;
    }
    info_ = info;
    return true;
}

bool Font::loadBitmap(const Image& strip, int cell, const std::string& chars) {
    release();
    if (strip.w < cell || strip.h < cell) return false;
    bitmap_ = true;
    cell_ = cell;
    slot_ = 32;
    while (slot_ < cell_ + 6) slot_ *= 2;
    int n = (int)chars.size();
    cols_ = 1;
    while (cols_ * cols_ < n) cols_++;
    int side = 1;
    while (side < cols_ * slot_) side *= 2;
    cols_ = side / slot_;
    Image atlas;
    atlas.allocate(side, side);
    int pad = (slot_ - cell_) / 2;
    for (int i = 0; i < n && (i + 1) * cell_ <= strip.w; i++) {
        BGlyph g;
        g.slot = i;
        int x0 = cell_, x1 = -1;
        for (int y = 0; y < cell_; y++)
            for (int x = 0; x < cell_; x++)
                if (strip.at(i * cell_ + x, y)[3] > 40) { x0 = std::min(x0, x); x1 = std::max(x1, x); }
        if (x1 < 0) { x0 = 0; x1 = cell_ / 2; }
        g.ink0 = x0;
        g.ink1 = x1;
        int sx = (i % cols_) * slot_ + pad, sy = (i / cols_) * slot_ + pad;
        for (int y = 0; y < cell_; y++)
            for (int x = 0; x < cell_; x++) memcpy(atlas.at(sx + x, sy + y), strip.at(i * cell_ + x, y), 4);
        bglyphs_[(unsigned char)chars[i]] = g;
    }
    atlas_ = gfx().texture(atlas, true, true);
    return (bool)atlas_;
}

bool Font::has(uint32_t cp) const {
    if (bitmap_) return cp == ' ' || bglyphs_.count(foldCase(cp)) != 0;
    if (!info_) return false;
    return cp == ' ' || stbtt_FindGlyphIndex(fi(info_), (int)cp) != 0;
}

// ------------------------------------------------------------------ metrics
float Font::ascent(float size) const {
    if (bitmap_) return size * 0.98f;
    if (!info_) return size;
    int a, d, g;
    stbtt_GetFontVMetrics(fi(info_), &a, &d, &g);
    return a * stbtt_ScaleForMappingEmToPixels(fi(info_), size * sizeScale);
}

float Font::lineHeight(float size) const {
    if (bitmap_) return size * 1.3f;
    if (!info_) return size;
    int a, d, g;
    stbtt_GetFontVMetrics(fi(info_), &a, &d, &g);
    return (a - d) * stbtt_ScaleForMappingEmToPixels(fi(info_), size * sizeScale);
}

float Font::capHeight(float size) const {
    if (bitmap_) return size * 23.0f / 25.0f;
    if (!info_) return size * 0.7f;
    int x0, y0, x1, y1;
    if (!stbtt_GetCodepointBox(fi(info_), 'H', &x0, &y0, &x1, &y1)) return size * 0.7f;
    return (y1 - y0) * stbtt_ScaleForMappingEmToPixels(fi(info_), size * sizeScale);
}

float Font::fallbackSize(float size) const {
    if (!fallback) return size;
    float fc = fallback->capHeight(1.0f);
    return fc > 0 ? capHeight(size) / fc : size;
}

const Font::TGlyph& Font::tglyph(uint32_t cp, float phys) const {
    auto key = std::make_pair((int)std::lround(phys * 4), cp);
    auto it = cache_.find(key);
    if (it != cache_.end()) return it->second;
    if (cache_.size() > 6000) {
        for (auto& kv : cache_) gfx().destroy(const_cast<Tex&>(kv.second.tex));
        cache_.clear();
    }
    TGlyph g;
    stbtt_fontinfo* f = fi(info_);
    float sc = stbtt_ScaleForMappingEmToPixels(f, phys * sizeScale);
    int w = 0, h = 0, xo = 0, yo = 0;
    unsigned char* bm = stbtt_GetCodepointBitmap(f, sc, sc, (int)cp, &w, &h, &xo, &yo);
    if (bm && w > 0 && h > 0) {
        Image img;
        img.allocate(w + 2, h + 2);  // 1 px transparent border for clean linear filtering
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                uint8_t a = bm[y * w + x];
                uint8_t* p = img.at(x + 1, y + 1);
                p[0] = p[1] = p[2] = p[3] = a;
            }
        g.tex = gfx().texture(img, false, true);
        g.xoff = (float)xo - 1;
        g.yoff = (float)yo - 1;
        g.w = (float)w + 2;
        g.h = (float)h + 2;
    }
    if (bm) stbtt_FreeBitmap(bm, nullptr);
    return cache_[key] = g;
}

float Font::advance(uint32_t cp, uint32_t next, float size) const {
    if (cp == '\t') cp = ' ';
    if (bitmap_) {
        if (cp == ' ') return size * 0.42f;
        auto it = bglyphs_.find(foldCase(cp));
        if (it != bglyphs_.end()) {
            float k = size / cell_;
            return (it->second.ink1 - it->second.ink0 + 1) * k + size * tracking;
        }
        if (fallback) return fallback->advance(cp, 0, fallbackSize(size)) + size * tracking * 0.5f;
        return size * 0.5f;
    }
    if (!info_) return 0;
    stbtt_fontinfo* f = fi(info_);
    if (cp != ' ' && !stbtt_FindGlyphIndex(f, (int)cp)) {
        if (fallback && fallback->has(cp)) return fallback->advance(cp, 0, fallbackSize(size));
        cp = '?';
    }
    float sc = stbtt_ScaleForMappingEmToPixels(f, size * sizeScale);
    int adv, lsb;
    stbtt_GetCodepointHMetrics(f, (int)cp, &adv, &lsb);
    float a = adv * sc + size * tracking;
    if (next) a += stbtt_GetCodepointKernAdvance(f, (int)cp, (int)next) * sc;
    return a;
}

void Font::drawGlyph(uint32_t cp, float x, float baseline, float size, Color c) const {
    if (cp == ' ' || cp == '\t') return;
    float ps = gfx().pixelScale();
    if (bitmap_) {
        auto it = bglyphs_.find(foldCase(cp));
        if (it == bglyphs_.end()) {
            if (fallback) fallback->drawGlyph(cp, x, baseline, fallbackSize(size), c);
            return;
        }
        const BGlyph& g = it->second;
        float k = size / cell_;
        int pad = (slot_ - cell_) / 2;
        float sx = (float)((g.slot % cols_) * slot_), sy = (float)((g.slot / cols_) * slot_);
        RectF dst{x - (g.ink0 + pad) * k, baseline - (24 + pad) * k, slot_ * k, slot_ * k};
        // snap to physical pixels vertically so horizontal strokes stay crisp
        dst.y = std::round(dst.y * ps) / ps;
        gfx().drawRegion(atlas_, {sx, sy, (float)slot_, (float)slot_}, dst, c);
        // the strokes are ~1/25 of the size: thicken a little when they would fall under a pixel
        float stroke = k * ps;
        if (stroke < 1.1f) gfx().drawRegion(atlas_, {sx, sy, (float)slot_, (float)slot_},
                                            {dst.x + 0.6f / ps, dst.y, dst.w, dst.h}, c.fade(0.55f));
        return;
    }
    if (!info_) return;
    if (!stbtt_FindGlyphIndex(fi(info_), (int)cp)) {
        if (fallback && fallback->has(cp)) {
            fallback->drawGlyph(cp, x, baseline, fallbackSize(size), c);
            return;
        }
        cp = '?';
    }
    const TGlyph& g = tglyph(cp, size * ps);
    if (!g.tex) return;
    float px = std::round(x * ps), py = std::round(baseline * ps);
    gfx().draw(g.tex, (px + g.xoff) / ps, (py + g.yoff) / ps, g.w / ps, g.h / ps, c);
}

// ------------------------------------------------------------------ strings
float Font::width(const std::string& s, float size) const {
    if (!loaded()) return 0;
    auto cps = utf8Decode(s);
    float w = 0;
    for (size_t i = 0; i < cps.size(); i++) w += advance(cps[i], i + 1 < cps.size() ? cps[i + 1] : 0, size);
    if (bitmap_ && !cps.empty()) w -= size * tracking;  // no trailing gap
    return w;
}

float Font::draw(const std::string& s, float x, float y, float size, Color c) const {
    if (!loaded() || c.a == 0) return 0;
    auto cps = utf8Decode(s);
    float base = y + ascent(size), pen = x;
    for (size_t i = 0; i < cps.size(); i++) {
        drawGlyph(cps[i], pen, base, size, c);
        pen += advance(cps[i], i + 1 < cps.size() ? cps[i + 1] : 0, size);
    }
    return pen - x;
}

std::vector<std::string> Font::wrap(const std::string& s, float size, float maxW) const {
    std::vector<std::string> lines;
    auto flushPara = [&](const std::string& p) {
        std::string line, word;
        auto pushWord = [&]() {
            if (word.empty()) return;
            std::string cand = line.empty() ? word : line + " " + word;
            if (!line.empty() && width(cand, size) > maxW) {
                lines.push_back(line);
                line = word;
            } else line = cand;
            word.clear();
        };
        for (char ch : p) {
            if (ch == ' ') pushWord();
            else word += ch;
        }
        pushWord();
        lines.push_back(line);
    };
    size_t start = 0;
    while (true) {
        size_t nl = s.find('\n', start);
        flushPara(s.substr(start, nl == std::string::npos ? std::string::npos : nl - start));
        if (nl == std::string::npos) break;
        start = nl + 1;
    }
    return lines;
}

}  // namespace nui

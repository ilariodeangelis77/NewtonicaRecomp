// UIImage imageNamed: + CGBitmapContext replacement.
// The bundle's PNGs are Apple "CgBI" PNGs: premultiplied BGRA, raw deflate. We decode them
// directly (no un-premultiply round trip), which gives exactly the premultiplied RGBA bytes that
// CGContextDrawImage produced on the device. Standard PNGs (asset overrides) are premultiplied here.
#include "ios/Image.h"

#include <SDL3/SDL.h>

#include <cstdlib>
#include <cstring>

#include "core/FileIO.h"
#include "stb_image.h"

namespace ios {

static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static uint8_t paeth(int a, int b, int c) {
    int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c);
    if (pa <= pb && pa <= pc) return (uint8_t)a;
    if (pb <= pc) return (uint8_t)b;
    return (uint8_t)c;
}

static bool decodeCgBI(const std::vector<uint8_t>& f, ImageRGBA& out) {
    if (f.size() < 8 || memcmp(f.data(), "\x89PNG\r\n\x1a\n", 8) != 0) return false;
    size_t p = 8;
    bool cgbi = false;
    uint32_t w = 0, h = 0;
    int depth = 0, ctype = 0, interlace = 0;
    std::vector<uint8_t> idat;
    while (p + 12 <= f.size()) {
        uint32_t len = be32(&f[p]);
        const char* type = (const char*)&f[p + 4];
        const uint8_t* d = &f[p + 8];
        if (p + 12 + len > f.size()) return false;
        if (!memcmp(type, "CgBI", 4)) cgbi = true;
        else if (!memcmp(type, "IHDR", 4)) {
            w = be32(d); h = be32(d + 4); depth = d[8]; ctype = d[9]; interlace = d[12];
        } else if (!memcmp(type, "IDAT", 4)) idat.insert(idat.end(), d, d + len);
        else if (!memcmp(type, "IEND", 4)) break;
        p += 12 + len;
    }
    if (!cgbi || depth != 8 || ctype != 6 || interlace != 0 || !w || !h) return false;
    int outLen = 0;
    char* raw = stbi_zlib_decode_noheader_malloc((const char*)idat.data(), (int)idat.size(), &outLen);
    if (!raw) return false;
    const size_t stride = (size_t)w * 4;
    if ((size_t)outLen < (stride + 1) * h) { free(raw); return false; }
    out.w = (int)w; out.h = (int)h;
    out.rgba.assign(stride * h, 0);
    std::vector<uint8_t> prev(stride, 0);
    for (uint32_t y = 0; y < h; y++) {
        const uint8_t* src = (const uint8_t*)raw + y * (stride + 1);
        uint8_t* row = &out.rgba[y * stride];
        int ft = src[0];
        src++;
        for (size_t x = 0; x < stride; x++) {
            int a = x >= 4 ? row[x - 4] : 0, b = prev[x], c = x >= 4 ? prev[x - 4] : 0;
            int v = src[x];
            switch (ft) {
            case 1: v += a; break;
            case 2: v += b; break;
            case 3: v += (a + b) / 2; break;
            case 4: v += paeth(a, b, c); break;
            default: break;
            }
            row[x] = (uint8_t)v;
        }
        memcpy(prev.data(), row, stride);
    }
    free(raw);
    for (size_t i = 0; i < out.rgba.size(); i += 4) std::swap(out.rgba[i], out.rgba[i + 2]);  // BGRA -> RGBA
    out.premultiplied = true;
    return true;
}

bool loadImage(const std::string& path, ImageRGBA& out) {
    std::vector<uint8_t> f;
    if (!nt::readFile(path, f)) return false;
    if (decodeCgBI(f, out)) return true;
    int w, h, n;
    unsigned char* px = stbi_load_from_memory(f.data(), (int)f.size(), &w, &h, &n, 4);
    if (!px) return false;
    out.w = w; out.h = h;
    out.rgba.assign(px, px + (size_t)w * h * 4);
    stbi_image_free(px);
    for (size_t i = 0; i < out.rgba.size(); i += 4) {  // CGBitmapContext premultipliedLast
        unsigned a = out.rgba[i + 3];
        for (int c = 0; c < 3; c++) out.rgba[i + c] = (uint8_t)((out.rgba[i + c] * a + 127) / 255);
    }
    out.premultiplied = true;
    return true;
}

}  // namespace ios

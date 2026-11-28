#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace ios {
struct ImageRGBA {
    int w = 0, h = 0;
    std::vector<uint8_t> rgba;  // top row first
    bool premultiplied = false;
};
// CgBI (Apple) or standard PNG -> premultiplied RGBA
bool loadImage(const std::string& path, ImageRGBA& out);
}  // namespace ios

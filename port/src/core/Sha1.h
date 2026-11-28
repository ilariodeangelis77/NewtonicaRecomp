// ntcore: minimal SHA-1 (FIPS 180-4), public-domain style. Used only to locate files in iPhone
// backups (file names are SHA-1 hashes of "<domain>-<relative path>"); not for security.
#pragma once
#include <cstddef>
#include <cstdint>
#include <string>

namespace nt {
class Sha1 {
public:
    Sha1();
    void update(const void* data, size_t len);
    void final(uint8_t out[20]);
    std::string hex();  // finalizes
    static std::string hexOf(const void* data, size_t len);
    static std::string hexOf(const std::string& s) { return hexOf(s.data(), s.size()); }

private:
    void block(const uint8_t* p);
    uint32_t h_[5];
    uint8_t buf_[64];
    size_t bufLen_ = 0;
    uint64_t total_ = 0;
};
}  // namespace nt

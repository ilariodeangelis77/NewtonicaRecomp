#include "core/MachOData.h"

#include <cstring>

namespace nt {
namespace {

uint32_t le32(const uint8_t* p) { return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

bool fromSlice(const uint8_t* d, size_t size, std::vector<uint8_t>& out) {
    if (size < 28 || le32(d) != 0xFEEDFACE || le32(d + 4) != 12 /*CPU_TYPE_ARM*/) return false;
    uint32_t ncmds = le32(d + 16);
    size_t off = 28;
    for (uint32_t i = 0; i < ncmds && off + 8 <= size; i++) {
        uint32_t cmd = le32(d + off), sz = le32(d + off + 4);
        if (sz < 8 || off + sz > size) return false;
        if (cmd == 0x1 /*LC_SEGMENT*/ && sz >= 56 && memcmp(d + off + 8, "__DATA", 7) == 0) {
            uint32_t vmaddr = le32(d + off + 24), fileoff = le32(d + off + 32), filesize = le32(d + off + 36);
            if (vmaddr != kDataVmStart || filesize < kDataVmEnd - kDataVmStart) return false;
            if ((size_t)fileoff + (kDataVmEnd - kDataVmStart) > size) return false;
            out.assign(d + fileoff, d + fileoff + (kDataVmEnd - kDataVmStart));
            return true;
        }
        off += sz;
    }
    return false;
}

}  // namespace

bool extractDataSegment(const std::vector<uint8_t>& f, std::vector<uint8_t>& out) {
    if (f.size() >= 8 && be32(f.data()) == 0xCAFEBABE) {  // fat: prefer the armv6 slice
        uint32_t n = be32(f.data() + 4);
        for (int pass = 0; pass < 2; pass++)
            for (uint32_t i = 0; i < n && 8 + (i + 1) * 20 <= f.size(); i++) {
                const uint8_t* a = f.data() + 8 + i * 20;
                uint32_t cpu = be32(a), sub = be32(a + 4), off = be32(a + 8), sz = be32(a + 12);
                if (cpu != 12 || (pass == 0 && sub != 6) || (size_t)off + sz > f.size()) continue;
                if (fromSlice(f.data() + off, sz, out)) return true;
            }
        return false;
    }
    return fromSlice(f.data(), f.size(), out);
}

}  // namespace nt

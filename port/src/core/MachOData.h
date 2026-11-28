// ntcore: the original executable's initialised data (__DATA, vm 0x18000..0x21920), read at runtime
// from the user's own copy. FairPlay encryption only covers __TEXT (file 0x1000..0x17000), so this
// works with App Store (encrypted) copies as well as decrypted ones. Thin armv6 or fat binaries.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace nt {

constexpr uint32_t kDataVmStart = 0x18000;  // __DATA segment
constexpr uint32_t kDataVmEnd = 0x21920;    // start of __bss (zero-filled, not read)
// SHA-256 of that span in Newtonica 1.0 (used to tell a known version from an unknown one)
constexpr const char* kDataSha256 = "61a35567592c944266470ac0cd32982116b0ae8d5649b6d0b76ea7895a68cdd1";

// Extracts vm [kDataVmStart, kDataVmEnd) from a Mach-O file. False if not a 32-bit ARM Mach-O with
// a matching __DATA segment.
bool extractDataSegment(const std::vector<uint8_t>& file, std::vector<uint8_t>& out);

}  // namespace nt

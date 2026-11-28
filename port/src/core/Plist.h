// ntcore: property-list reader (binary "bplist00" and XML), enough for Info.plist and an iPhone
// backup's Manifest.plist. Also a tiny binary-plist writer, used by the self-tests to craft binary
// Info.plist / Manifest.plist files.
#pragma once
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace nt {

struct PlistValue {
    enum Type { Null, Bool, Int, Real, Date, String, Data, Array, Dict } type = Null;
    bool b = false;
    int64_t i = 0;
    double r = 0;
    std::string s;  // String (UTF-8), Data (raw bytes), XML Date (text)
    std::vector<PlistValue> arr;
    std::vector<std::pair<std::string, PlistValue>> dict;  // file order

    const PlistValue* get(const std::string& key) const;
    std::string str(const std::string& key) const;                 // "" unless a string
    bool boolean(const std::string& key, bool def = false) const;  // Bool, or Int != 0

    static PlistValue makeString(const std::string& s);
    static PlistValue makeBool(bool b);
    static PlistValue makeInt(int64_t i);
};

bool isBinaryPlist(const std::vector<uint8_t>& data);
// Detects the format. false (and *err) on anything malformed.
bool parsePlist(const std::vector<uint8_t>& data, PlistValue& out, std::string* err = nullptr);
// Binary plist writer (bplist00): Null/Bool/Int/Real/String/Data/Array/Dict.
std::vector<uint8_t> writeBinaryPlist(const PlistValue& root);

}  // namespace nt

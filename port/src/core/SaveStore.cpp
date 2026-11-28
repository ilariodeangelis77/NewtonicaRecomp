#include "core/SaveStore.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <ctime>
#include <filesystem>

#include "core/FileIO.h"
#include "core/Paths.h"
#include "core/Plist.h"
#include "core/Sha1.h"
#include "core/TestHooks.h"
#include "json.hpp"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace nt {
namespace fs = std::filesystem;
using ojson = nlohmann::ordered_json;

namespace {

const char* const kFileName = "newtonica102.dat";
const char* const kBackupDomainPath = "AppDomain-com.fieldsystem.newtonica-Documents/newtonica102.dat";
constexpr int kWords = (int)(SaveStore::kSize / 4);  // 169
constexpr int kKeepBackups = 5;
constexpr int kMaxScore = 99999;

// Word indices into the 676-byte struct (see SaveStore.h).
enum : int {
    W_SCORE = 0, W_HISCORE = 1, W_CONTINUE = 6,
    W_CORE = 7,  // stat
    W_CORE_AXIS = 8, W_CORE_ROT = 11, W_CORE_ROTMTX = 15, W_CORE_LIFE = 47, W_CORE_LEVEL = 48,
    W_CORE_SCORE = 49, W_CORE_COUNT = 50, W_CORE_MISS = 51,
    W_METEO_COUNT = 52, W_METEO_RADIAN = 53, W_METEO_LAUNCH = 54, W_METEO = 55, METEO_WORDS = 14,
    W_HIYOKO = 167, W_CAMZ = 168,
};
static_assert(W_METEO + 8 * METEO_WORDS == W_HIYOKO, "save layout");
static_assert(W_CAMZ + 1 == kWords, "save layout");

uint32_t word(const std::vector<uint8_t>& b, int i) {
    const uint8_t* p = b.data() + i * 4;
    return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24;
}
void setWord(std::vector<uint8_t>& b, int i, uint32_t v) {
    uint8_t* p = b.data() + i * 4;
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}
int32_t iword(const std::vector<uint8_t>& b, int i) { return (int32_t)word(b, i); }
float fword(const std::vector<uint8_t>& b, int i) {
    uint32_t u = word(b, i);
    float f;
    memcpy(&f, &u, 4);
    return f;
}
float bitsToFloat(uint32_t u) {
    float f;
    memcpy(&f, &u, 4);
    return f;
}
uint32_t floatToBits(float f) {
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

void setErr(std::string* err, const std::string& m) {
    if (err) *err = m;
}

std::string withSep(std::string s) {
    if (!s.empty() && s.back() != '/' && s.back() != '\\') s += '/';
    return s;
}

// <data>/Documents/ (or NEWTONICA_DOCS, the game's own test override).
std::string docsDir() {
    if (const char* d = testEnv("NEWTONICA_DOCS")) return withSep(d);
    return Paths::data("Documents/");
}
// <data>/backups/ ; with NEWTONICA_DOCS: <docs>/../backups/ (keeps tests out of the real data folder)
std::string backupsDir() {
    if (const char* d = testEnv("NEWTONICA_DOCS")) {
        fs::path p = u8p(d);
        if (!p.has_filename()) p = p.parent_path();
        return withSep((p.parent_path() / "backups").u8string());
    }
    return Paths::data("backups/");
}

bool atomicWrite(const std::string& path, const std::vector<uint8_t>& bytes, std::string* err) {
    std::error_code ec;
    fs::create_directories(u8p(path).parent_path(), ec);
    std::string tmp = path + ".tmp";
    FILE* f = fopenU8(tmp, "wb");
    if (!f) {
        setErr(err, "Can't write " + tmp + " (no permission or the disk is full).");
        return false;
    }
    bool ok = fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    ok = (fflush(f) == 0) && ok;
    ok = (fclose(f) == 0) && ok;
    if (!ok) {
        fs::remove(u8p(tmp), ec);
        setErr(err, "Can't write " + tmp + " (the disk may be full).");
        return false;
    }
#ifdef _WIN32
    if (!MoveFileExW(u8p(tmp).c_str(), u8p(path).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        fs::remove(u8p(tmp), ec);
        setErr(err, "Can't replace " + path + " (is the game running?).");
        return false;
    }
#else
    fs::rename(u8p(tmp), u8p(path), ec);
    if (ec) {
        fs::remove(u8p(tmp), ec);
        setErr(err, "Can't replace " + path + ": " + ec.message());
        return false;
    }
#endif
    return true;
}

std::string timestamp() {
    auto now = std::chrono::system_clock::now();
    std::time_t t = std::chrono::system_clock::to_time_t(now);
    int ms = (int)(std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count() % 1000);
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    char buf[64];
    snprintf(buf, sizeof buf, "%04d%02d%02d-%02d%02d%02d-%03d", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday,
             tm.tm_hour, tm.tm_min, tm.tm_sec, ms);
    return buf;
}

// ------------------------------------------------------------------ JSON
// Shortest decimal that reads back as the same float.
double readableFloat(float f) {
    char buf[48];
    for (int prec = 1; prec <= 9; prec++) {
        snprintf(buf, sizeof buf, "%.*g", prec, (double)f);
        if ((float)strtod(buf, nullptr) == f) return strtod(buf, nullptr);
    }
    return (double)f;
}

class Codec {
public:
    Codec(bool exporting, std::vector<uint8_t>& bytes) : exp_(exporting), b_(bytes) {}
    bool ok() const { return err_.empty(); }
    bool exporting() const { return exp_; }
    const std::string& error() const { return err_; }

    void i(ojson& o, const char* key, int w, bool isUnsigned = false) {
        if (exp_) {
            if (isUnsigned) o[key] = word(b_, w);
            else o[key] = iword(b_, w);
            return;
        }
        const ojson* v = find(o, key);
        if (!v) return;
        intValue(*v, key, w, isUnsigned);
    }
    void f(ojson& o, const char* key, int w) {
        if (exp_) { o[key] = floatJson(w); return; }
        const ojson* v = find(o, key);
        if (v) floatValue(*v, key, w);
    }
    void farr(ojson& o, const char* key, int w, int n) {
        if (exp_) {
            ojson a = ojson::array();
            for (int k = 0; k < n; k++) a.push_back(floatJson(w + k));
            o[key] = a;
            return;
        }
        const ojson* v = find(o, key);
        if (!v) return;
        if (!v->is_array() || (int)v->size() != n) { fail(path(key) + " must be a list of " + std::to_string(n) + " numbers"); return; }
        for (int k = 0; k < n; k++) floatValue((*v)[k], key, w + k);
    }
    void iarr(ojson& o, const char* key, int w, int n) {
        if (exp_) {
            ojson a = ojson::array();
            for (int k = 0; k < n; k++) a.push_back(iword(b_, w + k));
            o[key] = a;
            return;
        }
        const ojson* v = find(o, key);
        if (!v) return;
        if (!v->is_array() || (int)v->size() != n) { fail(path(key) + " must be a list of " + std::to_string(n) + " numbers"); return; }
        for (int k = 0; k < n; k++) intValue((*v)[k], key, w + k, false);
    }
    // nested float matrix: rows x cols
    void fmat(ojson& o, const char* key, int w, int rows, int cols) {
        if (exp_) {
            ojson a = ojson::array();
            for (int r = 0; r < rows; r++) {
                ojson row = ojson::array();
                for (int c = 0; c < cols; c++) row.push_back(floatJson(w + r * cols + c));
                a.push_back(row);
            }
            o[key] = a;
            return;
        }
        const ojson* v = find(o, key);
        if (!v) return;
        if (!v->is_array() || (int)v->size() != rows) { fail(path(key) + " must have " + std::to_string(rows) + " rows"); return; }
        for (int r = 0; r < rows; r++) {
            const ojson& row = (*v)[r];
            if (!row.is_array() || (int)row.size() != cols) { fail(path(key) + " rows must have " + std::to_string(cols) + " numbers"); return; }
            for (int c = 0; c < cols; c++) floatValue(row[c], key, w + r * cols + c);
        }
    }
    // child object: export creates it, import requires it
    ojson* child(ojson& o, const char* key) {
        if (exp_) {
            o[key] = ojson::object();
            return &o[key];
        }
        if (!o.contains(key) || !o[key].is_object()) { fail("missing object " + path(key)); return nullptr; }
        return &o[key];
    }
    void push(const std::string& p) { prefix_.push_back(p); }
    void pop() { prefix_.pop_back(); }
    void fail(const std::string& m) {
        if (err_.empty()) err_ = m;
    }

private:
    std::string path(const char* key) const {
        std::string s;
        for (const auto& p : prefix_) s += p + ".";
        return s + key;
    }
    const ojson* find(ojson& o, const char* key) {
        if (!o.contains(key)) { fail("missing field " + path(key)); return nullptr; }
        return &o[key];
    }
    ojson floatJson(int w) {
        uint32_t u = word(b_, w);
        float fv = bitsToFloat(u);
        char hex[16];
        snprintf(hex, sizeof hex, "0x%08x", u);
        ojson v = ojson::object();
        if (std::isfinite(fv)) v["value"] = readableFloat(fv);
        else v["value"] = nullptr;
        v["bits"] = hex;
        return v;
    }
    void intValue(const ojson& v, const char* key, int w, bool isUnsigned) {
        if (!v.is_number_integer()) { fail(path(key) + " must be a whole number"); return; }
        if (isUnsigned) {
            if (v.is_number_unsigned() && v.get<uint64_t>() <= 0xffffffffull) setWord(b_, w, (uint32_t)v.get<uint64_t>());
            else if (v.get<int64_t>() >= INT32_MIN && v.get<int64_t>() <= INT32_MAX) setWord(b_, w, (uint32_t)(int32_t)v.get<int64_t>());
            else fail(path(key) + " is out of range");
        } else {
            int64_t x = v.get<int64_t>();
            if (x < INT32_MIN || x > INT32_MAX) { fail(path(key) + " is out of range"); return; }
            setWord(b_, w, (uint32_t)(int32_t)x);
        }
    }
    // {"value": x, "bits": "0x..."}: bits are exact; an edited value (no longer matching bits) wins.
    // A bare number or a "0x..." string is accepted too.
    void floatValue(const ojson& v, const char* key, int w) {
        auto parseBits = [&](const ojson& s, uint32_t& out) {
            if (!s.is_string()) return false;
            std::string t = s.get<std::string>();
            char* end = nullptr;
            unsigned long long x = strtoull(t.c_str(), &end, 16);
            if (t.empty() || *end || x > 0xffffffffull) return false;
            out = (uint32_t)x;
            return true;
        };
        uint32_t bits;
        if (v.is_number()) { setWord(b_, w, floatToBits((float)v.get<double>())); return; }
        if (v.is_string()) {
            if (!parseBits(v, bits)) { fail(path(key) + ": bad bit pattern"); return; }
            setWord(b_, w, bits);
            return;
        }
        if (!v.is_object()) { fail(path(key) + " must be a number"); return; }
        bool hasBits = v.contains("bits") && parseBits(v["bits"], bits);
        if (v.contains("bits") && !hasBits) { fail(path(key) + ".bits is not a hex bit pattern"); return; }
        bool hasValue = v.contains("value") && v["value"].is_number();
        if (hasBits && (!hasValue || (float)v["value"].get<double>() == bitsToFloat(bits))) setWord(b_, w, bits);
        else if (hasValue) setWord(b_, w, floatToBits((float)v["value"].get<double>()));
        else if (hasBits) setWord(b_, w, bits);
        else fail(path(key) + " needs \"value\" or \"bits\"");
    }

    bool exp_;
    std::vector<uint8_t>& b_;
    std::string err_;
    std::vector<std::string> prefix_;
};

// The whole layout, once, for both directions.
void walk(Codec& c, ojson& root) {
    c.i(root, "score", W_SCORE);
    c.iarr(root, "hiscore", W_HISCORE, 5);
    c.i(root, "iscontinue", W_CONTINUE);
    if (ojson* core = c.child(root, "core")) {
        c.push("core");
        c.i(*core, "stat", W_CORE, true);
        c.farr(*core, "axis", W_CORE_AXIS, 3);
        c.fmat(*core, "rot", W_CORE_ROT, 2, 2);
        c.fmat(*core, "rotMtx", W_CORE_ROTMTX, 2, 16);
        c.f(*core, "life", W_CORE_LIFE);
        c.i(*core, "level", W_CORE_LEVEL);
        c.i(*core, "score", W_CORE_SCORE);
        c.i(*core, "count", W_CORE_COUNT);
        c.i(*core, "miss", W_CORE_MISS);
        c.pop();
    }
    if (ojson* me = c.child(root, "meteo")) {
        c.push("meteo");
        c.i(*me, "count", W_METEO_COUNT);
        c.f(*me, "radian", W_METEO_RADIAN);
        c.i(*me, "launch", W_METEO_LAUNCH);
        ojson* list = nullptr;
        ojson exported = ojson::array();
        bool exporting = c.exporting();
        if (exporting) list = &exported;
        else if (me->contains("meteo") && (*me)["meteo"].is_array() && (*me)["meteo"].size() == 8) list = &(*me)["meteo"];
        else c.fail("meteo.meteo must be a list of 8 objects");
        for (int k = 0; list && k < 8; k++) {
            int w = W_METEO + k * METEO_WORDS;
            if (exporting) list->push_back(ojson::object());
            ojson& m = (*list)[k];
            if (!m.is_object()) { c.fail("meteo.meteo[" + std::to_string(k) + "] must be an object"); break; }
            c.push("meteo[" + std::to_string(k) + "]");
            c.i(m, "stat", w, true);
            c.i(m, "type", w + 1, true);
            c.f(m, "dist", w + 2);
            c.f(m, "spd", w + 3);
            c.farr(m, "pos", w + 4, 3);
            c.farr(m, "axis", w + 7, 3);
            c.farr(m, "rot", w + 10, 3);
            c.f(m, "size", w + 13);
            c.pop();
        }
        if (exporting) (*me)["meteo"] = exported;
        c.pop();
    }
    c.i(root, "hiyoko", W_HIYOKO);
    c.f(root, "camz", W_CAMZ);
}

bool bytesFromJson(const std::vector<uint8_t>& text, std::vector<uint8_t>& out, std::string* err) {
    ojson j = ojson::parse(text.begin(), text.end(), nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        setErr(err, "This .json file can't be read (it is not valid JSON).");
        return false;
    }
    if (j.value("format", std::string()) != "newtonica-save") {
        setErr(err, "This .json file is not a Newtonica save export (no \"format\": \"newtonica-save\").");
        return false;
    }
    out.assign(SaveStore::kSize, 0);
    Codec c(false, out);
    walk(c, j);
    if (!c.ok()) {
        setErr(err, "The save export is incomplete or damaged: " + c.error() + ".");
        return false;
    }
    return true;
}

// Puts every innermost object/array ({"value": 1.0, "bits": "0x3f800000"}, [100, 0, 0, 0, 0]) on one
// line, so the indented export stays readable.
std::string compactLeaves(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    auto copyString = [&](size_t& i, std::string& dst) {  // s[i] == '"'
        dst += s[i++];
        while (i < s.size()) {
            char c = s[i++];
            dst += c;
            if (c == '\\' && i < s.size()) dst += s[i++];
            else if (c == '"') break;
        }
    };
    for (size_t i = 0; i < s.size();) {
        char c = s[i];
        if (c == '"') { copyString(i, out); continue; }
        if (c == '{' || c == '[') {
            char close = c == '{' ? '}' : ']';
            size_t j = i + 1;
            bool nested = false, inStr = false;
            for (; j < s.size(); j++) {
                char d = s[j];
                if (inStr) {
                    if (d == '\\') j++;
                    else if (d == '"') inStr = false;
                    continue;
                }
                if (d == '"') inStr = true;
                else if (d == '{' || d == '[') { nested = true; break; }
                else if (d == '}' || d == ']') break;
            }
            if (!nested && j < s.size() && s[j] == close) {
                std::string inner;
                for (size_t k = i + 1; k < j;) {
                    if (s[k] == '"') { copyString(k, inner); continue; }
                    if (s[k] == '\n') {
                        while (k + 1 < j && s[k + 1] == ' ') k++;
                        if (!inner.empty()) inner += ' ';
                        k++;
                        continue;
                    }
                    inner += s[k++];
                }
                while (!inner.empty() && inner.back() == ' ') inner.pop_back();
                out += c;
                out += inner;
                out += close;
                i = j + 1;
                continue;
            }
        }
        out += c;
        i++;
    }
    return out;
}

bool looksLikeJson(const std::vector<uint8_t>& d) {
    for (uint8_t c : d) {
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') continue;
        if (c == 0xEF) continue;  // UTF-8 BOM bytes
        if (c == 0xBB || c == 0xBF) continue;
        return c == '{';
    }
    return false;
}

std::vector<std::string> listBackups() {
    std::vector<std::string> v;
    std::error_code ec;
    std::string dir = backupsDir();
    for (auto it = fs::directory_iterator(u8p(dir), ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
        std::string n = it->path().filename().u8string();
        if (n.rfind("newtonica102-", 0) == 0 && n.size() > 4 && n.compare(n.size() - 4, 4, ".dat") == 0)
            v.push_back(it->path().u8string());
    }
    std::sort(v.begin(), v.end(), [](const std::string& a, const std::string& b) { return a > b; });  // newest first
    return v;
}

bool readCurrentRaw(std::vector<uint8_t>& bytes, std::string* err) {
    return SaveStore::read(SaveStore::path(), bytes, err);
}

}  // namespace

// ==================================================================== SaveStore

std::string SaveStore::path() { return docsDir() + kFileName; }

bool SaveStore::read(const std::string& file, std::vector<uint8_t>& out, std::string* err) {
    out.clear();
    if (!fileExists(file)) {
        setErr(err, "There is no save file yet (" + file + ").");
        return false;
    }
    if (!readFile(file, out)) {
        setErr(err, "Can't read " + file + " (permission denied or in use).");
        return false;
    }
    if (out.size() != kSize) {
        setErr(err, "This file has " + std::to_string(out.size()) +
                        " bytes; a Newtonica save (newtonica102.dat) has exactly 676.");
        return false;
    }
    return true;
}

SaveInfo SaveStore::parse(const std::vector<uint8_t>& b) {
    SaveInfo s;
    if (b.size() != kSize) {
        s.error = "The save has " + std::to_string(b.size()) + " bytes; a Newtonica save has exactly 676.";
        return s;
    }
    s.score = iword(b, W_SCORE);
    for (int i = 0; i < 5; i++) s.hiscore[i] = iword(b, W_HISCORE + i);
    int cont = iword(b, W_CONTINUE);
    s.suspended = cont == 1;
    s.level = iword(b, W_CORE_LEVEL);
    s.coreScore = iword(b, W_CORE_SCORE);
    s.count = iword(b, W_CORE_COUNT);
    s.miss = iword(b, W_CORE_MISS);
    s.life = fword(b, W_CORE_LIFE);
    s.camz = fword(b, W_CAMZ);
    s.hiyoko = iword(b, W_HIYOKO);

    auto bad = [&](const std::string& m) {
        s.error = m;
        return s;
    };
    auto scoreOk = [](int v) { return v >= 0 && v <= kMaxScore; };
    if (!scoreOk(s.score)) return bad("The last score (" + std::to_string(s.score) + ") is not between 0 and 99999.");
    for (int i = 0; i < 5; i++)
        if (!scoreOk(s.hiscore[i]))
            return bad("High score " + std::to_string(i + 1) + " (" + std::to_string(s.hiscore[i]) +
                       ") is not between 0 and 99999.");
    for (int i = 0; i < 4; i++)
        if (s.hiscore[i] < s.hiscore[i + 1])
            return bad("The high scores are not in descending order (" + std::to_string(s.hiscore[i]) + " before " +
                       std::to_string(s.hiscore[i + 1]) + ").");
    if (cont != 0 && cont != 1) return bad("The \"suspended game\" flag has an impossible value (" + std::to_string(cont) + ").");
    if (s.suspended) {
        // Only a suspended game's core/meteor block is used by the game (otherwise it is stale).
        if (s.level < 1 || s.level > 99) return bad("The suspended game's level (" + std::to_string(s.level) + ") is not between 1 and 99.");
        if (!scoreOk(s.coreScore)) return bad("The suspended game's score (" + std::to_string(s.coreScore) + ") is not between 0 and 99999.");
        if (s.count < 0 || s.miss < 0) return bad("The suspended game's hit counters are negative.");
        if (s.hiyoko < 0) return bad("The suspended game's chick counter is negative.");
        if (!std::isfinite(s.life) || std::fabs(s.life) > 1000.0f) return bad("The suspended game's life value is impossible.");
        for (int w = W_CORE_AXIS; w < W_CORE_LIFE; w++)
            if (!std::isfinite(fword(b, w))) return bad("The suspended game's core data contains an invalid number.");
        if (!std::isfinite(fword(b, W_METEO_RADIAN))) return bad("The suspended game's meteor data contains an invalid number.");
        for (int k = 0; k < 8; k++)
            for (int w = 2; w < METEO_WORDS; w++)
                if (!std::isfinite(fword(b, W_METEO + k * METEO_WORDS + w)))
                    return bad("The suspended game's meteor data contains an invalid number.");
        if (!std::isfinite(s.camz) || std::fabs(s.camz) > 10000.0f) return bad("The suspended game's camera zoom is impossible.");
    }
    s.valid = true;
    return s;
}

SaveInfo SaveStore::current() {
    std::vector<uint8_t> b;
    std::string err;
    if (!read(path(), b, &err)) {
        SaveInfo s;
        s.error = err;
        return s;
    }
    return parse(b);
}

bool SaveStore::write(const std::vector<uint8_t>& bytes, std::string* err) {
    SaveInfo s = parse(bytes);
    if (!s.valid) {
        setErr(err, "Not a valid Newtonica save: " + s.error);
        return false;
    }
    backup();
    if (!atomicWrite(path(), bytes, err)) return false;
    SDL_Log("save: wrote %s (hiscore %d, suspended %d)", path().c_str(), s.hiscore[0], (int)s.suspended);
    return true;
}

std::string SaveStore::backup() {
    std::string src = path();
    std::vector<uint8_t> cur;
    if (!fileExists(src) || !readFile(src, cur) || cur.empty()) return "";
    std::vector<std::string> existing = listBackups();
    if (!existing.empty()) {
        std::vector<uint8_t> last;
        if (readFile(existing[0], last) && last == cur) return existing[0];  // unchanged since the last backup
    }
    std::string dir = backupsDir();
    makeDirs(dir);
    // newtonica102-YYYYMMDD-HHMMSS-mmm-NN.dat: names sort chronologically (NN orders same-millisecond backups)
    std::string base = dir + "newtonica102-" + timestamp() + "-";
    std::string file;
    for (int n = 0; n < 100; n++) {
        char seq[8];
        snprintf(seq, sizeof seq, "%02d", n);
        file = base + seq + ".dat";
        if (!fileExists(file)) break;
    }
    if (!atomicWrite(file, cur, nullptr)) return "";
    std::vector<std::string> all = listBackups();
    std::error_code ec;
    for (size_t i = kKeepBackups; i < all.size(); i++) fs::remove(u8p(all[i]), ec);
    SDL_Log("save: backup %s", file.c_str());
    return file;
}

std::vector<std::string> SaveStore::backups() { return listBackups(); }

bool SaveStore::restore(const std::string& backupFile, std::string* err) {
    std::vector<uint8_t> b;
    if (!read(backupFile, b, err)) return false;
    return write(b, err);
}

bool SaveStore::exportJson(const std::string& file, std::string* err) {
    std::vector<uint8_t> b;
    if (!readCurrentRaw(b, err)) return false;
    ojson j = ojson::object();
    j["format"] = "newtonica-save";
    j["formatVersion"] = 1;
    j["note"] = "Newtonica newtonica102.dat (676 bytes). Floats: \"bits\" is the exact IEEE-754 pattern, "
                "\"value\" is readable; edit \"value\" to change one. Import with the launcher or ntsave.";
    SaveInfo s = parse(b);
    j["summary"] = {{"valid", s.valid}, {"suspendedGame", s.suspended}, {"bestScore", s.hiscore[0]}};
    Codec c(true, b);
    walk(c, j);
    std::string text = compactLeaves(j.dump(1)) + "\n";
    std::vector<uint8_t> out(text.begin(), text.end());
    return atomicWrite(file, out, err);
}

bool SaveStore::importFile(const std::string& file, std::string* err) {
    std::vector<uint8_t> raw, bytes;
    if (!fileExists(file)) {
        setErr(err, "File not found: " + file);
        return false;
    }
    if (!readFile(file, raw)) {
        setErr(err, "Can't read " + file + " (permission denied or in use).");
        return false;
    }
    if (looksLikeJson(raw)) {
        if (!bytesFromJson(raw, bytes, err)) return false;
    } else if (raw.size() != kSize) {
        setErr(err, "This file has " + std::to_string(raw.size()) +
                        " bytes; a Newtonica save (newtonica102.dat) has exactly 676.");
        return false;
    } else {
        bytes = raw;
    }
    if (!write(bytes, err)) return false;
    SDL_Log("save: imported %s", file.c_str());
    return true;
}

bool SaveStore::clearHighScores(std::string* err) {
    std::vector<uint8_t> b;
    if (!fileExists(path())) return true;  // nothing to clear
    if (!readCurrentRaw(b, err)) return false;
    setWord(b, W_SCORE, 0);
    for (int i = 0; i < 5; i++) setWord(b, W_HISCORE + i, 0);
    return write(b, err);
}

bool SaveStore::discardSuspended(std::string* err) {
    std::vector<uint8_t> b;
    if (!fileExists(path())) return true;
    if (!readCurrentRaw(b, err)) return false;
    if (iword(b, W_CONTINUE) == 0) return true;
    setWord(b, W_CONTINUE, 0);  // the game itself leaves the stale core/meteor block in place too
    return write(b, err);
}

std::string SaveStore::findTouchHLESave(const std::string& touchhleDir) {
    std::vector<fs::path> roots;
    if (!touchhleDir.empty()) {
        fs::path d = u8p(touchhleDir);
        roots.push_back(d / "touchHLE_sandbox");
        roots.push_back(d);
    } else {
        fs::path d = u8p(Paths::exeDir());
        if (!d.has_filename()) d = d.parent_path();
        for (int i = 0; i < 4 && !d.empty(); i++) {
            roots.push_back(d / "_ext" / "touchHLE" / "touchHLE_sandbox");
            roots.push_back(d / "touchHLE" / "touchHLE_sandbox");
            roots.push_back(d / "touchHLE_sandbox");
            if (d.parent_path() == d) break;
            d = d.parent_path();
        }
    }
    for (const auto& root : roots) {
        std::error_code ec;
        if (!fs::is_directory(root, ec)) continue;
        std::string best;
        int bestScore = -1;
        fs::file_time_type bestTime{};
        for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
             !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
            if (it.depth() > 6) { it.disable_recursion_pending(); continue; }
            std::error_code e2;
            if (!it->is_regular_file(e2) || it->path().filename() != kFileName) continue;
            if (it->path().parent_path().filename() != "Documents") continue;
            std::string p = it->path().u8string();
            std::string l = p;
            std::transform(l.begin(), l.end(), l.begin(), ::tolower);
            int score = l.find("newtonica") != std::string::npos ? 1 : 0;
            auto t = fs::last_write_time(it->path(), e2);
            if (score > bestScore || (score == bestScore && t > bestTime)) {
                best = p;
                bestScore = score;
                bestTime = t;
            }
        }
        if (!best.empty()) return best;
    }
    return "";
}

std::string SaveStore::backupFileName() { return Sha1::hexOf(std::string(kBackupDomainPath)); }

std::string SaveStore::findInIPhoneBackup(const std::string& backupDir, std::string* err) {
    const std::string name = backupFileName();
    auto isBackup = [](const fs::path& d) {
        std::error_code ec;
        for (const char* f : {"Manifest.plist", "Manifest.db", "Manifest.mbdb", "Status.plist", "Info.plist"})
            if (fs::is_regular_file(d / f, ec)) return true;
        return false;
    };
    enum Result { Found, Encrypted, Missing };
    auto checkOne = [&](const fs::path& d, std::string& out) {
        std::vector<uint8_t> m;
        PlistValue pl;
        if (readFile((d / "Manifest.plist").u8string(), m) && parsePlist(m, pl) && pl.boolean("IsEncrypted"))
            return Encrypted;
        std::error_code ec;
        for (fs::path p : {d / name.substr(0, 2) / name, d / name, d / (name + ".mddata")})
            if (fs::is_regular_file(p, ec)) {
                out = p.u8string();
                return Found;
            }
        return Missing;
    };

    std::vector<fs::path> roots;
    if (!backupDir.empty()) {
        roots.push_back(u8p(backupDir));
    } else {
        if (const char* a = SDL_getenv("APPDATA")) roots.push_back(u8p(a) / "Apple Computer" / "MobileSync" / "Backup");
        if (const char* u = SDL_getenv("USERPROFILE")) roots.push_back(u8p(u) / "Apple" / "MobileSync" / "Backup");
        if (const char* h = SDL_getenv("HOME"))
            roots.push_back(u8p(h) / "Library" / "Application Support" / "MobileSync" / "Backup");
    }
    bool anyBackup = false, anyEncrypted = false;
    for (const auto& root : roots) {
        std::error_code ec;
        if (!fs::is_directory(root, ec)) continue;
        std::vector<fs::path> dirs;
        if (isBackup(root)) {
            dirs.push_back(root);
        } else {
            // the MobileSync/Backup folder itself: one subfolder per device backup, newest first
            std::vector<std::pair<fs::file_time_type, fs::path>> subs;
            for (auto it = fs::directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
                 !ec && it != fs::directory_iterator(); it.increment(ec)) {
                std::error_code e2;
                if (it->is_directory(e2) && isBackup(it->path()))
                    subs.emplace_back(fs::last_write_time(it->path(), e2), it->path());
            }
            std::sort(subs.begin(), subs.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
            for (auto& s : subs) dirs.push_back(s.second);
        }
        for (const auto& d : dirs) {
            anyBackup = true;
            std::string out;
            Result r = checkOne(d, out);
            if (r == Found) return out;
            if (r == Encrypted) anyEncrypted = true;
        }
    }
    if (anyEncrypted)
        setErr(err, "This iPhone backup is encrypted, so the save can't be read. In iTunes/Finder, turn off "
                    "\"Encrypt local backup\", back up again, then try again.");
    else if (anyBackup)
        setErr(err, "Newtonica's save is not in this backup. Newtonica must be installed on the device when the "
                    "backup is made (and it must have been played once).");
    else if (backupDir.empty())
        setErr(err, "No iPhone backups were found on this computer. Back up the device with iTunes/Finder "
                    "(unencrypted), then try again, or select the backup folder.");
    else
        setErr(err, "This folder is not an iPhone backup (no Manifest.plist / Manifest.db). Select a folder "
                    "inside MobileSync\\Backup.");
    return "";
}

}  // namespace nt

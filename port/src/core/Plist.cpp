#include "core/Plist.h"

#include <cstdlib>
#include <cstring>

namespace nt {

const PlistValue* PlistValue::get(const std::string& key) const {
    for (const auto& kv : dict)
        if (kv.first == key) return &kv.second;
    return nullptr;
}
std::string PlistValue::str(const std::string& key) const {
    const PlistValue* v = get(key);
    return v && v->type == String ? v->s : std::string();
}
bool PlistValue::boolean(const std::string& key, bool def) const {
    const PlistValue* v = get(key);
    if (!v) return def;
    if (v->type == Bool) return v->b;
    if (v->type == Int) return v->i != 0;
    if (v->type == String) return v->s == "true" || v->s == "YES" || v->s == "1";
    return def;
}
PlistValue PlistValue::makeString(const std::string& s) {
    PlistValue v;
    v.type = String;
    v.s = s;
    return v;
}
PlistValue PlistValue::makeBool(bool b) {
    PlistValue v;
    v.type = Bool;
    v.b = b;
    return v;
}
PlistValue PlistValue::makeInt(int64_t i) {
    PlistValue v;
    v.type = Int;
    v.i = i;
    return v;
}

namespace {

void appendUtf8(std::string& o, uint32_t cp) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 63)); }
    else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
    else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 63)); o += (char)(0x80 | ((cp >> 6) & 63)); o += (char)(0x80 | (cp & 63)); }
}

// ---------------------------------------------------------------- binary reader
class BReader {
public:
    explicit BReader(const std::vector<uint8_t>& d) : d_(d) {}
    bool parse(PlistValue& out, std::string& err) {
        if (d_.size() < 40 || memcmp(d_.data(), "bplist00", 8) != 0) { err = "not a binary plist"; return false; }
        const uint8_t* t = d_.data() + d_.size() - 32;
        offSize_ = t[6];
        refSize_ = t[7];
        numObj_ = be(t + 8, 8);
        uint64_t top = be(t + 16, 8);
        tableOff_ = be(t + 24, 8);
        if (!offSize_ || offSize_ > 8 || !refSize_ || refSize_ > 8 || numObj_ == 0 || numObj_ > d_.size() ||
            tableOff_ > d_.size() - 32 || numObj_ * offSize_ > d_.size() - 32 - tableOff_) {
            err = "damaged binary plist (bad trailer)";
            return false;
        }
        if (!obj(top, out, 0)) { err = "damaged binary plist"; return false; }
        return true;
    }

private:
    uint64_t be(const uint8_t* p, int n) const {
        uint64_t v = 0;
        for (int i = 0; i < n; i++) v = v << 8 | p[i];
        return v;
    }
    bool offsetOf(uint64_t ref, uint64_t& off) const {
        if (ref >= numObj_) return false;
        off = be(&d_[tableOff_ + ref * offSize_], offSize_);
        return off < tableOff_;
    }
    bool count(uint64_t& pos, uint8_t low, uint64_t& n) const {
        if (low != 0xF) { n = low; return true; }
        if (pos >= d_.size()) return false;
        uint8_t m = d_[pos++];
        if ((m >> 4) != 1 || (m & 0xF) > 3) return false;
        int bytes = 1 << (m & 0xF);
        if (pos + bytes > d_.size()) return false;
        n = be(&d_[pos], bytes);
        pos += bytes;
        return true;
    }
    bool fits(uint64_t pos, uint64_t n, uint64_t unit) const {
        return n <= d_.size() / unit && pos + n * unit <= d_.size();
    }
    bool obj(uint64_t ref, PlistValue& v, int depth) const {
        uint64_t pos;
        if (depth > 64 || !offsetOf(ref, pos)) return false;
        uint8_t m = d_[pos++];
        uint8_t hi = m >> 4, low = m & 0xF;
        uint64_t n = 0;
        switch (hi) {
            case 0x0:
                if (low == 8 || low == 9) { v.type = PlistValue::Bool; v.b = low == 9; }
                else v.type = PlistValue::Null;
                return true;
            case 0x1: {
                if (low > 4) return false;
                int bytes = 1 << low;
                if (pos + bytes > d_.size()) return false;
                v.type = PlistValue::Int;
                v.i = bytes == 16 ? (int64_t)be(&d_[pos + 8], 8) : (int64_t)be(&d_[pos], bytes);
                return true;
            }
            case 0x2: {
                if (low != 2 && low != 3) return false;
                int bytes = 1 << low;
                if (pos + bytes > d_.size()) return false;
                uint64_t raw = be(&d_[pos], bytes);
                v.type = PlistValue::Real;
                if (bytes == 4) { uint32_t r32 = (uint32_t)raw; float f; memcpy(&f, &r32, 4); v.r = f; }
                else { double dd; memcpy(&dd, &raw, 8); v.r = dd; }
                return true;
            }
            case 0x3: {
                if (pos + 8 > d_.size()) return false;
                uint64_t raw = be(&d_[pos], 8);
                double dd;
                memcpy(&dd, &raw, 8);
                v.type = PlistValue::Date;
                v.r = dd;
                return true;
            }
            case 0x4:
            case 0x5:
                if (!count(pos, low, n) || !fits(pos, n, 1)) return false;
                v.type = hi == 4 ? PlistValue::Data : PlistValue::String;
                v.s.assign((const char*)&d_[pos], (size_t)n);
                return true;
            case 0x6: {
                if (!count(pos, low, n) || !fits(pos, n, 2)) return false;
                v.type = PlistValue::String;
                for (uint64_t i = 0; i < n; i++) {
                    uint32_t u = (uint32_t)d_[pos + 2 * i] << 8 | d_[pos + 2 * i + 1];
                    if (u >= 0xD800 && u < 0xDC00 && i + 1 < n) {
                        uint32_t l = (uint32_t)d_[pos + 2 * i + 2] << 8 | d_[pos + 2 * i + 3];
                        if (l >= 0xDC00 && l < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (l - 0xDC00); i++; }
                    }
                    appendUtf8(v.s, u);
                }
                return true;
            }
            case 0x8:  // UID (keyed archives)
                if (pos + low + 1 > d_.size()) return false;
                v.type = PlistValue::Int;
                v.i = (int64_t)be(&d_[pos], low + 1);
                return true;
            case 0xA:
            case 0xC:  // set: read like an array
                if (!count(pos, low, n) || !fits(pos, n, refSize_)) return false;
                v.type = PlistValue::Array;
                for (uint64_t i = 0; i < n; i++) {
                    PlistValue e;
                    if (!obj(be(&d_[pos + i * refSize_], refSize_), e, depth + 1)) return false;
                    v.arr.push_back(std::move(e));
                }
                return true;
            case 0xD:
                if (!count(pos, low, n) || !fits(pos, n, 2ull * refSize_)) return false;
                v.type = PlistValue::Dict;
                for (uint64_t i = 0; i < n; i++) {
                    PlistValue k, e;
                    if (!obj(be(&d_[pos + i * refSize_], refSize_), k, depth + 1)) return false;
                    if (!obj(be(&d_[pos + (n + i) * refSize_], refSize_), e, depth + 1)) return false;
                    v.dict.emplace_back(k.s, std::move(e));
                }
                return true;
            default:
                return false;
        }
    }
    const std::vector<uint8_t>& d_;
    int offSize_ = 0, refSize_ = 0;
    uint64_t numObj_ = 0, tableOff_ = 0;
};

// ---------------------------------------------------------------- XML reader
class XReader {
public:
    explicit XReader(const std::vector<uint8_t>& d) : s_(d.begin(), d.end()) {}
    bool parse(PlistValue& out, std::string& err) {
        size_t pl = s_.find("<plist");
        if (pl == std::string::npos) { err = "not a property list"; return false; }
        size_t gt = s_.find('>', pl);
        if (gt == std::string::npos) { err = "damaged XML plist"; return false; }
        p_ = gt + 1;
        std::string tag;
        if (!nextTag(tag) || !value(tag, out, 0)) { err = "damaged XML plist"; return false; }
        return true;
    }

private:
    // Next element tag (skips text, comments, <?..?>, <!..>). "/x" for closing tags, "x/" for empty ones.
    bool nextTag(std::string& tag) {
        for (;;) {
            size_t lt = s_.find('<', p_);
            if (lt == std::string::npos || lt + 1 >= s_.size()) return false;
            if (s_.compare(lt, 4, "<!--") == 0) {
                size_t e = s_.find("-->", lt + 4);
                if (e == std::string::npos) return false;
                p_ = e + 3;
                continue;
            }
            size_t gt = s_.find('>', lt);
            if (gt == std::string::npos) return false;
            p_ = gt + 1;
            if (s_[lt + 1] == '?' || s_[lt + 1] == '!') continue;
            tag = s_.substr(lt + 1, gt - lt - 1);
            bool selfClose = !tag.empty() && tag.back() == '/';
            if (selfClose) tag.pop_back();
            size_t sp = tag.find_first_of(" \t\r\n");
            if (sp != std::string::npos) tag.resize(sp);
            if (selfClose) tag += '/';
            return true;
        }
    }
    bool text(const std::string& name, std::string& out) {
        std::string close = "</" + name + ">";
        size_t e = s_.find(close, p_);
        if (e == std::string::npos) return false;
        out = unescape(s_.substr(p_, e - p_));
        p_ = e + close.size();
        return true;
    }
    static std::string unescape(const std::string& s) {
        std::string o;
        for (size_t i = 0; i < s.size(); i++) {
            if (s[i] != '&') { o += s[i]; continue; }
            size_t e = s.find(';', i);
            if (e == std::string::npos) { o += s[i]; continue; }
            std::string ent = s.substr(i + 1, e - i - 1);
            if (ent == "amp") o += '&';
            else if (ent == "lt") o += '<';
            else if (ent == "gt") o += '>';
            else if (ent == "quot") o += '"';
            else if (ent == "apos") o += '\'';
            else if (ent.size() > 1 && ent[0] == '#')
                appendUtf8(o, (uint32_t)strtoul(ent.c_str() + (ent[1] == 'x' ? 2 : 1), nullptr, ent[1] == 'x' ? 16 : 10));
            else o += s.substr(i, e - i + 1);
            i = e;
        }
        return o;
    }
    static std::string base64(const std::string& in) {
        std::string out;
        uint32_t acc = 0;
        int bits = 0;
        for (char c : in) {
            int v;
            if (c >= 'A' && c <= 'Z') v = c - 'A';
            else if (c >= 'a' && c <= 'z') v = c - 'a' + 26;
            else if (c >= '0' && c <= '9') v = c - '0' + 52;
            else if (c == '+') v = 62;
            else if (c == '/') v = 63;
            else continue;
            acc = acc << 6 | (uint32_t)v;
            bits += 6;
            if (bits >= 8) { bits -= 8; out += (char)((acc >> bits) & 0xFF); }
        }
        return out;
    }
    static std::string trim(const std::string& s) {
        size_t a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
        return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
    }
    bool value(const std::string& tag, PlistValue& v, int depth) {
        if (depth > 64) return false;
        if (tag == "dict/") { v.type = PlistValue::Dict; return true; }
        if (tag == "array/") { v.type = PlistValue::Array; return true; }
        if (tag == "string/") { v.type = PlistValue::String; return true; }
        if (tag == "data/") { v.type = PlistValue::Data; return true; }
        if (tag == "true/" || tag == "false/") { v.type = PlistValue::Bool; v.b = tag == "true/"; return true; }
        if (tag == "dict") {
            v.type = PlistValue::Dict;
            for (;;) {
                std::string t, key;
                if (!nextTag(t)) return false;
                if (t == "/dict") return true;
                if (t == "key/") key.clear();
                else if (t != "key" || !text("key", key)) return false;
                PlistValue e;
                if (!nextTag(t) || !value(t, e, depth + 1)) return false;
                v.dict.emplace_back(key, std::move(e));
            }
        }
        if (tag == "array") {
            v.type = PlistValue::Array;
            for (;;) {
                std::string t;
                if (!nextTag(t)) return false;
                if (t == "/array") return true;
                PlistValue e;
                if (!value(t, e, depth + 1)) return false;
                v.arr.push_back(std::move(e));
            }
        }
        std::string body;
        if (tag == "string") { v.type = PlistValue::String; return text("string", v.s); }
        if (tag == "integer") {
            v.type = PlistValue::Int;
            if (!text("integer", body)) return false;
            v.i = strtoll(trim(body).c_str(), nullptr, 10);
            return true;
        }
        if (tag == "real") {
            v.type = PlistValue::Real;
            if (!text("real", body)) return false;
            v.r = strtod(trim(body).c_str(), nullptr);
            return true;
        }
        if (tag == "date") { v.type = PlistValue::Date; return text("date", v.s); }
        if (tag == "data") {
            v.type = PlistValue::Data;
            if (!text("data", body)) return false;
            v.s = base64(body);
            return true;
        }
        return false;
    }
    std::string s_;
    size_t p_ = 0;
};

// ---------------------------------------------------------------- binary writer
class BWriter {
public:
    std::vector<uint8_t> write(const PlistValue& root) {
        flatten(root);
        int refSize = nodes_.size() < 256 ? 1 : nodes_.size() < 65536 ? 2 : 4;
        out_.assign({'b', 'p', 'l', 'i', 's', 't', '0', '0'});
        std::vector<uint64_t> offsets(nodes_.size());
        for (size_t i = 0; i < nodes_.size(); i++) {
            offsets[i] = out_.size();
            emit(nodes_[i], refSize);
        }
        uint64_t tableOff = out_.size();
        int offSize = tableOff < 256 ? 1 : tableOff < 65536 ? 2 : tableOff < (1ull << 32) ? 4 : 8;
        for (uint64_t o : offsets) be(o, offSize);
        for (int i = 0; i < 6; i++) out_.push_back(0);
        out_.push_back((uint8_t)offSize);
        out_.push_back((uint8_t)refSize);
        be(nodes_.size(), 8);
        be(0, 8);  // top object = 0
        be(tableOff, 8);
        return out_;
    }

private:
    struct Node {
        const PlistValue* v = nullptr;  // null: a dict key (string in `key`)
        std::string key;
        std::vector<size_t> kids;       // array: elements; dict: keys then values
    };
    size_t flatten(const PlistValue& v) {
        size_t me = nodes_.size();
        nodes_.push_back(Node{&v, {}, {}});
        std::vector<size_t> kids;
        if (v.type == PlistValue::Array) {
            for (const auto& e : v.arr) kids.push_back(flatten(e));
        } else if (v.type == PlistValue::Dict) {
            for (const auto& kv : v.dict) {
                kids.push_back(nodes_.size());
                nodes_.push_back(Node{nullptr, kv.first, {}});
            }
            for (const auto& kv : v.dict) kids.push_back(flatten(kv.second));
        }
        nodes_[me].kids = std::move(kids);
        return me;
    }
    void be(uint64_t v, int n) {
        for (int i = n - 1; i >= 0; i--) out_.push_back((uint8_t)(v >> (8 * i)));
    }
    void marker(uint8_t hi, uint64_t n) {
        if (n < 15) { out_.push_back((uint8_t)(hi << 4 | n)); return; }
        out_.push_back((uint8_t)(hi << 4 | 0xF));
        if (n < 256) { out_.push_back(0x10); be(n, 1); }
        else if (n < 65536) { out_.push_back(0x11); be(n, 2); }
        else { out_.push_back(0x12); be(n, 4); }
    }
    void emitString(const std::string& s) {
        bool ascii = true;
        for (unsigned char c : s)
            if (c >= 0x80) ascii = false;
        if (ascii) {
            marker(5, s.size());
            out_.insert(out_.end(), s.begin(), s.end());
            return;
        }
        std::vector<uint16_t> u;  // UTF-8 -> UTF-16BE
        for (size_t i = 0; i < s.size();) {
            unsigned char c = (unsigned char)s[i];
            int len = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
            uint32_t cp = len == 1 ? c : len == 2 ? (c & 0x1F) : len == 3 ? (c & 0x0F) : (c & 0x07);
            for (int k = 1; k < len && i + k < s.size(); k++) cp = cp << 6 | ((unsigned char)s[i + k] & 0x3F);
            i += len;
            if (cp >= 0x10000) {
                cp -= 0x10000;
                u.push_back((uint16_t)(0xD800 + (cp >> 10)));
                u.push_back((uint16_t)(0xDC00 + (cp & 0x3FF)));
            } else {
                u.push_back((uint16_t)cp);
            }
        }
        marker(6, u.size());
        for (uint16_t x : u) be(x, 2);
    }
    void emit(const Node& n, int refSize) {
        if (!n.v) { emitString(n.key); return; }
        const PlistValue& v = *n.v;
        switch (v.type) {
            case PlistValue::Null: out_.push_back(0x00); break;
            case PlistValue::Bool: out_.push_back(v.b ? 0x09 : 0x08); break;
            case PlistValue::Int: out_.push_back(0x13); be((uint64_t)v.i, 8); break;
            case PlistValue::Real: { out_.push_back(0x23); uint64_t raw; memcpy(&raw, &v.r, 8); be(raw, 8); break; }
            case PlistValue::Date: { out_.push_back(0x33); uint64_t raw; memcpy(&raw, &v.r, 8); be(raw, 8); break; }
            case PlistValue::String: emitString(v.s); break;
            case PlistValue::Data: marker(4, v.s.size()); out_.insert(out_.end(), v.s.begin(), v.s.end()); break;
            case PlistValue::Array: marker(0xA, n.kids.size()); for (size_t k : n.kids) be(k, refSize); break;
            case PlistValue::Dict: marker(0xD, n.kids.size() / 2); for (size_t k : n.kids) be(k, refSize); break;
        }
    }
    std::vector<Node> nodes_;
    std::vector<uint8_t> out_;
};

}  // namespace

bool isBinaryPlist(const std::vector<uint8_t>& d) { return d.size() >= 8 && memcmp(d.data(), "bplist00", 8) == 0; }

bool parsePlist(const std::vector<uint8_t>& data, PlistValue& out, std::string* err) {
    std::string e;
    out = PlistValue{};
    bool ok = isBinaryPlist(data) ? BReader(data).parse(out, e) : XReader(data).parse(out, e);
    if (!ok) {
        out = PlistValue{};
        if (err) *err = e;
    }
    return ok;
}

std::vector<uint8_t> writeBinaryPlist(const PlistValue& root) { return BWriter().write(root); }

}  // namespace nt

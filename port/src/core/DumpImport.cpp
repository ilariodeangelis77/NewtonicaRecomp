#include "core/DumpImport.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <map>
#include <memory>
#include <set>

#include "core/FileIO.h"
#include "core/MachOData.h"
#include "core/Sha256.h"
#include "core/Manifest.inc"
namespace nt {
inline bool manifestHashMatches(const ManifestEntry& m, const std::vector<uint8_t>& data) {
    if (std::string(m.file) == "newtonica") {
        std::vector<uint8_t> seg;
        return extractDataSegment(data, seg) && Sha256::hexOf(seg.data(), seg.size()) == m.sha256;
    }
    return Sha256::hexOf(data.data(), data.size()) == m.sha256;
}
}  // namespace nt
#include "core/Paths.h"
#include "core/Plist.h"
#include "core/Sha256.h"
#include "core/Zip.h"

namespace nt {
namespace fs = std::filesystem;

static bool endsWithI(const std::string& s, const std::string& suf) {
    if (s.size() < suf.size()) return false;
    for (size_t i = 0; i < suf.size(); i++)
        if (tolower((unsigned char)s[s.size() - suf.size() + i]) != tolower((unsigned char)suf[i])) return false;
    return true;
}

// ==================================================================== simple API (used by the game)

std::vector<std::string> findDumps(const std::string& explicitPath, const std::string& exeDir) {
    std::vector<std::string> out;
    auto consider = [&](const fs::path& p) {
        std::error_code ec;
        std::string s = p.u8string();
        if (std::find(out.begin(), out.end(), s) != out.end()) return;
        if (fs::is_regular_file(p, ec) && endsWithI(s, ".ipa")) out.push_back(s);
        else if (fs::is_directory(p, ec) && endsWithI(s, ".app") && fs::exists(p / "title.png", ec)) out.push_back(s);
    };
    auto scanDir = [&](const fs::path& d, int depth) {
        std::error_code ec;
        if (!fs::is_directory(d, ec)) return;
        consider(d / "extracted" / "Payload" / "newtonica.app");
        consider(d / "Payload" / "newtonica.app");
        for (auto it = fs::directory_iterator(d, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
            std::string n = it->path().filename().u8string();
            std::string lower = n;
            std::transform(lower.begin(), lower.end(), lower.begin(), ::tolower);
            if (lower.find("newtonica") != std::string::npos) consider(it->path());
        }
        (void)depth;
    };
    if (!explicitPath.empty()) {
        std::error_code ec;
        fs::path p = u8p(explicitPath);
        if (fs::is_directory(p, ec) && !endsWithI(explicitPath, ".app")) scanDir(p, 0);
        else consider(p);
    }
    fs::path d = u8p(exeDir);
    for (int i = 0; i < 4 && !d.empty(); i++) {
        scanDir(d, i);
        if (d.parent_path() == d) break;
        d = d.parent_path();
    }
    std::error_code ec;
    scanDir(fs::current_path(ec), 0);
    return out;
}

bool assetsComplete(const std::string& assetsDir, std::vector<std::string>* missing) {
    bool ok = true;
    for (const auto& m : kManifest) {
        if (!fileExists(assetsDir + "/" + m.file)) {
            ok = false;
            if (missing) missing->push_back(m.file);
        }
    }
    return ok;
}

ImportReport importDump(const std::string& source, const std::string& assetsDir) {
    ImportReport r;
    makeDirs(assetsDir);
    auto store = [&](const ManifestEntry& m, const std::vector<uint8_t>& data) {
        if (manifestHashMatches(m, data)) r.verified++;
        else r.unknown++;
        FILE* f = fopenU8(assetsDir + "/" + m.file, "wb");
        if (!f) return false;
        bool ok = fwrite(data.data(), 1, data.size(), f) == data.size();
        fclose(f);
        if (ok) r.copied++;
        return ok;
    };
    std::error_code ec;
    if (fs::is_directory(u8p(source), ec)) {
        for (const auto& m : kManifest) {
            std::vector<uint8_t> d;
            if (!readFile(source + "/" + m.file, d)) { r.missing.push_back(m.file); continue; }
            store(m, d);
        }
    } else {
        ZipArchive z;
        if (!z.open(source)) {
            r.message = "Cannot read " + source + ": " + z.error();
            return r;
        }
        std::string prefix;
        for (const auto& e : z.entries()) {
            const std::string& n = e.name;
            if (n.rfind("Payload/", 0) == 0 && n.size() > 9 && endsWithI(n, "/title.png")) {
                prefix = n.substr(0, n.size() - strlen("title.png"));
                break;
            }
        }
        if (prefix.empty()) {
            r.message = "This archive does not contain Newtonica (" + source + ").";
            return r;
        }
        for (const auto& m : kManifest) {
            const ZipArchive::Entry* e = z.find(prefix + m.file);
            std::vector<uint8_t> d;
            if (!e || !z.read(*e, d)) { r.missing.push_back(m.file); continue; }
            store(m, d);
        }
    }
    r.ok = r.missing.empty();
    r.message = r.ok ? "Imported " + std::to_string(r.copied) + " files (" + std::to_string(r.verified) +
                           " verified, " + std::to_string(r.unknown) + " from an unknown version)."
                     : "The dump is incomplete: " + std::to_string(r.missing.size()) + " files missing.";
    SDL_Log("import: %s", r.message.c_str());
    return r;
}

// ==================================================================== launcher API

const char* toString(DumpStatus s) {
    switch (s) {
        case DumpStatus::Verified: return "Verified";
        case DumpStatus::UnknownVersion: return "UnknownVersion";
        case DumpStatus::NotNewtonica: return "NotNewtonica";
        case DumpStatus::NotAnApp: return "NotAnApp";
        case DumpStatus::Incomplete: return "Incomplete";
        case DumpStatus::Compressed: return "Compressed";
        case DumpStatus::Unreadable: return "Unreadable";
        case DumpStatus::NotFound: return "NotFound";
    }
    return "?";
}

namespace {

const char* const kBundleId = "com.fieldsystem.newtonica";
const char* const kKnownVersion = "1.0";
constexpr int kTotal = (int)(sizeof(kManifest) / sizeof(kManifest[0]));
constexpr int kMaxDepth = 3;
constexpr int kMaxVisited = 50000;  // bound the time a scan of a huge folder can take

std::string lower(std::string s) {
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}
std::string extOf(const fs::path& p) { return lower(p.extension().u8string()); }
std::string nameOf(const fs::path& p) { return p.filename().u8string(); }

std::string plural(size_t n, const char* one, const char* many) {
    return std::to_string(n) + " " + (n == 1 ? one : many);
}
std::string listSome(const std::vector<std::string>& v, size_t n = 5) {
    std::string s;
    for (size_t i = 0; i < v.size() && i < n; i++) s += (i ? ", " : "") + v[i];
    if (v.size() > n) s += " and " + std::to_string(v.size() - n) + " more";
    return s;
}

bool isArchiveExt(const std::string& x) {
    return x == ".zip" || x == ".rar" || x == ".7z" || x == ".gz" || x == ".tar" || x == ".tgz" || x == ".bz2" ||
           x == ".xz" || x == ".zipx";
}

// "Payload/<X>.app/" prefix of the top-level app in an .ipa, "" if none.
std::string ipaAppPrefix(const ZipArchive& z) {
    for (const auto& e : z.entries()) {
        const std::string& n = e.name;
        if (n.rfind("Payload/", 0) != 0) continue;
        size_t a = n.find(".app/", 8);
        if (a == std::string::npos || n.find('/', 8) != a + 4) continue;
        if (n.compare(a + 5, std::string::npos, "Info.plist") == 0) return n.substr(0, a + 5);
    }
    return "";
}

// ------------------------------------------------------------------ sources
class Source {
public:
    virtual ~Source() = default;
    virtual bool open(DumpStatus& st, std::string& err) = 0;
    virtual bool has(const std::string& rel) = 0;
    virtual bool read(const std::string& rel, std::vector<uint8_t>& out, std::string& err) = 0;
};

class IpaSource : public Source {
public:
    explicit IpaSource(std::string p) : path_(std::move(p)) {}
    bool open(DumpStatus& st, std::string& err) override {
        if (!zip_.open(path_)) {
            st = DumpStatus::Unreadable;
            err = "This .ipa is damaged or incomplete (" + zip_.error() + "). Copy it again from where you got it.";
            return false;
        }
        prefix_ = ipaAppPrefix(zip_);
        if (prefix_.empty()) {
            st = DumpStatus::NotAnApp;
            err = "This file does not contain an iOS app (no Payload/…app inside). Select Newtonica's .ipa file.";
            return false;
        }
        for (const auto& e : zip_.entries())
            if (e.name.size() > prefix_.size() && e.name.rfind(prefix_, 0) == 0 && e.name.back() != '/')
                index_.emplace(e.name.substr(prefix_.size()), &e);
        return true;
    }
    bool has(const std::string& rel) override { return index_.count(rel) > 0; }
    bool read(const std::string& rel, std::vector<uint8_t>& out, std::string& err) override {
        auto it = index_.find(rel);
        if (it == index_.end()) { err = "missing"; return false; }
        if (!zip_.read(*it->second, out)) { err = zip_.error(); return false; }
        return true;
    }

private:
    std::string path_, prefix_;
    ZipArchive zip_;
    std::map<std::string, const ZipArchive::Entry*> index_;
};

class DirSource : public Source {
public:
    explicit DirSource(std::string p) : root_(u8p(p)) {}
    bool open(DumpStatus& st, std::string& err) override {
        std::error_code ec;
        if (!fs::is_directory(root_, ec)) {
            st = DumpStatus::NotFound;
            err = "The folder \"" + root_.u8string() + "\" does not exist any more.";
            return false;
        }
        if (!fs::is_regular_file(root_ / "Info.plist", ec)) {
            st = DumpStatus::NotAnApp;
            err = "This folder has no Info.plist, so it is not a complete iOS app. Select the whole newtonica.app folder or the .ipa.";
            return false;
        }
        return true;
    }
    bool has(const std::string& rel) override {
        std::error_code ec;
        return fs::is_regular_file(root_ / u8p(rel), ec);
    }
    bool read(const std::string& rel, std::vector<uint8_t>& out, std::string& err) override {
        if (!readFile((root_ / u8p(rel)).u8string(), out)) {
            err = "permission denied or in use";
            return false;
        }
        return true;
    }

private:
    fs::path root_;
};

std::unique_ptr<Source> makeSource(const std::string& path) {
    std::error_code ec;
    if (fs::is_directory(u8p(path), ec)) return std::make_unique<DirSource>(path);
    return std::make_unique<IpaSource>(path);
}

// Reads + parses Info.plist. false: st/err set.
bool readInfo(Source& src, PlistValue& pl, DumpStatus& st, std::string& err) {
    std::vector<uint8_t> data;
    std::string rerr, perr;
    if (!src.read("Info.plist", data, rerr)) {
        st = DumpStatus::Unreadable;
        err = "The app's Info.plist can't be read (" + rerr + ").";
        return false;
    }
    if (!parsePlist(data, pl, &perr) || pl.type != PlistValue::Dict) {
        st = DumpStatus::Unreadable;
        err = "The app's Info.plist is damaged (" + (perr.empty() ? std::string("not a dictionary") : perr) +
              "). Copy the dump again.";
        return false;
    }
    return true;
}

// Bundle id without a full verification ("" if unknown). Used to rank scan candidates.
std::string peekBundleId(const std::string& path) {
    auto src = makeSource(path);
    DumpStatus st;
    std::string err;
    PlistValue pl;
    if (!src->open(st, err) || !readInfo(*src, pl, st, err)) return "";
    return pl.str("CFBundleIdentifier");
}

// ------------------------------------------------------------------ Mach-O
uint32_t rd32le(const uint8_t* p) { return (uint32_t)p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
uint32_t rd32be(const uint8_t* p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

// cryptid of LC_ENCRYPTION_INFO(_64) in one thin Mach-O slice; -1 if not a Mach-O.
int sliceCryptId(const uint8_t* d, size_t n) {
    if (n < 28) return -1;
    uint32_t magic = rd32le(d);
    size_t hdr;
    if (magic == 0xfeedface) hdr = 28;
    else if (magic == 0xfeedfacf) hdr = 32;
    else return -1;
    uint32_t ncmds = rd32le(d + 16);
    size_t off = hdr;
    for (uint32_t i = 0; i < ncmds && off + 8 <= n; i++) {
        uint32_t cmd = rd32le(d + off), size = rd32le(d + off + 4);
        if ((cmd == 0x21 || cmd == 0x2C) && off + 20 <= n) return (int)rd32le(d + off + 16);
        if (size < 8) break;
        off += size;
    }
    return 0;
}

// true when any slice is FairPlay-encrypted (cryptid != 0).
bool machoEncrypted(const std::vector<uint8_t>& d) {
    if (d.size() >= 8 && rd32be(d.data()) == 0xcafebabe) {
        uint32_t narch = rd32be(d.data() + 4);
        for (uint32_t i = 0; i < narch && i < 16 && 8 + (i + 1) * 20 <= d.size(); i++) {
            const uint8_t* a = d.data() + 8 + i * 20;
            uint32_t off = rd32be(a + 8), size = rd32be(a + 12);
            if ((uint64_t)off + size <= d.size() && sliceCryptId(d.data() + off, size) > 0) return true;
        }
        return false;
    }
    return sliceCryptId(d.data(), d.size()) > 0;
}

// ------------------------------------------------------------------ scanning
struct Candidate {
    std::string path;
    bool ipa = false;
    int score = 0;
};

struct ScanState {
    std::vector<Candidate> found;
    std::vector<std::string> archives;  // .zip/.rar/... seen (names)
    int visited = 0;
};

bool ipaLooksValid(const fs::path& p) {
    ZipArchive z;
    return z.open(p.u8string()) && !ipaAppPrefix(z).empty();
}

bool skipDirName(const std::string& n) {
    std::string l = lower(n);
    return l.empty() || l[0] == '.' || l[0] == '$' || l == "node_modules" || l == "system volume information" ||
           l == "appdata" || l == "windows" || l == "program files" || l == "program files (x86)";
}

void scanDir(const fs::path& dir, int depth, int maxDepth, ScanState& s) {
    std::error_code ec;
    if (++s.visited > kMaxVisited) return;
    if (extOf(dir) == ".app" && fs::is_regular_file(dir / "Info.plist", ec)) {
        s.found.push_back({dir.u8string(), false, 0});
        return;
    }
    std::vector<fs::directory_entry> entries;
    for (auto it = fs::directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
         !ec && it != fs::directory_iterator(); it.increment(ec)) {
        entries.push_back(*it);
        if (++s.visited > kMaxVisited) break;
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.path() < b.path(); });
    for (const auto& e : entries) {
        std::string x = extOf(e.path());
        std::error_code ec2;
        if (e.is_symlink(ec2)) continue;
        if (e.is_regular_file(ec2)) {
            if (x == ".ipa") {
                if (ipaLooksValid(e.path())) s.found.push_back({e.path().u8string(), true, 0});
            } else if (isArchiveExt(x)) {
                if (x == ".zip" && ipaLooksValid(e.path())) s.found.push_back({e.path().u8string(), true, 0});
                else s.archives.push_back(nameOf(e.path()));
            }
        } else if (e.is_directory(ec2)) {
            if (x == ".app") scanDir(e.path(), depth + 1, maxDepth, s);  // always look inside a .app
            else if (depth < maxDepth && !skipDirName(nameOf(e.path()))) scanDir(e.path(), depth + 1, maxDepth, s);
        }
    }
}

void rank(std::vector<Candidate>& c) {
    for (auto& k : c) {
        std::string name = lower(nameOf(u8p(k.path)));
        if (peekBundleId(k.path) == kBundleId) k.score += 100;
        if (name.find("newtonica") != std::string::npos) k.score += 10;
        if (k.ipa) k.score += 1;
    }
    std::stable_sort(c.begin(), c.end(), [](const Candidate& a, const Candidate& b) { return a.score > b.score; });
}

struct ScanResult {
    std::vector<Candidate> candidates;  // best first
    DumpStatus status = DumpStatus::NotFound;
    std::string message;                // when candidates is empty
};

ScanResult scanImpl(const std::string& path) {
    ScanResult r;
    std::error_code ec;
    fs::path p = u8p(path);
    if (path.empty() || !fs::exists(p, ec)) {
        r.status = DumpStatus::NotFound;
        r.message = path.empty() ? "No file or folder selected." : "Nothing found at \"" + path + "\". Check the path.";
        return r;
    }
    if (fs::is_regular_file(p, ec)) {
        std::string x = extOf(p), name = nameOf(p);
        // Info.plist (or any file) picked inside a .app folder: use the app
        if (extOf(p.parent_path()) == ".app" && fs::is_regular_file(p.parent_path() / "Info.plist", ec)) {
            r.candidates.push_back({p.parent_path().u8string(), false, 0});
            return r;
        }
        FILE* f = fopenU8(path, "rb");
        if (!f) {
            r.status = DumpStatus::Unreadable;
            r.message = "Can't read \"" + name + "\" (permission denied, or it is in use by another program).";
            return r;
        }
        fclose(f);
        bool zipSig = ZipArchive::looksLikeZip(path);
        if (zipSig && ipaLooksValid(p)) {
            r.candidates.push_back({path, true, 0});
            return r;
        }
        if (isArchiveExt(x) || (zipSig && x != ".ipa")) {
            r.status = DumpStatus::Compressed;
            std::string kind = x.empty() ? std::string("compressed archive") : x + " archive";
            if (x == ".zip") kind = ".zip";
            r.message = "This is a " + kind + " of the game, not the game itself: extract it first, or select the .ipa inside.";
            return r;
        }
        if (x == ".ipa" && zipSig) {
            ZipArchive z;
            if (!z.open(path)) {
                r.status = DumpStatus::Unreadable;
                r.message = "This .ipa is damaged or incomplete (" + z.error() + "). Copy it again from where you got it.";
            } else {
                r.status = DumpStatus::NotAnApp;
                r.message = "This .ipa does not contain an iOS app (no Payload/…app inside). Select Newtonica's .ipa file.";
            }
            return r;
        }
        if (x == ".ipa") {
            r.status = DumpStatus::Unreadable;
            r.message = "This .ipa is damaged (it is not a valid zip file). Copy it again from where you got it.";
            return r;
        }
        r.status = DumpStatus::NotAnApp;
        r.message = "\"" + name + "\" is not a game dump. Select Newtonica's .ipa file or its newtonica.app folder.";
        return r;
    }
    if (!fs::is_directory(p, ec)) {
        r.status = DumpStatus::Unreadable;
        r.message = "\"" + path + "\" is neither a file nor a folder.";
        return r;
    }
    if (fs::is_regular_file(p / "Info.plist", ec)) {  // an .app folder, whatever its name
        r.candidates.push_back({path, false, 0});
        return r;
    }
    if (extOf(p) == ".app") {
        r.status = DumpStatus::NotAnApp;
        r.message = "This folder has no Info.plist, so it is not a complete iOS app. Select the whole newtonica.app folder or the .ipa.";
        return r;
    }
    ScanState s;
    scanDir(p, 0, kMaxDepth, s);
    r.candidates = std::move(s.found);
    rank(r.candidates);
    if (r.candidates.empty()) {
        if (!s.archives.empty()) {
            r.status = DumpStatus::Compressed;
            r.message = "No .ipa or .app found, but this folder has compressed archives (" + listSome(s.archives, 3) +
                        "): extract them first, then select the .ipa inside.";
        } else {
            r.status = DumpStatus::NotFound;
            r.message = "No Newtonica .ipa or newtonica.app was found in this folder (searched 3 levels deep).";
        }
    }
    return r;
}

void logCheck(const DumpCheck& c) {
    SDL_Log("dump: %s [%s] %s", c.source.c_str(), toString(c.status), c.message.c_str());
    for (const auto& f : c.modifiedFiles) SDL_Log("dump:   differs: %s", f.c_str());
    for (const auto& f : c.missingFiles) SDL_Log("dump:   missing: %s", f.c_str());
}

std::string versionLabel(const std::string& v) { return v.empty() ? std::string("(no version)") : v; }

// Status + message from the counts (shared by verify and import).
void finishCheck(DumpCheck& c, const std::vector<std::string>& unreadable) {
    if (!unreadable.empty()) {
        c.status = DumpStatus::Unreadable;
        c.message = plural(unreadable.size(), "file", "files") + " can't be read: " + listSome(unreadable, 3) + ". The dump is damaged: copy it again from where you got it.";
    } else if (!c.missingFiles.empty()) {
        c.status = DumpStatus::Incomplete;
        c.message = plural(c.missingFiles.size(), "file is", "files are") + " missing: " + listSome(c.missingFiles) +
                    ". The dump is incomplete: copy the whole .ipa or newtonica.app folder again.";
    } else if (!c.modifiedFiles.empty()) {
        c.status = DumpStatus::UnknownVersion;
        std::string head = c.version == kKnownVersion
                               ? std::string()
                               : "This is Newtonica " + versionLabel(c.version) + " (the known version is " + kKnownVersion + "). ";
        c.message = head + plural(c.modifiedFiles.size(), "file differs", "files differ") +
                    " from the known version: " + listSome(c.modifiedFiles) +
                    ". It may be another release or a modified copy. You can import anyway.";
    } else {
        c.status = DumpStatus::Verified;
        c.message = "Newtonica " + versionLabel(c.version) + " recognised: all " + std::to_string(c.total) +
                    " files verified.";
        if (c.encryptedExecutable)
            c.message += " (The program file is App Store encrypted; that's fine: only the pictures, sounds and data tables are used.)";
    }
}

// Opens the best candidate and checks identity. false: c.status/message set.
bool openChecked(const std::string& source, std::unique_ptr<Source>& src, DumpCheck& c) {
    c.total = kTotal;
    ScanResult s = scanImpl(source);
    if (s.candidates.empty()) {
        c.status = s.status;
        c.message = s.message;
        c.source = source;
        return false;
    }
    c.source = s.candidates[0].path;
    src = makeSource(c.source);
    DumpStatus st = DumpStatus::Unreadable;
    std::string err;
    PlistValue pl;
    if (!src->open(st, err) || !readInfo(*src, pl, st, err)) {
        c.status = st;
        c.message = err;
        return false;
    }
    c.bundleId = pl.str("CFBundleIdentifier");
    c.version = pl.str("CFBundleVersion");
    if (c.version.empty()) c.version = pl.str("CFBundleShortVersionString");
    if (c.bundleId.empty()) {
        c.status = DumpStatus::NotAnApp;
        c.message = "This app's Info.plist has no bundle identifier, so it is not a proper iOS app. Select Newtonica's .ipa or newtonica.app.";
        return false;
    }
    if (c.bundleId != kBundleId) {
        std::string name = pl.str("CFBundleDisplayName");
        if (name.empty()) name = pl.str("CFBundleName");
        std::string found = name.empty() ? c.bundleId : name + ", " + c.bundleId;
        c.status = DumpStatus::NotNewtonica;
        c.message = "This app is not Newtonica (found: " + found + "). Select Newtonica's .ipa or newtonica.app.";
        return false;
    }
    std::string exe = pl.str("CFBundleExecutable");
    std::vector<uint8_t> bin;
    std::string rerr;
    if (!exe.empty() && src->read(exe, bin, rerr)) c.encryptedExecutable = machoEncrypted(bin);
    return true;
}

}  // namespace

std::vector<std::string> scanForDumps(const std::string& path) {
    std::vector<std::string> out;
    for (const auto& c : scanImpl(path).candidates) out.push_back(c.path);
    return out;
}

std::vector<std::string> autoDetectDumps(const std::string& exeDir, const std::string& lastSource) {
    std::vector<std::string> out;
    std::set<std::string> seen;
    auto add = [&](const std::string& p) {
        std::error_code ec;
        fs::path canon = fs::weakly_canonical(u8p(p), ec);
        std::string key = lower(ec ? p : canon.u8string());
        if (!seen.insert(key).second) return;
        if (peekBundleId(p) == kBundleId) out.push_back(p);
    };
    if (!lastSource.empty()) {
        std::error_code ec;
        if (fs::exists(u8p(lastSource), ec))
            for (const auto& c : scanImpl(lastSource).candidates) add(c.path);
    }
    std::vector<fs::path> places;
    if (!exeDir.empty()) {
        fs::path d = u8p(exeDir);
        if (!d.has_filename()) d = d.parent_path();
        for (int i = 0; i < 4 && !d.empty(); i++) {
            places.push_back(d);
            if (d.parent_path() == d) break;
            d = d.parent_path();
        }
    }
    {
        std::error_code ec;
        fs::path cwd = fs::current_path(ec);
        if (!ec) places.push_back(cwd);
    }
    for (SDL_Folder f : {SDL_FOLDER_DOWNLOADS, SDL_FOLDER_DESKTOP, SDL_FOLDER_DOCUMENTS}) {
        const char* p = SDL_GetUserFolder(f);
        if (p && *p) places.push_back(u8p(p));
    }
    for (const auto& place : places) {
        std::error_code ec;
        if (!fs::is_directory(place, ec)) continue;
        // Shallow (2 levels) everywhere; folders named like the game get the full depth.
        ScanState s;
        scanDir(place, kMaxDepth - 1, kMaxDepth, s);
        for (auto it = fs::directory_iterator(place, fs::directory_options::skip_permission_denied, ec);
             !ec && it != fs::directory_iterator(); it.increment(ec)) {
            std::string n = lower(nameOf(it->path()));
            std::error_code ec2;
            if (it->is_directory(ec2) && !it->is_symlink(ec2) &&
                (n.find("newtonica") != std::string::npos || n == "payload" || n == "extracted"))
                scanDir(it->path(), 1, kMaxDepth, s);
        }
        rank(s.found);
        for (const auto& c : s.found) add(c.path);
    }
    return out;
}

DumpCheck verifyDump(const std::string& source) {
    DumpCheck c;
    std::unique_ptr<Source> src;
    if (!openChecked(source, src, c)) {
        logCheck(c);
        return c;
    }
    std::vector<std::string> unreadable;
    std::vector<uint8_t> data;
    for (const auto& m : kManifest) {
        std::string err;
        if (!src->has(m.file)) {
            c.missing++;
            c.missingFiles.push_back(m.file);
        } else if (!src->read(m.file, data, err)) {
            c.missing++;
            unreadable.push_back(std::string(m.file) + " (" + err + ")");
        } else if (!manifestHashMatches(m, data)) {
            c.modified++;
            c.modifiedFiles.push_back(m.file);
        } else {
            c.ok++;
        }
    }
    finishCheck(c, unreadable);
    logCheck(c);
    return c;
}

ImportReport importDumpChecked(const std::string& source, const std::string& assetsDir, bool allowUnknown,
                               const DumpProgress& progress, std::atomic<bool>* cancel) {
    ImportReport r;
    DumpCheck c;
    std::unique_ptr<Source> src;
    if (!openChecked(source, src, c)) {
        r.message = c.message;
        logCheck(c);
        return r;
    }
    std::string destStr = assetsDir;
    while (destStr.size() > 1 && (destStr.back() == '/' || destStr.back() == '\\')) destStr.pop_back();
    fs::path dest = u8p(destStr), tmp = u8p(destStr + ".tmp"), old = u8p(destStr + ".old");
    std::error_code ec;
    fs::path parent = dest.parent_path().empty() ? fs::current_path(ec) : dest.parent_path();
    fs::create_directories(parent, ec);
    auto space = fs::space(parent, ec);
    const uint64_t need = 40ull * 1024 * 1024;
    if (!ec && space.available < need) {
        r.message = "Not enough free disk space in " + parent.u8string() + " (40 MB needed).";
        return r;
    }
    fs::remove_all(tmp, ec);
    ec.clear();
    if (!fs::create_directories(tmp, ec) || ec) {
        r.message = "Can't create the folder " + tmp.u8string() + (ec ? ": " + ec.message() : std::string()) + ".";
        return r;
    }
    auto abort = [&](const std::string& m) {
        std::error_code e2;
        fs::remove_all(tmp, e2);
        r.ok = false;
        r.copied = 0;
        r.message = m;
        SDL_Log("import: %s", m.c_str());
        return r;
    };

    std::vector<std::string> unreadable;
    std::vector<uint8_t> data;
    int i = 0;
    for (const auto& m : kManifest) {
        if (cancel && cancel->load()) return abort("Import cancelled. Nothing was changed.");
        if (progress) progress(i, kTotal, m.file);
        i++;
        std::string err;
        if (!src->has(m.file)) {
            c.missing++;
            c.missingFiles.push_back(m.file);
            r.missing.push_back(m.file);
            continue;
        }
        if (!src->read(m.file, data, err)) {
            c.missing++;
            unreadable.push_back(std::string(m.file) + " (" + err + ")");
            r.missing.push_back(m.file);
            continue;
        }
        if (manifestHashMatches(m, data)) {
            c.ok++;
            r.verified++;
        } else {
            c.modified++;
            c.modifiedFiles.push_back(m.file);
            r.unknown++;
        }
        fs::path out = tmp / u8p(m.file);
        FILE* f = fopenU8(out.u8string(), "wb");
        bool ok = f && fwrite(data.data(), 1, data.size(), f) == data.size();
        if (f) ok = (fclose(f) == 0) && ok;
        if (!ok) return abort("Can't write " + out.u8string() + " (disk full or no permission).");
        r.copied++;
    }
    finishCheck(c, unreadable);
    logCheck(c);
    if (c.status == DumpStatus::Unreadable || c.status == DumpStatus::Incomplete) return abort(c.message);
    if (c.status == DumpStatus::UnknownVersion && !allowUnknown) return abort(c.message);
    if (cancel && cancel->load()) return abort("Import cancelled. Nothing was changed.");
    if (progress) progress(kTotal, kTotal, "");

    // Swap into place: dest -> dest.old, tmp -> dest, then drop dest.old.
    fs::remove_all(old, ec);
    ec.clear();
    if (fs::exists(dest, ec)) {
        fs::rename(dest, old, ec);
        if (ec)
            return abort("Can't replace " + dest.u8string() + " (" + ec.message() +
                         "). Close the game if it is running and try again.");
    }
    fs::rename(tmp, dest, ec);
    if (ec) {
        std::error_code e2;
        if (fs::exists(old, e2)) fs::rename(old, dest, e2);
        return abort("Can't move the files into " + dest.u8string() + " (" + ec.message() + ").");
    }
    fs::remove_all(old, ec);
    r.ok = true;
    r.message = c.status == DumpStatus::Verified
                    ? "Imported " + std::to_string(r.copied) + " files (Newtonica " + versionLabel(c.version) + ", verified)."
                    : "Imported " + std::to_string(r.copied) + " files from an unverified version (" +
                          std::to_string(r.unknown) + " differ from Newtonica " + kKnownVersion + ").";
    SDL_Log("import: %s -> %s: %s", c.source.c_str(), dest.u8string().c_str(), r.message.c_str());
    return r;
}

bool removeImported(const std::string& assetsDir) {
    std::string d = assetsDir;
    while (d.size() > 1 && (d.back() == '/' || d.back() == '\\')) d.pop_back();
    if (d.empty()) return false;
    std::error_code ec;
    fs::remove_all(u8p(d + ".tmp"), ec);
    fs::remove_all(u8p(d + ".old"), ec);
    fs::path dir = u8p(d);
    if (!fs::exists(dir, ec)) return true;
    bool ok = true;
    // Only our files: never wipe a folder the user pointed somewhere unexpected.
    for (const auto& m : kManifest) {
        fs::path f = dir / u8p(m.file);
        if (fs::exists(f, ec) && !fs::remove(f, ec)) ok = false;
    }
    if (fs::is_empty(dir, ec)) fs::remove(dir, ec);
    SDL_Log("import: removed imported files from %s%s", d.c_str(), ok ? "" : " (some could not be deleted)");
    return ok;
}

uint64_t importedSize(const std::string& assetsDir) {
    uint64_t total = 0;
    for (const auto& m : kManifest) {
        std::error_code ec;
        auto n = fs::file_size(u8p(assetsDir + "/" + m.file), ec);
        if (!ec) total += n;
    }
    return total;
}

}  // namespace nt

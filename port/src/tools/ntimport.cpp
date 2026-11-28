// ntimport: command-line front-end for the dump import (tests + manual use). LAUNCHER_PLAN.md §7.1.
//   ntimport scan     <path>                         candidates, best first
//   ntimport auto     [lastSource]                   autoDetectDumps from this exe's folder
//   ntimport verify   <path>
//   ntimport import   <path> <assetsDir> [--allow-unknown]
//   ntimport remove   <assetsDir>
//   ntimport size     <assetsDir>
//   ntimport selftest [originalDump]                 crafted good/bad dumps in a temp folder
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "core/DumpImport.h"
#include "core/FileIO.h"
#include "core/Manifest.inc"
#include "core/Paths.h"
#include "core/Plist.h"
#include "core/Zip.h"

namespace fs = std::filesystem;
using namespace nt;

static int usage() {
    fprintf(stderr,
            "usage: ntimport scan <path> | auto [lastSource] | verify <path> | import <path> <assetsDir> [--allow-unknown]\n"
            "       ntimport remove <assetsDir> | size <assetsDir> | selftest [originalDump]\n");
    return 64;
}

static void printCheck(const DumpCheck& c) {
    printf("source:    %s\nstatus:    %s\nbundle:    %s\nversion:   %s\nencrypted: %s\n"
           "files:     %d ok, %d missing, %d modified (of %d)\nmessage:   %s\n",
           c.source.c_str(), toString(c.status), c.bundleId.c_str(), c.version.c_str(),
           c.encryptedExecutable ? "yes" : "no", c.ok, c.missing, c.modified, c.total, c.message.c_str());
}

// ==================================================================== selftest helpers
namespace {

int gPass = 0, gTotal = 0;
void expect(bool cond, const std::string& what) {
    gTotal++;
    if (cond) gPass++;
    else printf("  FAIL: %s\n", what.c_str());
}
bool contains(const std::string& s, const std::string& sub) { return s.find(sub) != std::string::npos; }

void writeBytes(const fs::path& p, const std::vector<uint8_t>& d) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    FILE* f = fopenU8(p.u8string(), "wb");
    if (!f) { printf("  cannot write %s\n", p.u8string().c_str()); return; }
    if (!d.empty()) fwrite(d.data(), 1, d.size(), f);
    fclose(f);
}
void writeText(const fs::path& p, const std::string& s) { writeBytes(p, std::vector<uint8_t>(s.begin(), s.end())); }
std::vector<uint8_t> bytesOf(const std::string& s) { return std::vector<uint8_t>(s.begin(), s.end()); }

// Minimal ZIP writer (stored entries) for crafted .ipa files.
struct ZipFile { std::string name; std::vector<uint8_t> data; };
void put16(std::vector<uint8_t>& o, uint32_t v) { o.push_back((uint8_t)v); o.push_back((uint8_t)(v >> 8)); }
void put32(std::vector<uint8_t>& o, uint32_t v) { put16(o, v & 0xffff); put16(o, v >> 16); }
std::vector<uint8_t> makeZip(const std::vector<ZipFile>& files) {
    std::vector<uint8_t> out, cd;
    for (const auto& f : files) {
        uint32_t crc = crc32(f.data.data(), f.data.size());
        uint32_t off = (uint32_t)out.size();
        put32(out, 0x04034b50); put16(out, 20); put16(out, 0); put16(out, 0); put16(out, 0); put16(out, 0x21);
        put32(out, crc); put32(out, (uint32_t)f.data.size()); put32(out, (uint32_t)f.data.size());
        put16(out, (uint32_t)f.name.size()); put16(out, 0);
        out.insert(out.end(), f.name.begin(), f.name.end());
        out.insert(out.end(), f.data.begin(), f.data.end());
        put32(cd, 0x02014b50); put16(cd, 20); put16(cd, 20); put16(cd, 0); put16(cd, 0); put16(cd, 0); put16(cd, 0x21);
        put32(cd, crc); put32(cd, (uint32_t)f.data.size()); put32(cd, (uint32_t)f.data.size());
        put16(cd, (uint32_t)f.name.size()); put16(cd, 0); put16(cd, 0); put16(cd, 0); put16(cd, 0); put32(cd, 0);
        put32(cd, off);
        cd.insert(cd.end(), f.name.begin(), f.name.end());
    }
    uint32_t cdOff = (uint32_t)out.size();
    out.insert(out.end(), cd.begin(), cd.end());
    put32(out, 0x06054b50); put16(out, 0); put16(out, 0); put16(out, (uint32_t)files.size()); put16(out, (uint32_t)files.size());
    put32(out, (uint32_t)cd.size()); put32(out, cdOff); put16(out, 0);
    return out;
}

std::string xmlInfo(const std::string& bundleId, const std::string& version, const std::string& name = "newtonica") {
    std::string s = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                    "<!DOCTYPE plist PUBLIC \"-//Apple//DTD PLIST 1.0//EN\" \"http://www.apple.com/DTDs/PropertyList-1.0.dtd\">\n"
                    "<plist version=\"1.0\">\n<dict>\n";
    s += "\t<key>CFBundleDisplayName</key>\n\t<string>" + name + "</string>\n";
    s += "\t<key>CFBundleExecutable</key>\n\t<string>newtonica</string>\n";
    if (!bundleId.empty()) s += "\t<key>CFBundleIdentifier</key>\n\t<string>" + bundleId + "</string>\n";
    s += "\t<key>CFBundleVersion</key>\n\t<string>" + version + "</string>\n";
    s += "\t<key>UIStatusBarHidden</key>\n\t<true/>\n</dict>\n</plist>\n";
    return s;
}
std::vector<uint8_t> binInfo(const std::string& bundleId, const std::string& version) {
    PlistValue d;
    d.type = PlistValue::Dict;
    d.dict.emplace_back("CFBundleDisplayName", PlistValue::makeString("newtonica"));
    d.dict.emplace_back("CFBundleExecutable", PlistValue::makeString("newtonica"));
    d.dict.emplace_back("CFBundleIdentifier", PlistValue::makeString(bundleId));
    d.dict.emplace_back("CFBundleVersion", PlistValue::makeString(version));
    d.dict.emplace_back("LSRequiresIPhoneOS", PlistValue::makeBool(true));
    return writeBinaryPlist(d);
}
// A tiny 32-bit ARM Mach-O with LC_ENCRYPTION_INFO.
std::vector<uint8_t> fakeMacho(uint32_t cryptid) {
    std::vector<uint8_t> o;
    put32(o, 0xfeedface); put32(o, 12); put32(o, 9); put32(o, 2); put32(o, 1); put32(o, 20); put32(o, 0);
    put32(o, 0x21); put32(o, 20); put32(o, 0x1000); put32(o, 0x2000); put32(o, cryptid);
    return o;
}

// The real executable as an App Store copy would have it: cryptid 1 and the FairPlay range
// (file 0x1000..0x17000, __TEXT) scrambled. __DATA is untouched, so it must still verify.
std::vector<uint8_t> encryptedCopy(std::vector<uint8_t> e) {
    if (e.size() < 0x17000) return fakeMacho(1);
    uint32_t ncmds = e[16] | e[17] << 8 | e[18] << 16 | (uint32_t)e[19] << 24;
    size_t off = 28;
    for (uint32_t i = 0; i < ncmds && off + 8 <= e.size(); i++) {
        uint32_t cmd = e[off] | e[off + 1] << 8 | e[off + 2] << 16 | (uint32_t)e[off + 3] << 24;
        uint32_t sz = e[off + 4] | e[off + 5] << 8 | e[off + 6] << 16 | (uint32_t)e[off + 7] << 24;
        if (cmd == 0x21) e[off + 16] = 1;  // cryptid
        off += sz;
    }
    for (size_t i = 0x1000; i < 0x17000; i++) e[i] ^= (uint8_t)(0xA5 + i * 7);
    return e;
}

struct Dump {
    std::map<std::string, std::vector<uint8_t>> files;  // manifest files
    std::vector<uint8_t> exe;
};

struct AppSpec {
    std::vector<uint8_t> info;
    std::set<std::string> omit, modify;
    bool encrypted = false;
};

std::map<std::string, std::vector<uint8_t>> appFiles(const Dump& d, const AppSpec& s) {
    std::map<std::string, std::vector<uint8_t>> out;
    out["Info.plist"] = s.info;
    out["newtonica"] = s.encrypted ? encryptedCopy(d.exe) : d.exe;
    for (const auto& kv : d.files) {
        if (s.omit.count(kv.first)) continue;
        if (kv.first == "newtonica" && !s.modify.count(kv.first)) continue;  // the executable is set above
        std::vector<uint8_t> v = kv.second;
        if (s.modify.count(kv.first)) v.push_back(0x42);
        out[kv.first] = v;
    }
    return out;
}
void makeAppDir(const fs::path& app, const Dump& d, const AppSpec& s) {
    for (const auto& kv : appFiles(d, s)) writeBytes(app / u8p(kv.first), kv.second);
}
void makeIpa(const fs::path& ipa, const Dump& d, const AppSpec& s) {
    std::vector<ZipFile> z;
    for (const auto& kv : appFiles(d, s)) z.push_back({"Payload/newtonica.app/" + kv.first, kv.second});
    z.push_back({"iTunesArtwork", bytesOf("art")});
    writeBytes(ipa, makeZip(z));
}

bool loadOriginal(const std::string& hint, Dump& d, std::string& from) {
    std::vector<std::string> cands;
    if (!hint.empty()) cands = scanForDumps(hint);
    else cands = autoDetectDumps(Paths::exeDir(), "");
    for (const auto& c : cands) {
        DumpCheck v = verifyDump(c);
        if (v.status != DumpStatus::Verified) continue;
        std::error_code ec;
        d.files.clear();
        if (fs::is_directory(u8p(c), ec)) {
            for (const auto& m : kManifest) readFile(c + "/" + m.file, d.files[m.file]);
            readFile(c + "/newtonica", d.exe);
        } else {
            ZipArchive z;
            if (!z.open(c)) continue;
            for (const auto& m : kManifest)
                if (auto* e = z.find(std::string("Payload/newtonica.app/") + m.file)) z.read(*e, d.files[m.file]);
            if (auto* e = z.find("Payload/newtonica.app/newtonica")) z.read(*e, d.exe);
        }
        from = c;
        return true;
    }
    return false;
}

std::string firstWhere(const std::vector<std::string>& v, bool wantDir) {
    for (const auto& s : v) {
        std::error_code ec;
        if (fs::is_directory(u8p(s), ec) == wantDir) return s;
    }
    return "";
}

}  // namespace

// ==================================================================== selftest
static int selftest(const std::string& hint) {
    auto t0 = std::chrono::steady_clock::now();
    Dump d;
    std::string from;
    if (!loadOriginal(hint, d, from)) {
        printf("ntimport selftest: the original dump was not found; pass its path (Newtonica.1.0.ipa or newtonica.app)\n");
        printf("ntimport selftest 0/1\n");
        return 1;
    }
    printf("original dump: %s\n", from.c_str());
    std::error_code ec;
    fs::path root = fs::temp_directory_path(ec) / ("ntimport-selftest-" + std::to_string((long long)std::chrono::system_clock::now().time_since_epoch().count()));
    fs::create_directories(root, ec);
    std::set<DumpStatus> hit;
    auto check = [&](const std::string& label, const std::string& path, DumpStatus want, const std::string& msgPart = "") {
        DumpCheck c = verifyDump(path);
        hit.insert(c.status);
        bool ok = c.status == want && (msgPart.empty() || contains(c.message, msgPart));
        expect(ok, label + ": got " + toString(c.status) + " \"" + c.message + "\"");
        printf("  %-34s %-15s %s\n", label.c_str(), toString(c.status), c.message.c_str());
        return c;
    };
    const std::string kId = "com.fieldsystem.newtonica";
    AppSpec good;
    good.info = bytesOf(xmlInfo(kId, "1.0"));

    // ---- good inputs
    std::vector<std::string> real = autoDetectDumps(Paths::exeDir(), from);
    std::string realIpa = firstWhere(real, false), realApp = firstWhere(real, true);
    if (!realIpa.empty()) {
        DumpCheck c = check("original .ipa", realIpa, DumpStatus::Verified, "all 47 files verified");
        expect(c.bundleId == kId && c.version == "1.0" && c.ok == 47 && c.total == 47 && !c.encryptedExecutable,
               "original .ipa: fields");
    }
    if (!realApp.empty()) check("original newtonica.app", realApp, DumpStatus::Verified);
    fs::path appXml = root / "xml" / "Payload" / "newtonica.app";
    makeAppDir(appXml, d, good);
    check("app folder (XML plist)", appXml.u8string(), DumpStatus::Verified);
    check("Payload folder", (root / "xml" / "Payload").u8string(), DumpStatus::Verified);
    check("folder containing Payload", (root / "xml").u8string(), DumpStatus::Verified);
    check("Info.plist picked", (appXml / "Info.plist").u8string(), DumpStatus::Verified);
    AppSpec bin = good;
    bin.info = binInfo(kId, "1.0");
    fs::path appBin = root / "bin" / "Renamed.app";
    makeAppDir(appBin, d, bin);
    {
        DumpCheck c = check("any .app name (binary plist)", appBin.u8string(), DumpStatus::Verified);
        expect(c.bundleId == kId && c.version == "1.0", "binary plist: bundle id + version");
    }
    fs::path ipa = root / "dl" / "Newtonica 1.0.ipa";
    makeIpa(ipa, d, bin);
    check("crafted .ipa (binary plist)", ipa.u8string(), DumpStatus::Verified);
    {
        DumpCheck c = check("folder containing an .ipa", (root / "dl").u8string(), DumpStatus::Verified);
        expect(c.source == ipa.u8string(), "folder: the .ipa is used");
    }
    fs::path deep = root / "deep" / "a" / "b" / "c";
    makeAppDir(deep / "newtonica.app", d, good);
    check("depth 3", (root / "deep").u8string(), DumpStatus::Verified);
    fs::path tooDeep = root / "toodeep" / "a" / "b" / "c" / "d";
    makeAppDir(tooDeep / "newtonica.app", d, good);
    check("depth 4 (not searched)", (root / "toodeep").u8string(), DumpStatus::NotFound, "3 levels");
    AppSpec enc = good;
    enc.encrypted = true;
    makeAppDir(root / "enc" / "newtonica.app", d, enc);
    {
        DumpCheck c = check("encrypted executable", (root / "enc" / "newtonica.app").u8string(), DumpStatus::Verified, "encrypted");
        expect(c.encryptedExecutable, "cryptid 1 detected");
    }
    {
        DumpCheck c = verifyDump(appXml.u8string());
        expect(!c.encryptedExecutable, "real executable: cryptid 0");
    }

    // ---- not an app
    writeText(root / "notes.txt", "hello");
    check("text file", (root / "notes.txt").u8string(), DumpStatus::NotAnApp, "is not a game dump");
    writeBytes(root / "empty.ipa", makeZip({{"readme.txt", bytesOf("x")}}));
    check(".ipa without Payload", (root / "empty.ipa").u8string(), DumpStatus::NotAnApp, "does not contain an iOS app");
    writeBytes(root / "noinfo" / "newtonica.app" / "title.png", d.files["title.png"]);
    check(".app without Info.plist", (root / "noinfo" / "newtonica.app").u8string(), DumpStatus::NotAnApp, "Info.plist");
    AppSpec noId = good;
    noId.info = bytesOf(xmlInfo("", "1.0"));
    makeAppDir(root / "noid" / "newtonica.app", d, noId);
    check("Info.plist without bundle id", (root / "noid" / "newtonica.app").u8string(), DumpStatus::NotAnApp, "bundle identifier");

    // ---- another app
    AppSpec other = good;
    other.info = bytesOf(xmlInfo("com.x.y", "2.0", "Other"));
    makeAppDir(root / "other" / "Other.app", d, other);
    check("another bundle id (XML)", (root / "other" / "Other.app").u8string(), DumpStatus::NotNewtonica, "found: Other, com.x.y");
    AppSpec otherBin = good;
    otherBin.info = binInfo("com.x.y", "2.0");
    makeIpa(root / "other2" / "Other.ipa", d, otherBin);
    check("another bundle id (binary .ipa)", (root / "other2" / "Other.ipa").u8string(), DumpStatus::NotNewtonica, "com.x.y");
    {
        // both in one folder: Newtonica ranks first
        makeIpa(root / "mixed" / "AAA.ipa", d, otherBin);
        makeIpa(root / "mixed" / "zzz.ipa", d, bin);
        std::vector<std::string> s = scanForDumps((root / "mixed").u8string());
        expect(s.size() == 2 && contains(s[0], "zzz.ipa"), "scan ranks Newtonica first");
        check("folder: other app + Newtonica", (root / "mixed").u8string(), DumpStatus::Verified);
    }

    // ---- compressed wrappers
    {
        std::vector<uint8_t> ipaBytes;
        readFile(ipa.u8string(), ipaBytes);
        writeBytes(root / "zipped" / "Newtonica.zip", makeZip({{"Newtonica 1.0.ipa", ipaBytes}}));
        check("zip containing the .ipa", (root / "zipped" / "Newtonica.zip").u8string(), DumpStatus::Compressed,
              "This is a .zip of the game, not the game itself: extract it first, or select the .ipa inside.");
        writeText(root / "rar" / "Newtonica.rar", "Rar!\x1a\x07");
        check(".rar", (root / "rar" / "Newtonica.rar").u8string(), DumpStatus::Compressed, ".rar archive");
        check("folder with only a .rar", (root / "rar").u8string(), DumpStatus::Compressed, "extract them first");
        // an .ipa renamed to .zip is still an .ipa
        writeBytes(root / "renamed" / "Newtonica.zip", ipaBytes);
        check(".ipa renamed to .zip", (root / "renamed" / "Newtonica.zip").u8string(), DumpStatus::Verified);
    }

    // ---- incomplete / modified / unknown version
    AppSpec miss = good;
    miss.omit = {"title.png", "font.png", "nc_SE_OKhit.caf"};
    makeAppDir(root / "miss" / "newtonica.app", d, miss);
    {
        DumpCheck c = check("3 files missing", (root / "miss" / "newtonica.app").u8string(), DumpStatus::Incomplete, "3 files are missing: ");
        expect(c.missing == 3 && c.missingFiles.size() == 3 && c.ok == 44 && contains(c.message, "font.png"), "missing: counts + names");
    }
    AppSpec mod = good;
    mod.modify = {"panel.png"};
    makeAppDir(root / "mod" / "newtonica.app", d, mod);
    {
        DumpCheck c = check("1 file modified", (root / "mod" / "newtonica.app").u8string(), DumpStatus::UnknownVersion,
                            "1 file differs from the known version: panel.png");
        expect(c.modified == 1 && contains(c.message, "You can import anyway"), "modified: count + hint");
    }
    AppSpec unk = good;
    unk.info = binInfo(kId, "1.1");
    unk.modify = {"title.png", "font.png"};
    fs::path unkIpa = root / "unk" / "newtonica-1.1.ipa";
    makeIpa(unkIpa, d, unk);
    {
        DumpCheck c = check("unknown version 1.1", unkIpa.u8string(), DumpStatus::UnknownVersion, "This is Newtonica 1.1");
        expect(c.version == "1.1" && c.modified == 2 && contains(c.message, "2 files differ"), "unknown version: fields");
    }

    // ---- unreadable
    {
        std::vector<uint8_t> b;
        readFile(ipa.u8string(), b);
        std::vector<uint8_t> half(b.begin(), b.begin() + b.size() / 2);
        writeBytes(root / "bad" / "truncated.ipa", half);
        check("truncated .ipa", (root / "bad" / "truncated.ipa").u8string(), DumpStatus::Unreadable, "damaged");
        // corrupt one stored file's data: CRC mismatch on read
        ZipArchive z;
        z.open(ipa.u8string());
        const ZipArchive::Entry* e = z.find("Payload/newtonica.app/title.png");
        std::vector<uint8_t> c = b;
        if (e) c[e->localOffset + 30 + e->name.size() + 100] ^= 0xff;
        writeBytes(root / "bad" / "crc.ipa", c);
        check("corrupted file inside .ipa", (root / "bad" / "crc.ipa").u8string(), DumpStatus::Unreadable, "1 file can't be read: title.png");
        writeText(root / "bad2" / "fake.ipa", "this is not a zip file at all");
        check(".ipa that is not a zip", (root / "bad2" / "fake.ipa").u8string(), DumpStatus::Unreadable, "not a valid zip");
        AppSpec badPlist = good;
        badPlist.info = bytesOf("bplist00garbage-garbage-garbage-garbage-garbage");
        makeAppDir(root / "bad3" / "newtonica.app", d, badPlist);
        check("damaged Info.plist", (root / "bad3" / "newtonica.app").u8string(), DumpStatus::Unreadable, "Info.plist is damaged");
    }

    // ---- not found
    check("nonexistent path", (root / "nope").u8string(), DumpStatus::NotFound, "Nothing found");
    fs::create_directories(root / "emptydir", ec);
    check("empty folder", (root / "emptydir").u8string(), DumpStatus::NotFound, "No Newtonica");

    // ---- import
    fs::path assets = root / "data" / "assets";
    {
        int calls = 0, lastDone = -1, lastTotal = 0;
        bool monotonic = true;
        ImportReport r = importDumpChecked(ipa.u8string(), assets.u8string(), false,
                                           [&](int done, int total, const std::string&) {
                                               calls++;
                                               if (done < lastDone) monotonic = false;
                                               lastDone = done;
                                               lastTotal = total;
                                           }, nullptr);
        printf("  import: %s\n", r.message.c_str());
        expect(r.ok && r.copied == 47 && r.verified == 47 && r.unknown == 0, "import .ipa: ok, 47 verified");
        expect(calls == 48 && lastDone == 47 && lastTotal == 47 && monotonic, "import: progress per file");
        expect(assetsComplete(assets.u8string()), "import: assets complete");
        expect(!fs::exists(u8p(assets.u8string() + ".tmp"), ec) && !fs::exists(u8p(assets.u8string() + ".old"), ec),
               "import: no .tmp/.old left");
        uint64_t sum = 0;
        for (const auto& kv : d.files) sum += kv.second.size();
        expect(importedSize(assets.u8string()) == sum, "importedSize = sum of the 47 files");
        std::vector<uint8_t> a, b2;
        readFile((assets / "title.png").u8string(), a);
        expect(a == d.files["title.png"], "import: files copied unmodified");
    }
    {
        ImportReport r = importDumpChecked(appXml.u8string(), assets.u8string(), false, nullptr, nullptr);
        expect(r.ok && r.verified == 47, "re-import over existing assets (app folder)");
    }
    auto assetsUntouched = [&]() {
        std::vector<uint8_t> a;
        readFile((assets / "panel.png").u8string(), a);
        return assetsComplete(assets.u8string()) && a == d.files["panel.png"] &&
               !fs::exists(u8p(assets.u8string() + ".tmp"), ec);
    };
    {
        std::atomic<bool> cancel{false};
        int n = 0;
        ImportReport r = importDumpChecked(appBin.u8string(), assets.u8string(), false,
                                           [&](int, int, const std::string&) { if (++n == 5) cancel = true; }, &cancel);
        expect(!r.ok && contains(r.message, "cancelled") && n == 5, "cancel stops the import");
        expect(assetsUntouched(), "cancel: previous assets untouched, .tmp removed");
    }
    {
        ImportReport r = importDumpChecked((root / "miss" / "newtonica.app").u8string(), assets.u8string(), true, nullptr, nullptr);
        expect(!r.ok && r.missing.size() == 3 && contains(r.message, "3 files are missing"), "incomplete dump refused");
        expect(assetsUntouched(), "incomplete: previous assets untouched");
        r = importDumpChecked(unkIpa.u8string(), assets.u8string(), false, nullptr, nullptr);
        expect(!r.ok && contains(r.message, "import anyway"), "unknown version refused without allowUnknown");
        expect(assetsUntouched(), "unknown refused: previous assets untouched");
        r = importDumpChecked((root / "other" / "Other.app").u8string(), assets.u8string(), true, nullptr, nullptr);
        expect(!r.ok && contains(r.message, "not Newtonica"), "other app refused even with allowUnknown");
        r = importDumpChecked(unkIpa.u8string(), assets.u8string(), true, nullptr, nullptr);
        expect(r.ok && r.unknown == 2 && r.verified == 45 && contains(r.message, "unverified"), "unknown version imported with allowUnknown");
        std::vector<uint8_t> a;
        readFile((assets / "title.png").u8string(), a);
        expect(a.size() == d.files["title.png"].size() + 1, "unknown version: its files were imported");
    }
    {
        writeText(assets / "user-note.txt", "keep me");
        expect(removeImported(assets.u8string()), "removeImported");
        expect(!assetsComplete(assets.u8string()) && importedSize(assets.u8string()) == 0, "removed: assets gone");
        expect(fs::exists(assets / "user-note.txt", ec), "removed: foreign files kept");
        fs::remove(assets / "user-note.txt", ec);
        expect(removeImported(assets.u8string()) && !fs::exists(assets, ec), "removeImported: empty folder deleted");
    }

    // ---- the game's simple API still works
    {
        fs::path legacy = root / "legacy";
        ImportReport r = importDump(ipa.u8string(), legacy.u8string());
        expect(r.ok && r.verified == 47 && assetsComplete(legacy.u8string()), "legacy importDump(.ipa)");
        std::vector<std::string> f = findDumps((root / "xml").u8string(), (root / "xml").u8string());
        expect(!f.empty() && contains(f[0], "newtonica.app"), "legacy findDumps");
    }

    // ---- auto-detect
    {
        std::vector<std::string> a = autoDetectDumps((root / "xml").u8string() + "/", ipa.u8string());
        expect(!a.empty() && a[0] == ipa.u8string(), "autoDetect: last source first");
        bool nextToExe = false;
        for (const auto& s : a) nextToExe |= s == appXml.u8string();
        expect(nextToExe, "autoDetect: Payload/newtonica.app next to the exe");
        bool noOther = true;
        for (const auto& s : a) noOther &= !contains(s, "Other");
        expect(noOther, "autoDetect: only Newtonica");
    }

    // every status reached
    for (DumpStatus s : {DumpStatus::Verified, DumpStatus::UnknownVersion, DumpStatus::NotNewtonica, DumpStatus::NotAnApp,
                         DumpStatus::Incomplete, DumpStatus::Compressed, DumpStatus::Unreadable, DumpStatus::NotFound})
        expect(hit.count(s) > 0, std::string("status reached: ") + toString(s));

    fs::remove_all(root, ec);
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printf("(%.1fs, temp folder %s)\n", secs, ec ? "NOT removed" : "removed");
    printf("ntimport selftest %d/%d\n", gPass, gTotal);
    return gPass == gTotal ? 0 : 1;
}

int main(int argc, char** argv) {
    SDL_SetLogPriorities(SDL_LOG_PRIORITY_WARN);  // keep the selftest output readable
    if (argc < 2) return usage();
    std::string cmd = argv[1], a2 = argc > 2 ? argv[2] : "";
    if (cmd == "selftest") return selftest(a2);
    if (cmd == "auto") {
        auto v = autoDetectDumps(Paths::exeDir(), a2);
        for (const auto& s : v) printf("%s\n", s.c_str());
        return v.empty() ? 1 : 0;
    }
    if (argc < 3) return usage();
    if (cmd == "scan") {
        auto v = scanForDumps(a2);
        for (const auto& s : v) printf("%s\n", s.c_str());
        if (v.empty()) printCheck(verifyDump(a2));
        return v.empty() ? 1 : 0;
    }
    if (cmd == "verify") {
        SDL_SetLogPriorities(SDL_LOG_PRIORITY_INFO);
        DumpCheck c = verifyDump(a2);
        printCheck(c);
        if (!c.missingFiles.empty()) for (const auto& f : c.missingFiles) printf("  missing:  %s\n", f.c_str());
        if (!c.modifiedFiles.empty()) for (const auto& f : c.modifiedFiles) printf("  modified: %s\n", f.c_str());
        return c.status == DumpStatus::Verified ? 0 : 1;
    }
    if (cmd == "import") {
        if (argc < 4) return usage();
        bool allow = argc > 4 && !strcmp(argv[4], "--allow-unknown");
        ImportReport r = importDumpChecked(a2, argv[3], allow, [](int done, int total, const std::string& item) {
            printf("\r  %2d/%d %-40s", done, total, item.c_str());
            fflush(stdout);
        }, nullptr);
        printf("\nok: %d\ncopied %d, verified %d, unknown %d, missing %zu\nmessage: %s\n", (int)r.ok, r.copied,
               r.verified, r.unknown, r.missing.size(), r.message.c_str());
        return r.ok ? 0 : 1;
    }
    if (cmd == "remove") return removeImported(a2) ? 0 : 1;
    if (cmd == "size") {
        printf("%llu\n", (unsigned long long)importedSize(a2));
        return 0;
    }
    return usage();
}

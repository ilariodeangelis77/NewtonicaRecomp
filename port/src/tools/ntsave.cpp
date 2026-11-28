// ntsave: Newtonica save tool (LAUNCHER_PLAN.md §7.8) + sandboxed self-test of SaveStore and Shortcuts.
//   ntsave [--docs <dir> | --portable] <command>
//     show [file]              summary of the save (default: the current one)
//     export <file.json|.dat>  readable JSON or the raw 676-byte .dat
//     import <file>            .dat or .json (backs up the current save first)
//     backup | backups | restore <file|index>
//     clear-scores | discard   clear the high scores / discard the suspended game
//     touchhle [dir]           locate the original's save in a touchHLE sandbox
//     iphone [backupDir]       locate it in an iPhone backup (default: the iTunes/Finder backup folders)
//     selftest [realSave ...]  sandboxed tests (never touches the real data folder)
//   --docs <dir>: use <dir>/newtonica102.dat and <dir>/../backups (same as the game's NEWTONICA_DOCS).
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

#include "core/FileIO.h"
#include "core/Paths.h"
#include "core/Plist.h"
#include "core/SaveStore.h"
#include "core/Sha1.h"
#include "core/Shortcuts.h"
#include "json.hpp"

namespace fs = std::filesystem;
using namespace nt;

static int usage() {
    fprintf(stderr,
            "usage: ntsave [--docs <dir> | --portable] show [file] | export <file> | import <file> | backup | backups |\n"
            "              restore <file|index> | clear-scores | discard | touchhle [dir] | iphone [dir] | selftest [saves...]\n");
    return 64;
}

static void setEnv(const char* name, const std::string& value) {
    SDL_SetEnvironmentVariable(SDL_GetEnvironment(), name, value.c_str(), true);
}

static void printInfo(const SaveInfo& s) {
    printf("valid:      %s%s%s\n", s.valid ? "yes" : "NO", s.valid ? "" : " - ", s.error.c_str());
    printf("last score: %d\nhigh scores: %d %d %d %d %d\n", s.score, s.hiscore[0], s.hiscore[1], s.hiscore[2],
           s.hiscore[3], s.hiscore[4]);
    if (s.suspended)
        printf("suspended:  yes (level %d, score %d, life %g, hits %d, misses %d, chick %d)\n", s.level, s.coreScore,
               (double)s.life, s.count, s.miss, s.hiyoko);
    else
        printf("suspended:  no\n");
    printf("camera z:   %g\n", (double)s.camz);
}

// ==================================================================== selftest
namespace {

int gPass = 0, gTotal = 0;
void expect(bool c, const std::string& what) {
    gTotal++;
    if (c) gPass++;
    else printf("  FAIL: %s\n", what.c_str());
}
bool contains(const std::string& s, const std::string& sub) { return s.find(sub) != std::string::npos; }

void writeBytes(const fs::path& p, const std::vector<uint8_t>& d) {
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    FILE* f = fopenU8(p.u8string(), "wb");
    if (!f) return;
    if (!d.empty()) fwrite(d.data(), 1, d.size(), f);
    fclose(f);
}
void writeText(const fs::path& p, const std::string& s) { writeBytes(p, std::vector<uint8_t>(s.begin(), s.end())); }
std::vector<uint8_t> readAll(const std::string& p) {
    std::vector<uint8_t> v;
    readFile(p, v);
    return v;
}
void setI(std::vector<uint8_t>& b, int word, int32_t v) { memcpy(b.data() + word * 4, &v, 4); }
void setF(std::vector<uint8_t>& b, int word, float v) { memcpy(b.data() + word * 4, &v, 4); }
void setU(std::vector<uint8_t>& b, int word, uint32_t v) { memcpy(b.data() + word * 4, &v, 4); }
int32_t getI(const std::vector<uint8_t>& b, int word) { int32_t v; memcpy(&v, b.data() + word * 4, 4); return v; }

// A plausible suspended game (used when no real save is available, and as a base for edits).
std::vector<uint8_t> syntheticSuspended() {
    std::vector<uint8_t> b(SaveStore::kSize, 0);
    setI(b, 0, 1200);
    int hs[5] = {5400, 3100, 3100, 800, 0};
    for (int i = 0; i < 5; i++) setI(b, 1 + i, hs[i]);
    setI(b, 6, 1);           // iscontinue
    setU(b, 7, 1);           // core.stat
    setF(b, 9, 1.0f);        // axis.y
    for (int m = 0; m < 2; m++)
        for (int k = 0; k < 4; k++) setF(b, 15 + m * 16 + k * 5, 1.0f);  // identity rotMtx
    setF(b, 47, 37.5f);      // life
    setI(b, 48, 4);          // level
    setI(b, 49, 950);        // core score
    setI(b, 50, 31);
    setI(b, 51, 2);
    setI(b, 52, 3);
    setF(b, 53, 1.25f);
    setI(b, 54, -1);
    setU(b, 55, 1);
    setF(b, 57, 4.68f);
    setF(b, 58, 0.02f);
    setF(b, 68, 0.2f);
    setI(b, 167, 1);         // hiyoko
    setF(b, 168, 10.0f);     // camz
    return b;
}

std::vector<uint8_t> manifestPlist(bool encrypted, bool binary) {
    if (!binary) {
        std::string s = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<plist version=\"1.0\">\n<dict>\n"
                        "\t<key>BackupKeyBag</key>\n\t<data>\n\tVkVSUwAAAAQAAAAD\n\t</data>\n"
                        "\t<key>IsEncrypted</key>\n\t<" + std::string(encrypted ? "true" : "false") + "/>\n"
                        "\t<key>Version</key>\n\t<string>9.1</string>\n</dict>\n</plist>\n";
        return std::vector<uint8_t>(s.begin(), s.end());
    }
    PlistValue d;
    d.type = PlistValue::Dict;
    PlistValue apps;
    apps.type = PlistValue::Dict;
    PlistValue app;
    app.type = PlistValue::Dict;
    app.dict.emplace_back("CFBundleIdentifier", PlistValue::makeString("com.fieldsystem.newtonica"));
    apps.dict.emplace_back("com.fieldsystem.newtonica", app);
    d.dict.emplace_back("Applications", apps);
    d.dict.emplace_back("IsEncrypted", PlistValue::makeBool(encrypted));
    d.dict.emplace_back("Version", PlistValue::makeString("10.0"));
    d.dict.emplace_back("WasPasscodeSet", PlistValue::makeBool(false));
    return writeBinaryPlist(d);
}

}  // namespace

static int selftest(const std::vector<std::string>& extraSaves) {
    auto t0 = std::chrono::steady_clock::now();
    std::error_code ec;
    fs::path root = fs::temp_directory_path(ec) /
                    ("ntsave-selftest-" + std::to_string((long long)std::chrono::system_clock::now().time_since_epoch().count()));
    fs::path docs = root / "data" / "Documents";
    fs::create_directories(docs, ec);
    setEnv("NEWTONICA_DOCS", docs.u8string());
    const std::string savePath = SaveStore::path();
    expect(savePath == (docs / "newtonica102.dat").u8string() || contains(savePath, "ntsave-selftest-"),
           "sandbox: save path redirected (" + savePath + ")");
    if (!contains(savePath, "ntsave-selftest-")) {
        printf("ntsave selftest: refusing to run outside the sandbox\nntsave selftest %d/%d\n", gPass, gTotal);
        return 1;
    }
    auto current = [&]() { return readAll(savePath); };

    // ---- SHA-1 (FIPS 180 vectors) and the backup file name
    expect(Sha1::hexOf(std::string("abc")) == "a9993e364706816aba3e25717850c26c9cd0d89d", "sha1(abc)");
    expect(Sha1::hexOf(std::string("")) == "da39a3ee5e6b4b0d3255bfef95601890afd80709", "sha1(empty)");
    expect(Sha1::hexOf(std::string("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq")) ==
               "84983e441c3bd26ebaae4aa1f95129e5e54670f1", "sha1(448 bits)");
    {
        std::string m(1000000, 'a');
        expect(Sha1::hexOf(m) == "34aa973cd4c4daa4f61eeb2bdbad27316534016f", "sha1(million a)");
    }
    expect(SaveStore::backupFileName() == "2c593fc71a760a137a4de2a8db7a03431f3f34e2", "backup file name = SHA-1 of the domain path");

    // ---- no save yet
    {
        SaveInfo s = SaveStore::current();
        expect(!s.valid && contains(s.error, "no save file yet"), "no save: current() invalid with a message");
        expect(SaveStore::backup().empty() && SaveStore::backups().empty(), "no save: nothing to back up");
        expect(SaveStore::clearHighScores() && SaveStore::discardSuspended(), "no save: clear/discard are no-ops");
        std::string err;
        expect(!SaveStore::exportJson((root / "x.json").u8string(), &err) && !err.empty(), "no save: export refused");
    }

    // ---- real saves written by the game / touchHLE (read-only inputs)
    std::vector<std::string> reals = extraSaves;
    {
        std::string dev = Paths::exeDir() + "data/Documents/newtonica102.dat";
        if (fileExists(dev)) reals.push_back(dev);
        std::string th = SaveStore::findTouchHLESave("");
        if (!th.empty()) reals.push_back(th);
    }
    std::vector<std::vector<uint8_t>> samples;
    for (const auto& r : reals) {
        std::vector<uint8_t> b;
        std::string err;
        bool ok = SaveStore::read(r, b, &err);
        SaveInfo s = SaveStore::parse(b);
        expect(ok && s.valid, "real save accepted: " + r + " " + err + s.error);
        printf("  real save %s: valid=%d best=%d suspended=%d level=%d\n", r.c_str(), (int)s.valid, s.hiscore[0],
               (int)s.suspended, s.level);
        if (ok) samples.push_back(b);
    }
    samples.push_back(syntheticSuspended());
    {
        std::vector<uint8_t> over(SaveStore::kSize, 0);  // after a game over: scores only, stale block
        setI(over, 0, 101);
        setI(over, 1, 101);
        samples.push_back(over);
        samples.push_back(std::vector<uint8_t>(SaveStore::kSize, 0));  // all zeros: a fresh save
    }

    // ---- round trips: .dat import and JSON export/import are byte-identical
    int idx = 0;
    for (const auto& b : samples) {
        std::string tag = "sample " + std::to_string(idx++);
        fs::path dat = root / "in" / (tag + ".dat");
        writeBytes(dat, b);
        std::string err;
        expect(SaveStore::importFile(dat.u8string(), &err), tag + ": import .dat " + err);
        expect(current() == b, tag + ": .dat round trip byte-identical");
        fs::path js = root / "out" / (tag + ".json");
        expect(SaveStore::exportJson(js.u8string(), &err), tag + ": export json " + err);
        writeBytes(savePath, std::vector<uint8_t>(SaveStore::kSize, 0));
        expect(SaveStore::importFile(js.u8string(), &err), tag + ": import json " + err);
        expect(current() == b, tag + ": JSON round trip byte-identical");
    }

    // ---- JSON details
    {
        std::vector<uint8_t> b = syntheticSuspended();
        writeBytes(savePath, b);
        fs::path js = root / "edit.json";
        std::string err;
        SaveStore::exportJson(js.u8string(), &err);
        std::vector<uint8_t> text = readAll(js.u8string());
        auto j = nlohmann::ordered_json::parse(text.begin(), text.end());
        expect(j["camz"]["bits"] == "0x41200000" && j["camz"]["value"] == 10.0, "json: float = exact bits + readable value");
        expect(j["meteo"]["meteo"][0]["spd"]["value"] == 0.02, "json: shortest readable value (0.02)");
        expect(j["hiscore"].size() == 5 && j["hiscore"][0] == 5400 && j["core"]["level"] == 4, "json: ints readable");
        expect(j["core"]["rotMtx"].size() == 2 && j["core"]["rotMtx"][1].size() == 16, "json: matrices");
        // edit a value (bits left stale): the edit wins
        j["camz"]["value"] = 12.5;
        j["hiscore"] = {9000, 5400, 3100, 3100, 800};
        writeText(js, j.dump(1));
        expect(SaveStore::importFile(js.u8string(), &err), "json: edited import " + err);
        SaveInfo s = SaveStore::current();
        expect(s.valid && s.camz == 12.5f && s.hiscore[0] == 9000, "json: edited value applied");
        // bits only / bare numbers
        j["camz"] = {{"bits", "0x41300000"}};
        j["core"]["life"] = 20;
        writeText(js, j.dump());
        expect(SaveStore::importFile(js.u8string(), &err) && SaveStore::current().camz == 11.0f &&
                   SaveStore::current().life == 20.0f, "json: bits-only and bare-number floats");
        // missing field / invalid values / not a save
        auto broken = j;
        broken["core"].erase("level");
        writeText(js, broken.dump());
        std::vector<uint8_t> before = current();
        expect(!SaveStore::importFile(js.u8string(), &err) && contains(err, "missing field core.level"), "json: missing field named (" + err + ")");
        expect(current() == before, "json: failed import leaves the save untouched");
        broken = j;
        broken["hiscore"] = {1, 2, 3, 4, 5};
        writeText(js, broken.dump());
        expect(!SaveStore::importFile(js.u8string(), &err) && contains(err, "descending"), "json: implausible values refused");
        writeText(js, "{\"hello\": 1}");
        expect(!SaveStore::importFile(js.u8string(), &err) && contains(err, "not a Newtonica save"), "json: foreign json refused");
        writeText(js, "{ not json");
        expect(!SaveStore::importFile(js.u8string(), &err) && contains(err, "not valid JSON"), "json: broken json refused");
        // NaN in a stale (not suspended) block survives the JSON round trip exactly
        std::vector<uint8_t> nanSave(SaveStore::kSize, 0);
        setU(nanSave, 47, 0x7fc00001);
        writeBytes(savePath, nanSave);
        SaveStore::exportJson(js.u8string(), &err);
        writeBytes(savePath, std::vector<uint8_t>(SaveStore::kSize, 0));
        expect(SaveStore::importFile(js.u8string(), &err) && current() == nanSave, "json: NaN bit pattern exact");
    }

    // ---- plausibility
    {
        auto bad = [&](const char* what, std::vector<uint8_t> b, const char* part) {
            SaveInfo s = SaveStore::parse(b);
            expect(!s.valid && contains(s.error, part), std::string("invalid: ") + what + " (" + s.error + ")");
            std::string err;
            std::vector<uint8_t> before = current();
            expect(!SaveStore::write(b, &err) && current() == before, std::string("write refused: ") + what);
        };
        std::vector<uint8_t> b = syntheticSuspended();
        expect(SaveStore::parse(b).valid, "synthetic suspended save valid");
        bad("675 bytes", std::vector<uint8_t>(675, 0), "676");
        auto t = b; setI(t, 0, 100000); bad("score > 99999", t, "99999");
        t = b; setI(t, 3, -5); bad("negative high score", t, "between 0 and 99999");
        t = b; setI(t, 2, 6000); bad("high scores not descending", t, "descending");
        t = b; setI(t, 6, 2); bad("continue flag 2", t, "impossible");
        t = b; setI(t, 48, 0); bad("level 0", t, "level");
        t = b; setI(t, 48, 100); bad("level 100", t, "level");
        t = b; setU(t, 47, 0x7fc00000); bad("NaN life", t, "life");
        t = b; setU(t, 20, 0x7f800000); bad("inf in the core matrix", t, "invalid number");
        t = b; setU(t, 60, 0xffc00000); bad("NaN in a meteor", t, "meteor");
        t = b; setI(t, 50, -1); bad("negative hit counter", t, "negative");
        t = b; setI(t, 6, 0); setI(t, 48, 0); setU(t, 47, 0x7fc00000);
        expect(SaveStore::parse(t).valid, "stale block of a finished game is not checked");
        std::string err;
        writeBytes(root / "short.dat", std::vector<uint8_t>(100, 1));
        expect(!SaveStore::importFile((root / "short.dat").u8string(), &err) && contains(err, "exactly 676"), "short .dat refused");
        std::vector<uint8_t> raw;
        expect(!SaveStore::read((root / "short.dat").u8string(), raw, &err) && contains(err, "100 bytes"), "read(): size message");
    }

    // ---- backups (keep 5, newest first, restore)
    {
        fs::remove_all(root / "data" / "backups", ec);
        std::vector<std::vector<uint8_t>> written;
        for (int i = 0; i < 8; i++) {
            std::vector<uint8_t> b = syntheticSuspended();
            setI(b, 0, 100 + i);
            std::string err;
            expect(SaveStore::write(b, &err), "write #" + std::to_string(i) + " " + err);
            written.push_back(b);
        }
        std::vector<std::string> bk = SaveStore::backups();
        expect(bk.size() == 5, "backups: last 5 kept (" + std::to_string(bk.size()) + ")");
        expect(!bk.empty() && contains(bk[0], (root / "data" / "backups").u8string()), "backups: in <data>/backups");
        expect(!bk.empty() && readAll(bk[0]) == written[6], "backups: newest = the save before the last write");
        expect(bk.size() == 5 && readAll(bk[4]) == written[2], "backups: oldest kept = 5 writes back");
        size_t n = SaveStore::backups().size();
        std::string again = SaveStore::backup();
        std::string again2 = SaveStore::backup();
        expect(again == again2 && SaveStore::backups().size() == n && readAll(again) == written[7], "backup: unchanged save not duplicated");
        std::string err;
        std::string target = SaveStore::backups()[2];
        std::vector<uint8_t> want = readAll(target);
        expect(SaveStore::restore(target, &err) && current() == want, "restore: save = backup " + err);
        expect(readAll(SaveStore::backups()[0]) == written[7], "restore: the replaced save was backed up first");
        expect(!SaveStore::restore((root / "short.dat").u8string(), &err), "restore: invalid backup refused");
        expect(!fs::exists(u8p(savePath + ".tmp"), ec), "atomic write: no .tmp left");
    }

    // ---- clear high scores / discard suspended game
    {
        std::vector<uint8_t> b = syntheticSuspended();
        std::string err;
        SaveStore::write(b, &err);
        expect(SaveStore::clearHighScores(&err), "clearHighScores " + err);
        SaveInfo s = SaveStore::current();
        expect(s.valid && s.score == 0 && s.hiscore[0] == 0 && s.hiscore[4] == 0 && s.suspended && s.level == 4,
               "clear: scores 0, suspended game kept");
        expect(readAll(SaveStore::backups()[0]) == b, "clear: backup taken first");
        std::vector<uint8_t> before = current();
        expect(SaveStore::discardSuspended(&err), "discardSuspended " + err);
        std::vector<uint8_t> after = current();
        s = SaveStore::current();
        expect(s.valid && !s.suspended && getI(after, 6) == 0, "discard: no suspended game");
        setI(before, 6, 0);
        expect(after == before, "discard: only the flag changed");
    }

    // ---- touchHLE sandbox
    {
        fs::path th = root / "touchHLE";
        std::vector<uint8_t> b = syntheticSuspended();
        writeBytes(th / "touchHLE_sandbox" / "com.other.app" / "Documents" / "other.dat", b);
        expect(SaveStore::findTouchHLESave(th.u8string()).empty(), "touchHLE: nothing found without the save");
        fs::path want = th / "touchHLE_sandbox" / "com.fieldsystem.newtonica" / "Documents" / "newtonica102.dat";
        writeBytes(want, b);
        std::string got = SaveStore::findTouchHLESave(th.u8string());
        expect(fs::equivalent(u8p(got), want, ec), "touchHLE: save found (" + got + ")");
        std::string err;
        expect(SaveStore::importFile(got, &err) && current() == b, "touchHLE: imported " + err);
    }

    // ---- iPhone backups
    {
        const std::string name = SaveStore::backupFileName();
        std::vector<uint8_t> b = syntheticSuspended();
        setI(b, 1, 7777);
        fs::path bk = root / "MobileSync" / "Backup";
        // new layout (iOS 10+): Manifest.db + binary Manifest.plist + xx/<sha1>
        fs::path newer = bk / "00008030-001A2B3C4D5E6F70";
        writeBytes(newer / "Manifest.plist", manifestPlist(false, true));
        writeText(newer / "Manifest.db", "SQLite format 3");
        writeBytes(newer / name.substr(0, 2) / name, b);
        writeText(newer / "ab" / "ab12cd", "other file");
        std::string err;
        std::string got = SaveStore::findInIPhoneBackup(newer.u8string(), &err);
        expect(fs::equivalent(u8p(got), newer / name.substr(0, 2) / name, ec), "iPhone backup, new layout: found " + err);
        expect(SaveStore::importFile(got, &err) && SaveStore::current().hiscore[0] == 7777, "iPhone backup: imported " + err);
        // old layout (iTunes 9/10): flat <sha1> + Manifest.mbdb + XML Manifest.plist
        fs::path older = bk / "0123456789abcdef0123456789abcdef01234567";
        writeBytes(older / "Manifest.plist", manifestPlist(false, false));
        writeText(older / "Manifest.mbdb", "mbdb");
        writeBytes(older / name, b);
        got = SaveStore::findInIPhoneBackup(older.u8string(), &err);
        expect(fs::equivalent(u8p(got), older / name, ec), "iPhone backup, old flat layout: found " + err);
        // very old (iTunes 8): <sha1>.mddata
        fs::path oldest = bk / "mddata-device";
        writeText(oldest / "Info.plist", "<plist><dict/></plist>");
        writeBytes(oldest / (name + ".mddata"), b);
        got = SaveStore::findInIPhoneBackup(oldest.u8string(), &err);
        expect(contains(got, ".mddata"), "iPhone backup, .mddata layout: found");
        // the Backup folder itself: newest device backup that has the save
        fs::last_write_time(newer, fs::file_time_type::clock::now() + std::chrono::hours(1), ec);
        got = SaveStore::findInIPhoneBackup(bk.u8string(), &err);
        expect(fs::equivalent(u8p(got), newer / name.substr(0, 2) / name, ec), "Backup folder: newest backup used");
        // encrypted
        fs::path enc = root / "enc" / "00008030-ENCRYPTED";
        writeBytes(enc / "Manifest.plist", manifestPlist(true, true));
        writeText(enc / "Manifest.db", "x");
        writeBytes(enc / name.substr(0, 2) / name, b);
        err.clear();
        got = SaveStore::findInIPhoneBackup(enc.u8string(), &err);
        expect(got.empty() && contains(err, "encrypted") && contains(err, "Encrypt local backup"), "encrypted backup detected (" + err + ")");
        fs::path encXml = root / "enc2" / "dev";
        writeBytes(encXml / "Manifest.plist", manifestPlist(true, false));
        got = SaveStore::findInIPhoneBackup(encXml.u8string(), &err);
        expect(got.empty() && contains(err, "encrypted"), "encrypted backup detected (XML Manifest.plist)");
        // app not in the backup
        fs::path none = root / "none" / "dev";
        writeBytes(none / "Manifest.plist", manifestPlist(false, true));
        got = SaveStore::findInIPhoneBackup(none.u8string(), &err);
        expect(got.empty() && contains(err, "not in this backup"), "backup without Newtonica (" + err + ")");
        // not a backup at all
        fs::create_directories(root / "random", ec);
        got = SaveStore::findInIPhoneBackup((root / "random").u8string(), &err);
        expect(got.empty() && contains(err, "not an iPhone backup"), "random folder: not a backup (" + err + ")");
    }

    // ---- Shortcuts (sandboxed with NEWTONICA_SHORTCUT_DIR)
    {
        fs::path sc = root / "shortcuts";
        setEnv("NEWTONICA_SHORTCUT_DIR", sc.u8string());
        std::string exe = Paths::exeDir() + "ntsave.exe";
        bool okAll = true;
        for (ShortcutPlace p : {ShortcutPlace::Desktop, ShortcutPlace::StartMenu}) {
            std::string dir = Shortcuts::dirFor(p);
            okAll &= contains(dir, sc.u8string());
            std::string err;
            fs::create_directories(u8p(dir), ec);
            bool made = Shortcuts::create(p, exe, "--play", Paths::exeDir(), exe, &err);
            expect(made && Shortcuts::exists(p) && fileExists(Shortcuts::pathFor(p)),
                   std::string("shortcut created in the sandbox: ") + Shortcuts::pathFor(p) + " " + err);
            expect(Shortcuts::remove(p) && !Shortcuts::exists(p), "shortcut removed");
        }
        expect(okAll, "shortcut dirs redirected");
    }

    fs::remove_all(root, ec);
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    printf("(%zu real saves, %.1fs, temp folder %s)\n", reals.size(), secs, ec ? "NOT removed" : "removed");
    printf("ntsave selftest %d/%d\n", gPass, gTotal);
    return gPass == gTotal ? 0 : 1;
}

int main(int argc, char** argv) {
    SDL_SetLogPriorities(SDL_LOG_PRIORITY_WARN);
    int i = 1;
    for (; i < argc; i++) {
        if (!strcmp(argv[i], "--portable")) Paths::forcePortable(true);
        else if (!strcmp(argv[i], "--docs") && i + 1 < argc) setEnv("NEWTONICA_DOCS", argv[++i]);
        else break;
    }
    if (i >= argc) return usage();
    std::string cmd = argv[i];
    std::vector<std::string> args(argv + i + 1, argv + argc);
    std::string a = args.empty() ? "" : args[0];
    std::string err;
    auto done = [&](bool ok) {
        if (!ok) fprintf(stderr, "error: %s\n", err.c_str());
        return ok ? 0 : 1;
    };
    if (cmd == "selftest") return selftest(args);
    if (cmd == "show") {
        std::string file = a.empty() ? SaveStore::path() : a;
        std::vector<uint8_t> b;
        printf("file:       %s\n", file.c_str());
        if (!SaveStore::read(file, b, &err)) return done(false);
        SaveInfo s = SaveStore::parse(b);
        printInfo(s);
        return s.valid ? 0 : 1;
    }
    if (cmd == "export") {
        if (a.empty()) return usage();
        if (a.size() > 4 && a.compare(a.size() - 4, 4, ".dat") == 0) {
            std::vector<uint8_t> b;
            if (!SaveStore::read(SaveStore::path(), b, &err)) return done(false);
            FILE* f = fopenU8(a, "wb");
            bool ok = f && fwrite(b.data(), 1, b.size(), f) == b.size();
            if (f) fclose(f);
            if (!ok) err = "can't write " + a;
            return done(ok);
        }
        return done(SaveStore::exportJson(a, &err));
    }
    if (cmd == "import") return a.empty() ? usage() : done(SaveStore::importFile(a, &err));
    if (cmd == "backup") {
        std::string f = SaveStore::backup();
        printf("%s\n", f.empty() ? "(no save to back up)" : f.c_str());
        return f.empty() ? 1 : 0;
    }
    if (cmd == "backups") {
        int n = 0;
        for (const auto& f : SaveStore::backups()) {
            std::vector<uint8_t> b;
            SaveInfo s = SaveStore::read(f, b) ? SaveStore::parse(b) : SaveInfo{};
            printf("%d  %s  best %d%s\n", n++, f.c_str(), s.hiscore[0], s.suspended ? "  (suspended game)" : "");
        }
        return 0;
    }
    if (cmd == "restore") {
        if (a.empty()) return usage();
        std::string f = a;
        if (a.find_first_not_of("0123456789") == std::string::npos) {
            auto v = SaveStore::backups();
            size_t k = (size_t)atoi(a.c_str());
            if (k >= v.size()) { err = "no backup #" + a; return done(false); }
            f = v[k];
        }
        return done(SaveStore::restore(f, &err));
    }
    if (cmd == "clear-scores") return done(SaveStore::clearHighScores(&err));
    if (cmd == "discard") return done(SaveStore::discardSuspended(&err));
    if (cmd == "touchhle") {
        std::string f = SaveStore::findTouchHLESave(a);
        printf("%s\n", f.empty() ? "(not found)" : f.c_str());
        return f.empty() ? 1 : 0;
    }
    if (cmd == "iphone") {
        std::string f = SaveStore::findInIPhoneBackup(a, &err);
        if (f.empty()) return done(false);
        printf("%s\n", f.c_str());
        return 0;
    }
    return usage();
}

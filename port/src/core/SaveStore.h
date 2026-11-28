// ntcore: Newtonica's save file, Documents/newtonica102.dat (LAUNCHER_PLAN.md §7.8).
// The file is the raw 676-byte (0x2a4) mSaveData struct of the original, byte-compatible with the
// iPhone (32-bit little-endian, every field 4 bytes). Layout (offsets):
//   0x000 int   score               (current/last game score)
//   0x004 int   hiscore[5]          (top 5, descending)
//   0x018 int   iscontinue          (1 = a suspended game can be continued)
//   0x01c core  { u32 stat; float axis[3]; float rot[2][2]; float rotMtx[2][16]; float life;
//                 int level; int score; int count; int miss; }        (0xb4 bytes)
//   0x0d0 meteo { int count; float radian; int launch; meteo[8] {u32 stat, type; float dist, spd;
//                 float pos[3], axis[3], rot[3]; float size;} }       (0x1cc bytes)
//   0x29c int   hiyoko
//   0x2a0 float camz
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace nt {

struct SaveInfo {
    bool valid = false;            // size 676 and plausible values
    std::string error;             // why not valid
    int score = 0;
    int hiscore[5] = {0, 0, 0, 0, 0};
    bool suspended = false;        // iscontinue
    int level = 0, coreScore = 0, count = 0, miss = 0;
    float life = 0, camz = 0;
    int hiyoko = 0;
};

class SaveStore {
public:
    static constexpr size_t kSize = 0x2a4;
    static std::string path();                          // <data>/Documents/newtonica102.dat
    static bool read(const std::string& file, std::vector<uint8_t>& out, std::string* err = nullptr);
    static SaveInfo parse(const std::vector<uint8_t>& bytes);
    static SaveInfo current();                          // parse(path()); valid=false if missing
    // Writes atomically after validating; backs up the current save first (keeps the last 5).
    static bool write(const std::vector<uint8_t>& bytes, std::string* err = nullptr);
    static std::string backup();                        // copy of the current save -> backups/, "" if none
    static std::vector<std::string> backups();          // newest first (full paths)
    static bool restore(const std::string& backupFile, std::string* err = nullptr);
    // JSON export/import (readable; all fields, floats exact via hex bit patterns)
    static bool exportJson(const std::string& file, std::string* err = nullptr);
    static bool importFile(const std::string& file, std::string* err = nullptr);   // .dat or .json
    static bool clearHighScores(std::string* err = nullptr);
    static bool discardSuspended(std::string* err = nullptr);
    // Import from the original game:
    //   touchHLE sandbox: <touchHLE dir>/touchHLE_sandbox/**/Documents/newtonica102.dat
    static std::string findTouchHLESave(const std::string& touchhleDir);
    //   iPhone backup folder (iTunes/Finder, unencrypted): the file is stored under
    //   SHA1("AppDomain-com.fieldsystem.newtonica-Documents/newtonica102.dat"), flat (old) or in a
    //   "<first 2 hex>/" subfolder (new). Returns "" + err (e.g. encrypted backup, app not in backup).
    static std::string findInIPhoneBackup(const std::string& backupDir, std::string* err = nullptr);
    static std::string backupFileName();                // the SHA-1 hex above
};

}  // namespace nt

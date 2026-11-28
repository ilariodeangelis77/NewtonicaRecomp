// ntcore: find, verify and import the user's own Newtonica dump (.ipa or newtonica.app folder).
// Only the bundle resources (PNG, CAF) are needed; the executable is never read, so FairPlay-encrypted
// App Store copies work too. Files are copied unmodified (the game decodes Apple CgBI PNGs itself).
#pragma once
#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace nt {

// ---------------------------------------------------------------- simple API (used by the game)
struct ImportReport {
    bool ok = false;
    int copied = 0, verified = 0, unknown = 0;  // unknown = present but hash differs (other version)
    std::vector<std::string> missing;
    std::string message;
};

// Candidate dumps: explicit path first, then *.ipa / *.app next to the executable, its parent folders
// (3 levels) and the current directory.
std::vector<std::string> findDumps(const std::string& explicitPath, const std::string& exeDir);
ImportReport importDump(const std::string& source, const std::string& assetsDir);
// true when assetsDir already holds every required resource
bool assetsComplete(const std::string& assetsDir, std::vector<std::string>* missing = nullptr);

// ---------------------------------------------------------------- launcher API (wizard, DATA tab)
enum class DumpStatus {
    Verified,        // bundle id ok + all 46 files match the manifest
    UnknownVersion,  // bundle id ok, all files present, some hashes differ -> "import anyway"
    NotNewtonica,    // an iOS app, but another bundle id (message names it)
    NotAnApp,        // not an .ipa / .app at all
    Incomplete,      // required files missing
    Compressed,      // .zip/.rar/.7z wrapper instead of the .ipa
    Unreadable,      // I/O error, damaged zip, permission denied
    NotFound,        // path does not exist / nothing found while scanning
};
const char* toString(DumpStatus s);

struct DumpCheck {
    DumpStatus status = DumpStatus::NotFound;
    std::string message;              // English, one or two sentences, says how to fix it
    std::string source;               // .ipa file or .app folder actually used
    std::string bundleId, version;    // from Info.plist (binary or XML plist)
    bool encryptedExecutable = false; // informative only (cryptid != 0): still fine
    int total = 0, ok = 0, missing = 0, modified = 0;
    std::vector<std::string> missingFiles, modifiedFiles;
};

// Recursive scan (depth <= 3) of a file/folder for candidates, best first.
std::vector<std::string> scanForDumps(const std::string& path);
// Common places: next to the exe and its parents, Downloads, Desktop, Documents, the last source.
std::vector<std::string> autoDetectDumps(const std::string& exeDir, const std::string& lastSource);
DumpCheck verifyDump(const std::string& source);

using DumpProgress = std::function<void(int done, int total, const std::string& item)>;
// Verifies, then copies the 46 files into assetsDir atomically (assetsDir.tmp, then rename).
// allowUnknown: accept DumpStatus::UnknownVersion. cancel may be null.
ImportReport importDumpChecked(const std::string& source, const std::string& assetsDir, bool allowUnknown,
                               const DumpProgress& progress, std::atomic<bool>* cancel);
bool removeImported(const std::string& assetsDir);
uint64_t importedSize(const std::string& assetsDir);

}  // namespace nt

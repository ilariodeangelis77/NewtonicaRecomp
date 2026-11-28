// Locations configured by the platform layer at startup.
#pragma once
#include <string>
namespace ios {
void setAssetsDir(const std::string& dir);     // imported bundle resources (PNG, CAF); also loads the
                                               // original data tables from <dir>/newtonica
bool loadExecutableData(const std::string& exePath);  // __DATA of the original executable -> NTDATA
bool executableDataLoaded();
void setDocumentsDir(const std::string& dir);  // app sandbox Documents/ (save file)
void setOverrideDir(const std::string& dir);   // optional loose-file overrides ("" = off)
std::string assetPath(const std::string& file);  // override dir first, then assets dir
const std::string& documentsDir();
// random(): 0 = Apple libc (default), 1 = touchHLE's xorshift32 (lock-step tests)
void setRandomMode(int mode);
}  // namespace ios

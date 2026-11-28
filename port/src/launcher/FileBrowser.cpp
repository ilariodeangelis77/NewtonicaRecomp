#include "launcher/FileBrowser.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <filesystem>

#include "core/Paths.h"
#include "launcher/ui/NewtUI.h"

namespace fs = std::filesystem;
using namespace nui;

namespace nl {
namespace {
std::string lower(std::string s) {
    for (auto& c : s) c = (char)tolower((unsigned char)c);
    return s;
}
std::string userDir(SDL_Folder f) {
    const char* p = SDL_GetUserFolder(f);
    return p ? p : "";
}
bool endsWith(const std::string& s, const std::string& x) {
    return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0;
}
}  // namespace

void FileBrowser::openFiles(const std::string& startDir, const std::vector<std::string>& exts,
                            const std::string& title, bool allowFolder) {
    generic_ = true;
    exts_ = exts;
    title_ = title;
    allowFolder_ = allowFolder;
    open_ = true;
    result_.clear();
    std::string d = startDir;
    if (d.empty() || !nt::dirExists(d)) d = userDir(SDL_FOLDER_DOCUMENTS);
    if (d.empty() || !nt::dirExists(d)) d = userDir(SDL_FOLDER_HOME);
    load(d);
}

void FileBrowser::open(const std::string& startDir) {
    generic_ = false;
    exts_.clear();
    title_ = "find your newtonica dump";
    allowFolder_ = true;
    open_ = true;
    result_.clear();
    std::string d = startDir;
    if (d.empty() || !nt::dirExists(d)) d = userDir(SDL_FOLDER_DOWNLOADS);
    if (d.empty() || !nt::dirExists(d)) d = userDir(SDL_FOLDER_HOME);
    load(d);
}

void FileBrowser::load(const std::string& dir) {
    dir_ = dir;
    entries_.clear();
    sel_ = 0;
    std::error_code ec;
    fs::path p = fs::u8path(dir);
    if (!dir.empty() && p.has_parent_path() && p.parent_path() != p && p.has_relative_path())
        entries_.push_back({".. (up one folder)", p.parent_path().u8string(), true, false});
    std::vector<Entry> dirs, files;
    if (!dir.empty()) {
        for (auto& e : fs::directory_iterator(p, fs::directory_options::skip_permission_denied, ec)) {
            std::string n = e.path().filename().u8string();
            if (n.empty() || n[0] == '.' || n[0] == '$') continue;
            std::error_code ec2;
            bool isDir = e.is_directory(ec2);
            std::string ln = lower(n);
            bool isApp = !generic_ && isDir && endsWith(ln, ".app");
            bool pick = !isDir && !generic_ && endsWith(ln, ".ipa");
            if (generic_) {
                bool match = exts_.empty();
                for (auto& x : exts_)
                    if (endsWith(ln, x)) match = true;
                pick = !isDir && match;
            }
            if (isApp || pick) files.push_back({n, e.path().u8string(), false, false});
            else if (isDir) dirs.push_back({n + "/", e.path().u8string(), true, false});
        }
    }
    auto byName = [](const Entry& a, const Entry& b) { return lower(a.name) < lower(b.name); };
    std::sort(dirs.begin(), dirs.end(), byName);
    std::sort(files.begin(), files.end(), byName);
    entries_.insert(entries_.end(), files.begin(), files.end());   // candidates first
    entries_.insert(entries_.end(), dirs.begin(), dirs.end());
    struct P { const char* name; SDL_Folder f; };
    for (P pl : {P{"home", SDL_FOLDER_HOME}, P{"desktop", SDL_FOLDER_DESKTOP}, P{"downloads", SDL_FOLDER_DOWNLOADS},
                 P{"documents", SDL_FOLDER_DOCUMENTS}}) {
        std::string d = userDir(pl.f);
        if (!d.empty()) entries_.push_back({std::string("> ") + pl.name, d, true, true});
    }
#if defined(_WIN32)
    for (char c = 'C'; c <= 'Z'; c++) {
        std::string d = std::string(1, c) + ":/";
        std::error_code e2;
        if (fs::exists(fs::u8path(d), e2)) entries_.push_back({"> drive " + d, d, true, true});
    }
#else
    entries_.push_back({"> /", "/", true, true});
#endif
    labels_.clear();
    for (auto& e : entries_) labels_.push_back(e.name);
}

bool FileBrowser::frame(Rect c) {
    if (!open_) return false;
    UI& u = ui();
    theme().text(title_, (float)c.x, (float)c.y, Theme::kLabel, pal::text);
    std::string shown = dir_;
    while (theme().textW(shown, Theme::kSmall, Role::Body) > c.w && shown.size() > 4) shown = "..." + shown.substr(4);
    theme().text(shown, (float)c.x, (float)c.y + 28, Theme::kSmall, pal::textDim, Align::Left, 0, Role::Body);
    Rect lr{c.x, c.y + 54, c.w, c.h - 54 - 52};
    if (u.focused().empty() || u.focused().rfind("fb.", 0) != 0) u.focus("fb.list");
    bool picked = false;
    const char* help = generic_ ? "Enter / A opens a folder or picks the file. Y uses the current folder."
                                : "Pick newtonica .ipa or the newtonica.app folder. Y uses the current folder.";
    if (u.list("fb.list", lr, labels_, sel_, help)) {
        if (sel_ >= 0 && sel_ < (int)entries_.size()) {
            const Entry& e = entries_[sel_];
            if (e.dir) load(e.path);
            else {
                result_ = e.path;
                picked = true;
            }
        }
    }
    int by = c.bottom() - 40;
    if (allowFolder_ && (u.button("fb.use", {c.x, by, 260, 40}, "use this folder", help) ||
                         (u.isFocused("fb.list") && input().hit(Act::Y)))) {
        result_ = dir_;
        picked = true;
    }
    if (u.button("fb.cancel", {c.right() - 180, by, 180, 40}, "cancel") || u.back()) {
        open_ = false;
        theme().sndBack();
    }
    if (picked) open_ = false;
    return picked;
}

}  // namespace nl

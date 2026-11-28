// Built-in, controller-navigable file browser (for when native dialogs are unavailable, e.g. a
// couch/Steam Deck game mode, or simply when you use a controller). Ported from the ZiGGURAT launcher.
#pragma once
#include <string>
#include <vector>

#include "launcher/ui/Gfx.h"

namespace nl {

class FileBrowser {
public:
    // Dump picker: .ipa files and .app folders are pickable, "use this folder" picks the folder.
    void open(const std::string& startDir = "");
    // Generic picker. exts = lower-case extensions incl. the dot; empty = any file.
    void openFiles(const std::string& startDir, const std::vector<std::string>& exts, const std::string& title,
                   bool allowFolder);
    bool isOpen() const { return open_; }
    void close() { open_ = false; }
    // Draws the browser inside `area`; returns true when the user picked a path (result()).
    bool frame(nui::Rect area);
    const std::string& result() const { return result_; }

private:
    struct Entry { std::string name, path; bool dir; bool place; };
    void load(const std::string& dir);
    std::vector<Entry> entries_;
    std::vector<std::string> labels_;
    std::string dir_, result_, title_;
    int sel_ = 0;
    bool open_ = false;
    bool generic_ = false, allowFolder_ = true;
    std::vector<std::string> exts_;
};

}  // namespace nl

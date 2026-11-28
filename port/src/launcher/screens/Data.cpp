// DATA tab (LAUNCHER_PLAN.md §7.1, §7.8, §7.10): game files, saves, folders, support info.
#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>

#include "core/FileIO.h"
#include "core/Paths.h"
#include "core/Reference.h"
#include "launcher/App.h"
#include "launcher/Layout.h"

namespace fs = std::filesystem;
using namespace nui;

namespace nl {

void App::refreshSave() {
    save_ = nt::SaveStore::current();
    backups_ = nt::SaveStore::backups();
    if (backupSel_ >= (int)backups_.size()) backupSel_ = 0;
    importedBytes_ = assetsReady() ? nt::importedSize(cfg_.assetsDir()) : 0;
}

void App::tabData(Rect c) {
    UI& u = ui();
    if (u.selector("data.page", {c.x, c.y, c.w, kRowH}, "page", {"game files", "saves"}, dataPage_,
                   "Left / right switches the page."))
        restoreOpen_ = false;
    Rect body{c.x, c.y + kRowH + 12, c.w, c.h - kRowH - 12};
    if (dataPage_ == 0) dataFilesPage(body);
    else dataSavesPage(body);
    if (u.focused().empty()) u.focus("data.page");
}

void App::dataFilesPage(Rect c) {
    UI& u = ui();
    int y = c.y;
    bool ok = assetsReady();
    std::string st = !ok ? "no game files imported"
                         : "game files ok  ·  newtonica " + (cfg_.game.dumpVersion.empty() ? std::string("?") : cfg_.game.dumpVersion) +
                               (cfg_.game.dumpVerified ? "  ·  verified" : "  ·  unverified version");
    if (ok && importedBytes_ > 0) {
        char b[48];
        snprintf(b, sizeof b, "  ·  %.1f mb", importedBytes_ / 1048576.0);
        st += b;
    }
    theme().text(st, (float)c.x + 16, (float)y, Theme::kBody, ok ? pal::good : pal::warn, Align::Left, (float)c.w - 32, Role::Body);
    y += 26;
    if (!cfg_.game.dumpSource.empty())
        theme().text("imported from " + shortPath(anonymizePath(cfg_.game.dumpSource), 90), (float)c.x + 16, (float)y,
                     Theme::kSmall, pal::textDim, Align::Left, (float)c.w - 32, Role::Body);
    y += 34;
    const int bw = (c.w - 12) / 2, bh = 40, gap = 6;
    auto cell = [&](int col, int r) { return Rect{c.x + col * (bw + 12), y + r * (bh + gap), bw, bh}; };
    if (u.button("data.reimport", cell(0, 0), "re-import game files", "Runs the import wizard again (e.g. after moving your copy)."))
        enterWizard(Wiz::Locate);
    u.setDisabled(!ok);
    if (u.button("data.remove", cell(1, 0), "remove imported files",
                 "Deletes the copied pictures and sounds from the data folder. Your own copy is not touched."))
        dlg_ = Dlg::RemoveFiles;
    u.setDisabled(false);
    if (u.button("data.open", cell(0, 1), "open data folder", "Settings, saves, backups and logs."))
        openFolder(nt::Paths::dataDir());
    if (u.button("data.logs", cell(1, 1), "open logs folder", "The last 10 logs of the game and of the launcher."))
        openFolder(nt::Paths::logsDir());
    u.setDisabled(!ok);
    if (u.button("data.assets", cell(0, 2), "open game files folder", "The imported pictures and sounds."))
        openFolder(cfg_.assetsDir());
    u.setDisabled(false);
    if (u.button("data.support", cell(1, 2), "copy support info",
                 "Version, system, displays, controllers and settings for a bug report. Your home folder is shown as ~."))
        copySupportInfo();
    y += 3 * (bh + gap) + 14;
    u.textBlock({c.x + 16, y, c.w - 32, c.bottom() - y},
                nt::Paths::portable()
                    ? "Portable mode is on: settings, saves and game files are kept in the data folder next to the launcher."
                    : "Settings, saves and game files are kept in your user folder (" + anonymizePath(nt::Paths::dataDir()) +
                          "). For portable mode, put an empty file named portable.txt next to the launcher.",
                Theme::kSmall + 1, pal::textDim);
}

void App::dataSavesPage(Rect c) {
    UI& u = ui();
    if (restoreOpen_) {
        theme().text("restore a backup", (float)c.x + 16, (float)c.y, Theme::kLabel, pal::text);
        std::vector<std::string> names;
        for (auto& b : backups_) names.push_back(fs::u8path(b).filename().u8string());
        if (names.empty()) names.push_back("(no backups yet)");
        Rect lr{c.x + 16, c.y + 36, c.w - 32, c.h - 36 - 56};
        if (u.focused().empty() || u.focused() == "data.page") u.focus("sv.list");
        bool act = u.list("sv.list", lr, names, backupSel_, "The last 5 backups, newest first. Enter restores the selected one.");
        int by = c.bottom() - 44;
        if ((u.button("sv.dorestore", {c.x + 16, by, 260, 40}, "restore") || act) && !backups_.empty()) {
            std::string err;
            if (nt::SaveStore::restore(backups_[backupSel_], &err)) toast("backup restored (the current save was backed up first)");
            else toast("could not restore: " + err, 6, true);
            restoreOpen_ = false;
            refreshSave();
            setFocus("sv.restore");
        }
        if (u.button("sv.cancel", {c.right() - 196, by, 180, 40}, "cancel") || u.back()) {
            restoreOpen_ = false;
            theme().sndBack();
            setFocus("sv.restore");
        }
        return;
    }
    int off = u.beginScroll("saves", c);
    int y = c.y;
    // ---- what is in the save
    Rect hs{c.x, y - off, 300, 6 * 30 + 12};
    theme().band(hs, false, 1.0f);
    theme().text("high scores", (float)hs.x + 16, (float)hs.y + 8, Theme::kLabel * 0.85f, pal::text);
    if (save_.valid) {
        for (int i = 0; i < 5; i++) {
            float ry = (float)hs.y + 40 + i * 30;
            theme().textMid(std::to_string(i + 1), (float)hs.x + 18, ry, 28, Theme::kLabel * 0.85f, pal::textDim);
            theme().textMid(std::to_string(save_.hiscore[i]), (float)hs.x, ry, 28, Theme::kLabel * 0.85f, pal::textSoft,
                            Align::Right, (float)hs.w - 18);
        }
    } else {
        u.textBlock({hs.x + 16, hs.y + 44, hs.w - 32, 120},
                    save_.error.empty() || save_.error == "missing" ? "No save yet: play a game first." : "The save cannot be read: " + save_.error,
                    Theme::kBody, pal::textDim);
    }
    int ix = c.x + 324, iw = c.w - 324;
    float iy = (float)(y - off) + 6;
    auto info = [&](const std::string& k, const std::string& v, Color col = pal::textSoft) {
        theme().text(k, (float)ix, iy, Theme::kBody, pal::textDim, Align::Left, 220, Role::Body);
        theme().text(v, (float)ix + 230, iy, Theme::kBody, col, Align::Left, (float)iw - 230, Role::Body);
        iy += 28;
    };
    if (save_.valid) {
        info("last score", std::to_string(save_.score));
        if (save_.suspended) {
            info("suspended game", "level " + std::to_string(save_.level) + "  ·  score " + std::to_string(save_.coreScore), pal::pink);
            info("life", std::to_string((int)std::lround(save_.life)) + " / 100");
        } else {
            info("suspended game", "none");
        }
        char z[32];
        snprintf(z, sizeof z, "%.1f", save_.camz);
        info("camera zoom", z);
    }
    info("backups", std::to_string(backups_.size()) + " (the last 5 are kept)");
    y += hs.h + 16;
    // ---- actions
    const int bw = (c.w - 24) / 3, bh = 40, gap = 6;
    auto cell = [&](int col, int r) { return Rect{c.x + col * (bw + 12), y - off + r * (bh + gap), bw, bh}; };
    bool has = save_.valid;
    u.setDisabled(!has);
    if (u.button("sv.expdat", cell(0, 0), "export .dat", "The raw save, byte-compatible with the iPhone game."))
        openDialog(Pick::SaveExportDat);
    if (u.button("sv.expjson", cell(1, 0), "export .json", "A readable copy of the save that can be imported again."))
        openDialog(Pick::SaveExportJson);
    u.setDisabled(false);
    if (u.button("sv.import", cell(2, 0), "import save", "A .dat or .json save. Your current save is backed up first."))
        openDialog(Pick::SaveImport);
    u.setDisabled(!has);
    if (u.button("sv.backup", cell(0, 1), "back up now", "Copies the current save into the backups folder.")) {
        std::string b = nt::SaveStore::backup();
        toast(b.empty() ? "nothing to back up" : "backup made: " + fs::u8path(b).filename().u8string(), 4, b.empty());
        refreshSave();
    }
    u.setDisabled(backups_.empty());
    if (u.button("sv.restore", cell(1, 1), "restore", "Pick one of the last 5 backups.")) {
        restoreOpen_ = true;
        backupSel_ = 0;
        setFocus("sv.list");
    }
    u.setDisabled(false);
    if (u.button("sv.touchhle", cell(2, 1), "touchhle save", "Imports the save of the original game run in touchHLE."))
        importFromTouchHle();
    if (u.button("sv.iphone", cell(0, 2), "iphone backup",
                 "Finds the save in an unencrypted iTunes / Finder backup of your iPhone."))
        importFromIPhoneBackup();
    u.setDisabled(!has);
    if (u.button("sv.clear", cell(1, 2), "clear scores", "Deletes the five high scores (asks twice, backs up first)."))
        dlg_ = Dlg::ClearScores1;
    u.setDisabled(!has || !save_.suspended);
    if (u.button("sv.discard", cell(2, 2), "discard game", "Removes the game you left in the middle."))
        dlg_ = Dlg::Discard;
    u.setDisabled(false);
    y += 3 * (bh + gap) + 10;
    theme().text("save file: " + shortPath(anonymizePath(nt::SaveStore::path()), 90), (float)c.x + 16, (float)(y - off),
                 Theme::kSmall, pal::textDim, Align::Left, (float)c.w - 32, Role::Body);
    y += 26;
    u.endScroll(y - c.y);
}

// ------------------------------------------------------------------ picked files
void App::saveImportPreview(const std::string& file) {
    pendingSaveFile_ = file;
    pendingSave_ = {};
    std::vector<uint8_t> bytes;
    std::string err;
    std::string ext = lowerAscii(fs::u8path(file).extension().u8string());
    if (ext != ".json") {
        if (!nt::SaveStore::read(file, bytes, &err)) {
            dlgText_ = "This file cannot be read: " + err;
            dlg_ = Dlg::Info;
            return;
        }
        pendingSave_ = nt::SaveStore::parse(bytes);
        if (!pendingSave_.valid) {
            dlgText_ = "This is not a Newtonica save (" + pendingSave_.error + "). Saves are 676-byte newtonica102.dat files.";
            dlg_ = Dlg::Info;
            return;
        }
        dlg_ = Dlg::ImportSave;
    } else {
        // the JSON form is validated by SaveStore::importFile itself
        std::string e2;
        if (nt::SaveStore::importFile(file, &e2)) toast("save imported (the previous one was backed up)");
        else toast("could not import: " + e2, 6, true);
        refreshSave();
    }
}

void App::importFromTouchHle() {
    std::string exe = nt::Reference::findTouchHLE(cfg_.extras.touchhlePath);
    if (!exe.empty()) {
        std::string f = nt::SaveStore::findTouchHLESave(fs::u8path(exe).parent_path().u8string());
        if (!f.empty()) {
            saveImportPreview(f);
            return;
        }
    }
    toast("choose the touchHLE folder");
    openDialog(Pick::TouchHle);
}

void App::importFromIPhoneBackup() {
    std::vector<std::string> roots;
    if (const char* a = SDL_getenv("APPDATA")) roots.push_back(std::string(a) + "/Apple Computer/MobileSync/Backup");
    if (const char* h = SDL_GetUserFolder(SDL_FOLDER_HOME)) {
        roots.push_back(std::string(h) + "Apple/MobileSync/Backup");
        roots.push_back(std::string(h) + "Library/Application Support/MobileSync/Backup");
    }
    for (auto& r : roots) {
        std::error_code ec;
        if (!fs::is_directory(fs::u8path(r), ec)) continue;
        for (auto& e : fs::directory_iterator(fs::u8path(r), ec)) {
            if (!e.is_directory(ec)) continue;
            std::string err, f = nt::SaveStore::findInIPhoneBackup(e.path().u8string(), &err);
            if (!f.empty()) {
                saveImportPreview(f);
                return;
            }
        }
    }
    toast("choose the iPhone backup folder");
    openDialog(Pick::IosBackup);
}

void App::onPicked(Pick kind, const std::string& path) {
    if (path.empty()) return;
    switch (kind) {
        case Pick::Dump:
        case Pick::DumpFolder:
            if (screen_ != Screen::Wizard) enterWizard(Wiz::Locate);
            startScan(path);
            break;
        case Pick::SaveImport: saveImportPreview(path); break;
        case Pick::SaveExportDat: {
            std::vector<uint8_t> bytes;
            std::string err, out = path;
            if (lowerAscii(fs::u8path(out).extension().u8string()) != ".dat") out += ".dat";
            bool ok = nt::SaveStore::read(nt::SaveStore::path(), bytes, &err);
            if (ok) {
                std::ofstream f(nt::u8p(out), std::ios::binary);
                ok = f && f.write((const char*)bytes.data(), (std::streamsize)bytes.size()).good();
                if (!ok) err = "cannot write the file";
            }
            if (ok) toast("save exported: " + fs::u8path(out).filename().u8string());
            else toast("export failed: " + err, 6, true);
            break;
        }
        case Pick::SaveExportJson: {
            std::string err, out = path;
            if (lowerAscii(fs::u8path(out).extension().u8string()) != ".json") out += ".json";
            if (nt::SaveStore::exportJson(out, &err)) toast("save exported: " + fs::u8path(out).filename().u8string());
            else toast("export failed: " + err, 6, true);
            break;
        }
        case Pick::TouchHle: {
            std::string f = nt::SaveStore::findTouchHLESave(path);
            if (f.empty()) {
                dlgText_ = "No Newtonica save was found in that folder. Look for touchHLE_sandbox inside the touchHLE folder.";
                dlg_ = Dlg::Info;
            } else saveImportPreview(f);
            break;
        }
        case Pick::IosBackup: {
            std::string err, f = nt::SaveStore::findInIPhoneBackup(path, &err);
            if (f.empty()) {
                dlgText_ = err.empty() ? "Newtonica's save was not found in this backup." : err;
                dlg_ = Dlg::Info;
            } else saveImportPreview(f);
            break;
        }
        default: break;
    }
}

}  // namespace nl

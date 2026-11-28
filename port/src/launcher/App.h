// Newtonica launcher application: first-run wizard + tabbed settings + game launch
// (LAUNCHER_PLAN.md §5, §6, §7). Ported from the ZiGGURAT launcher's App (same wizard/home/tab flow,
// Apply & test, crash panel, CLI); English only, no Steam.
// The screens live in screens/*.cpp as App member functions.
#pragma once
#include <atomic>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/Config.h"
#include "core/DumpImport.h"
#include "core/SaveStore.h"
#include "launcher/FileBrowser.h"
#include "launcher/Launch.h"
#include "launcher/ui/NewtUI.h"

namespace nl {

struct Options {
    bool play = false, fullscreen = false, reimport = false, fallbackTheme = false;
    // test hooks (NUI_SCREEN / NUI_SHOT / NUI_SHOT_MS)
    std::string screen, shot;
    int shotMs = 1500;
};

// Background job (dump scan/verify/import) with progress.
struct Job {
    std::thread th;
    std::atomic<bool> running{false}, done{false}, cancel{false};
    std::atomic<int> cur{0}, total{0};
    std::mutex m;
    std::string item;
    void join() { if (th.joinable()) th.join(); }
};

class App {
public:
    int run(const Options& o);

private:
    enum class Screen { Wizard, Main };
    enum class Wiz { Welcome, Locate, Checking, Result, Importing, Setup, Done };
    enum Tab { Home, Display, Audio, Controls, Game, Shortcuts, Data, About, TabCount };
    enum class Dlg { None, Keep, Crash, ConfigError, RemoveFiles, ClearScores1, ClearScores2, Discard, ImportSave,
                     Info, Notice };

    // ---- frames
    void header();
    void wizardFrame();
    void mainFrame();
    void footer(bool tabs);
    void overlays();
    // tabs (screens/*.cpp); c = content area inside the panel
    void tabHome(nui::Rect c);
    void tabDisplay(nui::Rect c);
    void tabAudio(nui::Rect c);
    void tabControls(nui::Rect c);
    void tabGame(nui::Rect c);
    void tabShortcuts(nui::Rect c);
    void tabData(nui::Rect c);
    void tabAbout(nui::Rect c);
    void dataFilesPage(nui::Rect c);
    void dataSavesPage(nui::Rect c);
    void controlsTest(nui::Rect area);
    // bottom bar of a settings tab: returns the remaining content rect above it
    nui::Rect bottomBar(nui::Rect c, int& barY);
    bool defaultsButton(const std::string& id, nui::Rect r, const char* section);

    // ---- actions
    void startScan(const std::string& path);
    void startImport(bool allowUnknown);
    void startAutoDetect();
    void onImported();
    void play(const std::vector<std::string>& extra = {});
    void startPreview();
    void pollGame();
    void saveConfig();
    void reloadTheme(bool crossfade);
    bool assetsReady() const { return assetsOk_; }
    void refreshAssets();
    std::string supportInfo() const;
    void copySupportInfo();
    void openFolder(const std::string& path);
    void enterWizard(Wiz step);
    void toast(const std::string& text, double seconds = 4, bool error = false);
    void setFocus(const std::string& id) { pendingFocus_ = id; }
    void refreshDisplayLists();
    void refreshAudioDevices();
    void refreshShortcuts();
    void refreshSave();
    void applyAudio();
    // native dialogs (results arrive on another thread)
    enum class Pick { None, Dump, DumpFolder, SaveImport, SaveExportDat, SaveExportJson, TouchHle, IosBackup };
    void openDialog(Pick kind);
    void onPicked(Pick kind, const std::string& path);
    void saveImportPreview(const std::string& file);
    void importFromTouchHle();
    void importFromIPhoneBackup();
    void setupTestScreen(const std::string& name);

    // ---- state
    Options opt_;
    nt::Config& cfg_ = nt::Config::get();
    Screen screen_ = Screen::Main;
    Wiz wiz_ = Wiz::Welcome;
    int tab_ = Home;
    bool quit_ = false;
    double now_ = 0;
    std::string fontsDir_;

    // wizard
    Job job_;
    std::string dumpPath_;
    nt::DumpCheck check_;
    nt::ImportReport import_;
    std::vector<std::string> candidates_;
    std::thread detectTh_;
    std::atomic<bool> detecting_{false};
    std::mutex detectMutex_;
    std::vector<std::string> detected_;
    FileBrowser browser_;
    Pick browserKind_ = Pick::None;
    int setupPreset_ = 0;
    std::mutex dialogMutex_;
    std::string dialogResult_;
    Pick dialogKind_ = Pick::None;
    bool dialogFailed_ = false;
    bool fakeJob_ = false;   // test screens: show a job state without running it

    // game process
    GameProcess game_;
    bool previewRunning_ = false;
    double keepUntil_ = 0;
    nt::DisplayCfg displayBefore_;
    int crashCode_ = 0;
    std::vector<std::string> crashLines_;
    std::string crashLog_;
    Dlg dlg_ = Dlg::None;
    std::string dlgText_;
    std::string toast_;
    bool toastError_ = false;
    double toastUntil_ = 0;

    // display/audio lists
    std::vector<std::string> monitors_, fsModes_;
    std::vector<int> scales_;
    std::vector<std::string> audioDevices_;
    std::string audioDeviceOpen_;

    // saves
    nt::SaveInfo save_;
    std::vector<std::string> backups_;
    int backupSel_ = 0;
    bool restoreOpen_ = false;
    std::string pendingSaveFile_;
    nt::SaveInfo pendingSave_;
    int dataPage_ = 0;
    uint64_t importedBytes_ = 0;

    // shortcuts
    bool deskLink_ = false, startLink_ = false;

    // controls
    int ctlPage_ = 0;
    std::string captureAction_;   // "pad:<action>" / "key:<action>" while waiting for a press
    double captureUntil_ = 0;
    bool captureTrigL_ = false, captureTrigR_ = false;
    float testSpinX_ = 0, testSpinY_ = 0, testRotX_ = 0, testRotY_ = 0, testZoom_ = 1;
    float testPx_ = 0.5f, testPy_ = 0.5f;
    Uint64 testLastNs_ = 0;

    // theme crossfade
    nui::Tex fadeFrom_;
    double fadeStart_ = -10;
    std::string pendingFocus_;
    double lastFrame_ = 0;
    bool assetsOk_ = false;
};

}  // namespace nl

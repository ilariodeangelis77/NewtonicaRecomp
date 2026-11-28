// Starting the game process and watching it (LAUNCHER_PLAN.md §2, §7.10).
#pragma once
#include <atomic>
#include <string>
#include <thread>
#include <vector>

namespace nl {

class GameProcess {
public:
    ~GameProcess();
    // Starts <exeDir>/newtonica(.exe) with --from-launcher (+ --portable) and extra args.
    bool start(const std::vector<std::string>& extraArgs, std::string& error);
    bool running() const { return running_; }
    // True once after the process ended; exitCode() is valid then.
    bool finished();
    int exitCode() const { return exitCode_; }
    static std::string gameExe();
    static std::string launcherExe();

private:
    std::thread waiter_;
    std::atomic<bool> running_{false}, finished_{false};
    int exitCode_ = 0;
};

// Newest log file written by the game (<data>/logs/game-*.log), or "".
std::string newestGameLog();

}  // namespace nl

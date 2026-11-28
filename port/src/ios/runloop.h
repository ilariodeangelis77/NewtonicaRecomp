// Virtual-clock run loop driving NSTimers (the display link timer, accelerometer and the game's own
// timers) in fire-date order.
#pragma once
namespace ios {
double runLoopNow();
void runTimersUntil(double t);  // fire every timer due at or before t, in order
double nextTimerFireDate();
}  // namespace ios
void ios_setOpenURLHook(bool (*fn)(const char*));  // return true to swallow the URL
void ios_setExitHook(void (*fn)(int));

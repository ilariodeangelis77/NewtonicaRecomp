// NewtUI background (LAUNCHER_PLAN.md §4.3): black space with a twinkling starfield over the whole
// window (including the letterbox), the game's real 3D core turning slowly in the lower right
// (scene::CoreScene, once the game files are imported) or a procedural wireframe sphere before that,
// and the mascot chick that flies across now and then (click it: rocket sound).
#pragma once
#include <vector>

#include "launcher/ui/Gfx.h"
#include "platform/CoreScene.h"

namespace nui {

class Background {
public:
    // Call after the theme (re)loaded. useCore: try the real CoreScene (game files present).
    void reset(bool useCore);
    void shutdown();
    // dt in seconds. paused: window unfocused / static background (nothing animates).
    void update(double now, double dt, bool paused);
    void draw(double now);
    // Returns true when the pointer click hit the chick (consumed).
    bool click(float x, float y);
    void kick(float boost = 1.0f);         // confirm: the core spins faster for a moment
    void forceChick(double now) { nextChick_ = now; }
    void setCoreAlpha(float a) { coreTarget_ = a; }
    bool coreReal() const { return coreReady_; }
    RectF coreRect() const;                // logical viewport of the core

private:
    struct Star { float x, y, size, phase, speed; bool sprite; float rot; };
    std::vector<Star> stars_;
    scene::CoreScene core_;
    bool coreReady_ = false, coreInit_ = false;
    float coreAlpha_ = 0, coreTarget_ = 1;
    double tickAcc_ = 0;
    float spin_ = 0, boost_ = 0;           // procedural sphere rotation
    // chick
    double nextChick_ = 25, chickStart_ = -1;
    float chickY_ = 0, chickDir_ = 1, chickSpeed_ = 1, chickFlee_ = 0;
    float chickX(double now) const;
    float chickYAt(double now) const;
    struct Feather { float x, y, vx, vy, rot, life; };
    std::vector<Feather> feathers_;
    double lastNow_ = 0;
    void drawSphere(float cx, float cy, float r, float alpha) const;
};

Background& background();

}  // namespace nui

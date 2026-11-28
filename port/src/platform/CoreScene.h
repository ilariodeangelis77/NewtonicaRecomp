// The game's 3D core as a stand-alone scene (LAUNCHER_PLAN.md §4.3, §8.6): the original CCore (and
// its stars), lit and textured exactly like in -[newtonica initDrawEnv] / -[newtonica draw], drawn
// into a viewport of the caller's GL context. Used by the launcher's animated background.
// Requirements: an OpenGL 2.1 compatibility context is current, ios::setAssetsDir() points at the
// imported game files. All GL state the scene changes is saved and restored (glPushAttrib).
#pragma once

namespace scene {

class CoreScene {
public:
    bool init();                 // false if the game files are missing (caller uses its fallback)
    void shutdown();
    // One 30 Hz logic step: the core turns slowly (a gentle continuous spin), stars twinkle.
    void tick();
    // Draws into the viewport (pixels, GL origin bottom-left). alpha fades the whole scene (0..1).
    // spinBoost adds extra rotation speed for a moment (e.g. on confirm).
    void render(int x, int y, int w, int h, float alpha);
    void kick(float spinBoost);
    bool ready() const { return ready_; }

private:
    bool ready_ = false;
    void* impl_ = nullptr;
};

}  // namespace scene

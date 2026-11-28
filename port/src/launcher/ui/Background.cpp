#include "launcher/ui/Background.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <random>

#include "core/TestHooks.h"
#include "launcher/ui/Theme.h"

namespace nui {

Background& background() {
    static Background b;
    return b;
}

namespace {
std::mt19937& rng() {
    static std::mt19937 r(20081104u);
    return r;
}
float frand(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng()); }
}  // namespace

void Background::reset(bool useCore) {
    if (stars_.empty()) {
        // generous area so a wide/tall window's letterbox is covered too
        for (int i = 0; i < 420; i++) {
            Star s;
            s.x = frand(-700, kW + 700);
            s.y = frand(-400, kH + 400);
            s.size = frand(0.8f, 2.2f);
            s.phase = frand(0, 6.28f);
            s.speed = frand(0.6f, 2.4f);
            s.sprite = i % 26 == 0;
            s.rot = frand(0, 6.28f);
            if (s.sprite) s.size = frand(7, 13);
            stars_.push_back(s);
        }
    }
    if (coreInit_) {
        core_.shutdown();
        coreInit_ = false;
    }
    coreReady_ = false;
    if (useCore && !nt::testEnv("NUI_NO_CORE")) {
        coreInit_ = true;
        coreReady_ = core_.init();
        SDL_Log("nui: 3D core background %s", coreReady_ ? "ready" : "not available (procedural sphere)");
    }
    coreAlpha_ = 0;
}

void Background::shutdown() {
    if (coreInit_) core_.shutdown();
    coreInit_ = coreReady_ = false;
}

void Background::kick(float boost) {
    boost_ = std::min(4.0f, boost_ + boost);
    if (coreReady_) core_.kick(boost);
}

RectF Background::coreRect() const {
    // lower right of the canvas, partly behind the content panel (the core turns slowly there)
    return {650, 360, 440, 440};
}

void Background::update(double now, double dt, bool paused) {
    lastNow_ = now;
    coreAlpha_ += (coreTarget_ - coreAlpha_) * (float)std::min(1.0, dt * 1.5);
    if (paused) return;
    boost_ = std::max(0.0f, boost_ - (float)dt * 1.5f);
    spin_ += (float)dt * (0.18f + boost_ * 0.8f);
    if (coreReady_) {
        tickAcc_ += dt;
        int n = 0;
        while (tickAcc_ >= 1.0 / 30 && n++ < 4) {
            core_.tick();
            tickAcc_ -= 1.0 / 30;
        }
        if (tickAcc_ > 0.2) tickAcc_ = 0;
    }
    // chick
    if (theme().real() && theme().chick()) {
        if (chickStart_ < 0 && now >= nextChick_) {
            chickStart_ = now;
            chickDir_ = frand(0, 1) < 0.5f ? 1.0f : -1.0f;
            chickY_ = frand(60, 200);
            chickSpeed_ = frand(70, 110);
            chickFlee_ = 0;
        }
        if (chickStart_ >= 0) {
            if (chickFlee_ > 0) chickFlee_ += (float)dt;
            float x = chickX(now);
            if (frand(0, 1) < dt * 3) {
                Feather f{x, chickYAt(now), -chickDir_ * frand(10, 30), frand(-10, 20), frand(0, 6.28f), 1.6f};
                feathers_.push_back(f);
            }
            RectF v = gfx().visible();
            if ((chickDir_ > 0 && x > v.x + v.w + 80) || (chickDir_ < 0 && x < v.x - 80) ||
                chickYAt(now) < v.y - 80) {
                chickStart_ = -1;
                nextChick_ = now + frand(45, 110);
            }
        }
    }
    for (auto& f : feathers_) {
        f.x += f.vx * (float)dt;
        f.y += f.vy * (float)dt;
        f.vy += 12 * (float)dt;
        f.rot += (float)dt;
        f.life -= (float)dt;
    }
    feathers_.erase(std::remove_if(feathers_.begin(), feathers_.end(), [](const Feather& f) { return f.life <= 0; }),
                    feathers_.end());
}

float Background::chickX(double now) const {
    RectF v = gfx().visible();
    float t = (float)(now - chickStart_);
    float x0 = chickDir_ > 0 ? v.x - 60 : v.x + v.w + 60;
    return x0 + chickDir_ * (t * chickSpeed_ + chickFlee_ * chickFlee_ * 600);
}

float Background::chickYAt(double now) const {
    float t = (float)(now - chickStart_);
    return chickY_ + std::sin(t * 2.2f) * 14 - chickFlee_ * chickFlee_ * 300;
}

bool Background::click(float x, float y) {
    if (chickStart_ < 0 || chickFlee_ > 0) return false;
    float cx = chickX(lastNow_), cy = chickYAt(lastNow_);
    if (std::fabs(x - cx) < 34 && std::fabs(y - cy) < 28) {
        chickFlee_ = 0.001f;
        theme().sndRocket();
        for (int i = 0; i < 6; i++)
            feathers_.push_back({cx, cy, frand(-60, 60), frand(-60, 10), frand(0, 6.28f), 2.0f});
        return true;
    }
    return false;
}

void Background::drawSphere(float cx, float cy, float r, float alpha) const {
    // procedural stand-in for the core: a turning wireframe sphere in the core's pink/purple
    auto& g = gfx();
    g.fillEllipse(cx, cy, r * 1.02f, r * 1.02f, Color(0, 0, 0, (uint8_t)(200 * alpha)), 64);
    theme().glow(cx, cy, r * 2.6f, pal::purple.fade(0.22f * alpha));
    const int lat = 9, lon = 14, seg = 40;
    float tilt = 0.42f, ct = std::cos(tilt), st = std::sin(tilt);
    auto project = [&](float x, float y, float z, float& sx, float& sy, float& depth) {
        float a = spin_;
        float x1 = x * std::cos(a) + z * std::sin(a), z1 = -x * std::sin(a) + z * std::cos(a);
        float y2 = y * ct - z1 * st, z2 = y * st + z1 * ct;
        sx = cx + x1 * r;
        sy = cy + y2 * r;
        depth = z2;
    };
    auto segLine = [&](float ax, float ay, float az, float bx, float by, float bz, Color base) {
        float x0, y0, d0, x1, y1, d1;
        project(ax, ay, az, x0, y0, d0);
        project(bx, by, bz, x1, y1, d1);
        float d = (d0 + d1) * 0.5f;          // -1 back .. 1 front
        float k = 0.25f + 0.75f * (d * 0.5f + 0.5f);
        g.line(x0, y0, x1, y1, d > 0 ? 1.3f : 1.0f, base.fade(k * alpha));
    };
    for (int i = 1; i < lat; i++) {
        float phi = -1.5707963f + 3.14159265f * i / lat, y = std::sin(phi), rr = std::cos(phi);
        Color c = Color::lerp(pal::pink, pal::purple, (float)i / lat);
        for (int s = 0; s < seg; s++) {
            float a0 = 6.2831853f * s / seg, a1 = 6.2831853f * (s + 1) / seg;
            segLine(rr * std::cos(a0), y, rr * std::sin(a0), rr * std::cos(a1), y, rr * std::sin(a1), c);
        }
    }
    for (int j = 0; j < lon; j++) {
        float th = 3.14159265f * j / lon;
        for (int s = 0; s < seg; s++) {
            float p0 = 6.2831853f * s / seg, p1 = 6.2831853f * (s + 1) / seg;
            Color c = Color::lerp(pal::pink, pal::purple, 0.5f + 0.5f * std::sin(p0));
            segLine(std::cos(p0) * std::cos(th), std::sin(p0), std::cos(p0) * std::sin(th),
                    std::cos(p1) * std::cos(th), std::sin(p1), std::cos(p1) * std::sin(th), c);
        }
    }
}

void Background::draw(double now) {
    auto& g = gfx();
    RectF v = g.visible();
    // stars
    for (const Star& s : stars_) {
        if (s.x < v.x - 20 || s.x > v.x + v.w + 20 || s.y < v.y - 20 || s.y > v.y + v.h + 20) continue;
        float tw = 0.55f + 0.45f * std::sin((float)now * s.speed + s.phase);
        if (s.sprite) theme().star(s.x, s.y, s.size, Color(255, 255, 255).fade(0.35f + 0.4f * tw), s.rot);
        else g.fillF(s.x - s.size / 2, s.y - s.size / 2, s.size, s.size, Color(255, 255, 255).fade(0.25f + 0.6f * tw));
    }
    // core
    RectF cr = coreRect();
    if (coreReady_) {
        int x, y, w, h;
        g.toPixels(cr, x, y, w, h);
        core_.render(x, y, w, h, std::clamp(coreAlpha_, 0.0f, 1.0f));
        g.begin2DState();
    } else {
        drawSphere(cr.x + cr.w / 2, cr.y + cr.h / 2, cr.w * 0.27f, std::clamp(coreAlpha_, 0.0f, 1.0f) * 0.85f);
    }
    // chick + feathers
    if (theme().real()) {
        for (auto& f : feathers_)
            if (theme().feather())
                g.drawCentered(theme().feather(), f.x, f.y, 14, 15, f.rot, Color(255, 255, 255).fade(std::min(1.0f, f.life)));
        if (chickStart_ >= 0 && theme().chick()) {
            // the sprites face left; clicked, the chick turns into its rocket form and shoots away
            float x = chickX(now), y = chickYAt(now);
            bool rocket = chickFlee_ > 0 && theme().rocket();
            const Tex& t = rocket ? theme().rocket() : theme().chick();
            RectF src{0, 0, (float)t.w, (float)t.h};
            if (chickDir_ > 0) { src.x = src.w; src.w = -src.w; }
            float w = t.w * 1.5f, h = t.h * 1.5f;
            if (rocket) theme().glow(x - chickDir_ * w * 0.5f, y + 2, 46, pal::pink.fade(0.7f));
            g.drawRegion(t, src, {x - w / 2, y - h / 2, w, h});
        }
    }
}

}  // namespace nui

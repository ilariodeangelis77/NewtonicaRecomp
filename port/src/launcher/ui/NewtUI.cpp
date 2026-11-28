#include "launcher/ui/NewtUI.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "core/TestHooks.h"
#include "launcher/ui/Background.h"

namespace nui {

UI& ui() {
    static UI u;
    return u;
}

void UI::beginFrame(double now) {
    now_ = now;
    items_.clear();
    help_.clear();
    consumedLR_ = consumedUD_ = false;
    modalThisFrame_ = false;
    inModal_ = false;
    disabled_ = false;
    dynamic_ = false;
    curScroll_ = -1;
}

void UI::setFocusInternal(const std::string& id, bool sound) {
    if (focus_ == id) return;
    focus_ = id;
    focusTime_ = now_;
    if (sound) theme().sndMove();
}

void UI::reg(const std::string& id, Rect r, const std::string& help) {
    if (modalActive_ && !inModal_) return;  // inert behind a modal
    items_.push_back({id, r, help, inModal_, curScroll_});
    if (focus_ == id) help_ = help;
    Input& in = input();
    if (in.pointerMoved && in.usingPointer && pointerIn(r) && focus_ != id) {
        setFocusInternal(id, true);
        help_ = help;
        ripple((float)r.x + 6, (float)r.cy(), pal::rippleBlue, 0.5f);
    }
}

bool UI::pointerIn(Rect r) const {
    const Input& in = input();
    if (!r.contains(in.px, in.py)) return false;
    if (const Rect* c = gfx().clip())
        if (!c->contains(in.px, in.py)) return false;
    return true;
}

bool UI::hovered(Rect r) const { return input().usingPointer && pointerIn(r); }

bool UI::clicked(const std::string& id, Rect r) {
    Input& in = input();
    if (!interactive()) return false;
    if (in.pointerPressed && pointerIn(r)) pointerDownId_ = id;
    if (in.pointerReleased && pointerIn(r) && pointerDownId_ == id) {
        pointerDownId_.clear();
        return true;
    }
    return false;
}

bool UI::activated(const std::string& id, Rect r) {
    bool a = clicked(id, r) || (interactive() && focus_ == id && input().hit(Act::Ok));
    if (!a) return false;
    if (disabled_) {
        error();
        return false;
    }
    theme().sndConfirm();
    ripple((float)r.cx(), (float)r.cy(), pal::rippleRed, 1.0f);
    background().kick(0.6f);
    if (onActivate) onActivate();
    return true;
}

void UI::focus(const std::string& id) { setFocusInternal(id, false); }

void UI::error() {
    theme().sndError();
    shakeUntil_ = now_ + 0.25;
}

int UI::shakeX(const std::string& id) const {
    if (focus_ != id || now_ > shakeUntil_) return 0;
    return (int)std::lround(std::sin(now_ * 80) * 3);
}

bool UI::back() const { return !modalActive_ && input().hit(Act::Back); }

void UI::ripple(float x, float y, Color c, float size) {
    if (ripples_.size() > 24) ripples_.erase(ripples_.begin());
    ripples_.push_back({x, y, now_, c, size});
}

void UI::drawEffects() {
    for (auto& r : ripples_) {
        float t = (float)((now_ - r.t0) / 0.6);
        if (t >= 1) continue;
        float rad = (8 + t * 70) * r.size, a = (1 - t) * 0.9f;
        gfx().ellipse(r.x, r.y, rad, rad * 0.55f, 2.0f, r.c.fade(a), 48, Blend::Add);
        if (t > 0.15f) gfx().ellipse(r.x, r.y, rad * 0.6f, rad * 0.33f, 1.4f, r.c.fade(a * 0.7f), 40, Blend::Add);
    }
    ripples_.erase(std::remove_if(ripples_.begin(), ripples_.end(), [&](const Ripple& r) { return now_ - r.t0 > 0.6; }),
                   ripples_.end());
}

// The game's CButton scrambles the letters for a moment when a button becomes highlighted.
std::string UI::glitch(const std::string& id, const std::string& s) const {
    if (focus_ != id || now_ - focusTime_ > 0.2 || nt::testEnv("NUI_SHOT")) return s;
    static const char* pool = "abcdefghijklmnopqrstuvwxyz0123456789";
    std::string o = s;
    unsigned seed = (unsigned)(now_ * 60) * 2654435761u;
    for (size_t i = 0; i < o.size(); i++) {
        seed = seed * 1103515245u + 12345u;
        if (std::isalnum((unsigned char)o[i]) && (seed >> 16) % 3 == 0) o[i] = pool[(seed >> 8) % 36];
    }
    return o;
}

Color UI::labelColor(const std::string& id) const {
    if (disabled_) return pal::textDim.fade(0.7f);
    return focus_ == id ? pal::focus : pal::text;
}

void UI::rowBack(const std::string& id, Rect row) {
    if (focus_ == id) {
        theme().band(row, true);
        gfx().fillF((float)row.x, (float)row.y + 4, 3, (float)row.h - 8, pal::focus);
    }
}

// ------------------------------------------------------------------ static drawing
void UI::label(const std::string& t, float x, float y, float size, Color c, Align a, float boxW, Role r) {
    theme().text(t, x, y, size, c, a, boxW, r);
}

int UI::textHeight(int w, const std::string& t, float size, Role role) const {
    const Font& f = theme().font(role);
    float ss = theme().sz(size, role);
    return (int)std::ceil(f.wrap(t, ss, (float)w).size() * theme().lineH(size, role));
}

int UI::textBlock(Rect r, const std::string& t, float size, Color c, Align a, Role role) {
    const Font& f = theme().font(role);
    float ss = theme().sz(size, role);
    float lh = theme().lineH(size, role), y = (float)r.y;
    auto lines = role == Role::Display && !theme().real() ? std::vector<std::string>{t} : f.wrap(t, ss, (float)r.w);
    for (auto& line : lines) {
        if (y + lh > r.y + r.h + lh * 0.35f) {
            theme().fit("textblock-cut", t, size, 0, role);  // did not fit vertically
            break;
        }
        theme().text(line, (float)r.x, y, size, c, a, (float)r.w, role);
        y += lh;
    }
    return (int)std::ceil(y - r.y);
}

void UI::section(Rect row, const std::string& title) {
    theme().star((float)row.x + 8, (float)row.cy(), 11, pal::pink);
    theme().textMid(title, (float)row.x + 22, (float)row.y, (float)row.h, Theme::kLabel * 0.8f, pal::textDim);
    float tw = theme().textW(title, Theme::kLabel * 0.8f);
    float x0 = row.x + 34 + tw;
    if (x0 < row.right() - 10)
        gfx().fillF(x0, (float)row.cy(), row.right() - 10 - x0, 1, Color(255, 255, 255, 40));
}

void UI::progress(Rect r, float frac, const std::string& caption) {
    frac = std::clamp(frac, 0.0f, 1.0f);
    gfx().frame(r, 1, Color(255, 255, 255, 120));
    Rect in = r.inset(3);
    int fw = (int)std::lround(in.w * frac);
    // the life gauge's colour run, green -> red
    for (int i = 0; i < 10; i++) {
        int x0 = in.x + in.w * i / 10, x1 = in.x + in.w * (i + 1) / 10;
        int cut = std::min(x1, in.x + fw);
        if (cut > x0) gfx().gradientH({x0, in.y, cut - x0, in.h}, pal::gauge[i], pal::gauge[std::min(9, i + 1)]);
    }
    if (!caption.empty()) theme().text(caption, (float)r.x, (float)r.y - 24, Theme::kBody, pal::textSoft, Align::Center,
                                       (float)r.w, Role::Body);
}

void UI::helpLine(Rect r) {
    if (help_.empty()) return;
    theme().textMid(help_, (float)r.x, (float)r.y, (float)r.h, Theme::kBody, pal::textSoft, Align::Left, (float)r.w,
                    Role::Body);
}

namespace {
void glyphCircle(float cx, float cy, float rad, Color ring, Color fill) {
    gfx().fillEllipse(cx, cy, rad, rad, fill, 32);
    gfx().ellipse(cx, cy, rad, rad, 1.2f, ring, 32);
}
void psSymbol(float cx, float cy, Act a) {
    auto& g = gfx();
    switch (a) {
        case Act::Ok:
            g.line(cx - 5, cy - 5, cx + 5, cy + 5, 1.6f, Color::hex(0x7FB2FF));
            g.line(cx + 5, cy - 5, cx - 5, cy + 5, 1.6f, Color::hex(0x7FB2FF));
            break;
        case Act::Back: g.ellipse(cx, cy, 5.5f, 5.5f, 1.6f, Color::hex(0xFF6B6B), 24); break;
        case Act::X: g.frame({(int)cx - 5, (int)cy - 5, 11, 11}, 1.6f, Color::hex(0xFF8AD8)); break;
        default: {
            float xy[6] = {cx, cy - 6, cx + 6, cy + 4.5f, cx - 6, cy + 4.5f};
            g.polyline(xy, 3, 1.6f, Color::hex(0x5FE3B0), true);
            break;
        }
    }
}
}  // namespace

void UI::prompts(Rect r, const std::vector<Prompt>& items) {
    Input& in = input();
    float x = (float)r.x, cy = (float)r.cy();
    const float fs = Theme::kSmall + 1;
    for (auto& p : items) {
        float gw = 22;
        if (in.device == Device::Keyboard) {
            const char* k = "?";
            switch (p.act) {
                case Act::Ok: k = "enter"; break;
                case Act::Back: k = "esc"; break;
                case Act::TabPrev: k = "q"; break;
                case Act::TabNext: k = "e"; break;
                case Act::Start: k = "f5"; break;
                case Act::Y: k = "r"; break;
                case Act::X: k = "x"; break;
                default: k = "arrows"; break;
            }
            float tw = theme().textW(k, fs, Role::Body);
            gw = tw + 14;
            gfx().frame({(int)x, (int)(cy - 11), (int)gw, 22}, 1, Color(255, 255, 255, 150));
            theme().textMid(k, x, cy - 11, 22, fs, pal::text, Align::Center, gw, Role::Body);
        } else if (in.device == Device::PlayStation &&
                   (p.act == Act::Ok || p.act == Act::Back || p.act == Act::X || p.act == Act::Y)) {
            glyphCircle(x + 11, cy, 10.5f, Color(255, 255, 255, 140), Color(0, 0, 0, 200));
            psSymbol(x + 11, cy, p.act);
        } else {
            const char* letter = "";
            Color fill(20, 20, 20, 220);
            bool nin = in.device == Device::Nintendo;
            switch (p.act) {
                case Act::Ok: letter = nin ? "B" : "A"; fill = Color::hex(0x2E8B3A); break;
                case Act::Back: letter = nin ? "A" : "B"; fill = Color::hex(0xB3263A); break;
                case Act::X: letter = nin ? "Y" : "X"; fill = Color::hex(0x2D5BB8); break;
                case Act::Y: letter = nin ? "X" : "Y"; fill = Color::hex(0xB89A1E); break;
                case Act::TabPrev: letter = in.device == Device::PlayStation ? "L1" : nin ? "L" : "LB"; break;
                case Act::TabNext: letter = in.device == Device::PlayStation ? "R1" : nin ? "R" : "RB"; break;
                case Act::Start: letter = in.device == Device::PlayStation ? "options" : nin ? "+" : "start"; break;
                default: letter = "+"; break;
            }
            if (nin) fill = Color(20, 20, 20, 220);
            float tw = theme().textW(letter, fs, Role::Body);
            if (strlen(letter) <= 1) {
                glyphCircle(x + 11, cy, 10.5f, Color(255, 255, 255, 140), fill);
                theme().textMid(letter, x, cy - 11, 22, fs, pal::text, Align::Center, 22, Role::Body);
            } else {
                gw = tw + 16;
                gfx().fillF(x, cy - 10, gw, 20, Color(20, 20, 20, 220));
                gfx().frame({(int)x, (int)(cy - 10), (int)gw, 20}, 1, Color(255, 255, 255, 140));
                theme().textMid(letter, x, cy - 10, 20, fs, pal::text, Align::Center, gw, Role::Body);
            }
        }
        x += gw + 6;
        if (!p.label.empty()) {
            theme().textMid(p.label, x, cy - 12, 24, fs, pal::textSoft, Align::Left, 0, Role::Body);
            x += theme().textW(p.label, fs, Role::Body) + 22;
        }
        if (x > r.x + r.w) {
            theme().fit("prompts", "(prompts row)", 10, 0);
            break;
        }
    }
}

// ------------------------------------------------------------------ focusable widgets
bool UI::button(const std::string& id, Rect r, const std::string& text, const std::string& help, Align a) {
    reg(id, r, help);
    bool foc = focus_ == id;
    bool down = input().pointerDown && pointerDownId_ == id && hovered(r);
    Rect rr = r;
    rr.x += shakeX(id);
    if (foc) theme().band(rr, true, 0.8f);
    Color c = disabled_ ? pal::textDim.fade(0.7f) : foc ? pal::focus : pal::text;
    float pad = a == Align::Center ? 0 : 12;
    theme().fit("button", text, Theme::kLabel, (float)r.w - 16);
    theme().textMid(glitch(id, text), (float)rr.x + pad, (float)rr.y + (down ? 1 : 0), (float)r.h, Theme::kLabel, c, a,
                    (float)r.w - 2 * pad);
    if (foc) {
        gfx().fillF((float)rr.x, (float)rr.y, 2, (float)rr.h, pal::focus.fade(0.9f));
        gfx().fillF((float)rr.right() - 2, (float)rr.y, 2, (float)rr.h, pal::focus.fade(0.9f));
    }
    return activated(id, r);
}

bool UI::bigButton(const std::string& id, Rect r, const std::string& text, const std::string& help) {
    reg(id, r, help);
    bool foc = focus_ == id;
    bool down = input().pointerDown && pointerDownId_ == id && hovered(r);
    Rect rr = r;
    rr.x += shakeX(id);
    float pulse = 0.75f + 0.25f * (float)std::sin(now_ * 3.0);
    if (foc) theme().glow((float)rr.cx(), (float)rr.cy(), (float)r.w * 1.1f, pal::pink.fade(0.35f * pulse));
    Color c = disabled_ ? pal::textDim : foc ? pal::focus : pal::text;
    theme().fit("bigbutton", text, Theme::kPlay, (float)r.w);
    theme().textMid(glitch(id, text), (float)rr.x, (float)rr.y + (down ? 2 : 0), (float)r.h, Theme::kPlay, c,
                    Align::Center, (float)r.w);
    if (foc) {
        float rot = (float)now_ * 0.8f;
        theme().star((float)rr.x - 6, (float)rr.cy(), 18, pal::text, rot);
        theme().star((float)rr.right() + 6, (float)rr.cy(), 18, pal::text, -rot);
    }
    return activated(id, r);
}

bool UI::toggle(const std::string& id, Rect row, const std::string& lab, bool& v, const std::string& help,
                const std::string& onText, const std::string& offText) {
    reg(id, row, help);
    rowBack(id, row);
    int sx = shakeX(id);
    bool foc = focus_ == id;
    const float vw = 96, ow = 24;
    theme().textMid(lab, (float)row.x + 16 + sx, (float)row.y, (float)row.h, Theme::kLabel, labelColor(id));
    theme().fit("toggle-label", lab, Theme::kLabel, row.w - 16 - vw - ow - 40);
    float ox = row.right() - 12 - vw - ow - 10 + sx, oy = row.cy() - 12 * ow / 16.6f / 2;
    theme().oval(ox, oy, ow, v, foc, disabled_ ? 0.35f : 1.0f);
    Color vc = disabled_ ? pal::textDim.fade(0.7f) : v ? (foc ? pal::text : pal::textSoft) : pal::textDim;
    theme().textMid(v ? onText : offText, (float)row.right() - 12 - vw + sx, (float)row.y, (float)row.h, Theme::kValue,
                    vc, Align::Left, vw, Role::Body);
    bool changed = false;
    if (interactive() && foc && (input().hit(Act::Left) || input().hit(Act::Right))) {
        consumedLR_ = true;
        if (disabled_) error();
        else { changed = true; theme().sndStep(); }
    }
    if (activated(id, row)) changed = true;
    if (changed) v = !v;
    return changed;
}

bool UI::selector(const std::string& id, Rect row, const std::string& lab, const std::vector<std::string>& opts,
                  int& idx, const std::string& help) {
    reg(id, row, help);
    rowBack(id, row);
    if (opts.empty()) return false;
    idx = std::clamp(idx, 0, (int)opts.size() - 1);
    int sx = shakeX(id);
    bool foc = focus_ == id;
    theme().textMid(lab, (float)row.x + 16 + sx, (float)row.y, (float)row.h, Theme::kLabel, labelColor(id));
    int vw = std::max(260, (int)(row.w * 0.42f));
    Rect val{row.right() - vw - 8, row.y, vw, row.h};
    theme().fit("selector-label", lab, Theme::kLabel, (float)(val.x - row.x - 24));
    if (!dynamic_)
        for (auto& o : opts) theme().fit("selector-value", o, Theme::kValue, (float)vw - 52, Role::Body);
    Color chev = disabled_ ? pal::textDim.fade(0.5f) : foc ? pal::focus : pal::textDim;
    theme().chevron((float)val.x + 14 + sx, (float)row.cy(), 14, false, foc ? now_ : 0, chev);
    theme().chevron((float)val.right() - 14 + sx, (float)row.cy(), 14, true, foc ? now_ : 0, chev);
    Color vc = disabled_ ? pal::textDim.fade(0.7f) : foc ? pal::text : pal::textSoft;
    theme().textMid(theme().ellipsize(opts[idx], Theme::kValue, (float)vw - 52, Role::Body), (float)val.x + 26 + sx,
                    (float)row.y, (float)row.h, Theme::kValue, vc, Align::Center, (float)vw - 52, Role::Body);
    Rect leftHit{val.x, row.y, 44, row.h}, rightHit{val.right() - 44, row.y, 44, row.h};
    int d = 0;
    if (interactive() && foc && input().hit(Act::Left)) d = -1;
    if (interactive() && foc && input().hit(Act::Right)) d = +1;
    if (d) consumedLR_ = true;
    if (clicked(id + "#l", leftHit)) d = -1;
    else if (clicked(id + "#r", rightHit)) d = +1;
    else if (clicked(id, row) || (interactive() && foc && input().hit(Act::Ok))) d = +1;
    if (!d) return false;
    if (disabled_ || opts.size() < 2) {
        error();
        return false;
    }
    int n = (int)opts.size();
    idx = ((idx + d) % n + n) % n;
    theme().sndStep();
    return true;
}

bool UI::slider(const std::string& id, Rect row, const std::string& lab, float& v, float lo, float hi, float step,
                const std::string& help, const std::string& valueText) {
    reg(id, row, help);
    rowBack(id, row);
    int sx = shakeX(id);
    bool foc = focus_ == id;
    theme().textMid(lab, (float)row.x + 16 + sx, (float)row.y, (float)row.h, Theme::kLabel, labelColor(id));
    char buf[32];
    std::string vt = valueText;
    if (vt.empty()) {
        snprintf(buf, sizeof buf, "%d%%", (int)std::lround((v - lo) / (hi - lo) * 100));
        vt = buf;
    }
    const float ow = 22, vw = 74;
    float gw = theme().gaugeW(ow), gh = 12 * ow / 16.6f;
    float gx = row.right() - 12 - vw - 14 - gw + sx, gy = row.cy() - gh / 2;
    theme().fit("slider-label", lab, Theme::kLabel, gx - row.x - 28);
    float frac = (hi > lo) ? (v - lo) / (hi - lo) : 0;
    int lit = (int)std::lround(frac * 10);
    if (frac > 0 && lit == 0) lit = 1;
    theme().gauge(gx, gy, ow, lit, foc, disabled_ ? 0.4f : 1.0f);
    Color vc = disabled_ ? pal::textDim.fade(0.7f) : foc ? pal::text : pal::textSoft;
    theme().textMid(vt, (float)row.right() - 12 - vw + sx, (float)row.y, (float)row.h, Theme::kValue, vc, Align::Right, vw,
                    Role::Body);
    float old = v;
    if (interactive() && foc) {
        if (input().hit(Act::Left)) { v -= step; consumedLR_ = true; }
        if (input().hit(Act::Right)) { v += step; consumedLR_ = true; }
    }
    Input& in = input();
    Rect hit{(int)gx - 8, row.y, (int)gw + 16, row.h};
    if (interactive() && in.usingPointer && (in.pointerPressed || (in.pointerDown && pointerDownId_ == id)) && pointerIn(hit)) {
        pointerDownId_ = id;
        float f = (in.px - gx) / gw;
        v = lo + std::clamp(f, 0.0f, 1.0f) * (hi - lo);
        if (step > 0) v = lo + std::round((v - lo) / step) * step;
        setFocusInternal(id, false);
    }
    v = std::clamp(v, lo, hi);
    if (step > 0) v = lo + std::round((v - lo) / step) * step;   // no float drift on the steps
    if (std::fabs(v - old) > 1e-6f) {
        if (disabled_) {
            v = old;
            error();
            return false;
        }
        theme().sndStep();
        return true;
    }
    return false;
}

bool UI::action(const std::string& id, Rect row, const std::string& lab, const std::string& value,
                const std::string& help, Color valueColor) {
    reg(id, row, help);
    rowBack(id, row);
    int sx = shakeX(id);
    bool foc = focus_ == id;
    theme().textMid(lab, (float)row.x + 16 + sx, (float)row.y, (float)row.h, Theme::kLabel, labelColor(id));
    int vw = std::max(260, (int)(row.w * 0.42f));
    theme().fit("action-label", lab, Theme::kLabel, (float)(row.w - vw - 32));
    if (!dynamic_) theme().fit("action-value", value, Theme::kValue, (float)vw - 26, Role::Body);
    theme().textMid(theme().ellipsize(value, Theme::kValue, (float)vw - 26, Role::Body), (float)row.right() - vw - 8 + sx,
                    (float)row.y, (float)row.h, Theme::kValue, foc ? pal::text : valueColor, Align::Right, (float)vw - 18,
                    Role::Body);
    return activated(id, row);
}

bool UI::area(const std::string& id, Rect r, const std::string& help, bool captureNav) {
    reg(id, r, help);
    if (focus_ == id) {
        gfx().frame(r, 1.5f, pal::focus.fade(0.8f));
        if (captureNav) consumedLR_ = consumedUD_ = true;   // sticks/arrows act inside the area; Back leaves it
    }
    clicked(id, r);
    return focus_ == id;
}

bool UI::tabBar(const std::string& id, Rect r, const std::vector<std::string>& tabs, int& idx) {
    if (tabs.empty()) return false;
    int n = (int)tabs.size(), old = idx;
    std::vector<float> w(n);
    float total = 0, size = Theme::kTab;
    for (;; size -= 0.5f) {   // shrink until the tabs fit with a minimum gap
        total = 0;
        for (int i = 0; i < n; i++) total += (w[i] = theme().textW(tabs[i], size));
        if (total + 22.0f * (n - 1) <= r.w || size <= 12) break;
    }
    float gap = std::min(48.0f, (r.w - total) / std::max(1, n - 1));
    if (gap < 12) theme().fit("tabbar", "(tabs)", 10, 0);
    float x = (float)r.x;
    for (int i = 0; i < n; i++) {
        Rect t{(int)(x - gap / 2), r.y, (int)(w[i] + gap), r.h};
        std::string tid = id + "#" + std::to_string(i);
        reg(tid, t, "");
        bool sel = i == idx, foc = focus_ == tid;
        if (foc) theme().band(t, true, 0.8f);
        Color c = sel ? pal::focus : foc ? pal::text : pal::textSoft;
        theme().textMid(foc ? glitch(tid, tabs[i]) : tabs[i], x, (float)r.y, (float)r.h, size, c);
        if (sel) gfx().fillF(x, (float)(r.y + r.h - 3), w[i], 2, pal::focus);
        if (clicked(tid, t) || (interactive() && foc && input().hit(Act::Ok))) idx = i;
        x += w[i] + gap;
    }
    if (interactive() && !modalActive_) {
        if (input().hit(Act::TabPrev)) idx = (idx + n - 1) % n;
        if (input().hit(Act::TabNext)) idx = (idx + 1) % n;
    }
    if (idx != old) {
        theme().sndMove();
        return true;
    }
    return false;
}

bool UI::list(const std::string& id, Rect r, const std::vector<std::string>& items, int& sel, const std::string& help,
              int rowH) {
    reg(id, r, help);
    Scroll* sc = nullptr;
    for (auto& s : scrolls_)
        if (s.id == "list:" + id) sc = &s;
    if (!sc) {
        scrolls_.push_back({"list:" + id});
        sc = &scrolls_.back();
    }
    int n = (int)items.size(), visible = std::max(1, r.h / rowH);
    sel = std::clamp(sel, 0, std::max(0, n - 1));
    bool foc = focus_ == id, act = false;
    if (interactive() && foc && n > 0) {
        if (input().hit(Act::Up) && sel > 0) { sel--; consumedUD_ = true; theme().sndMove(); }
        if (input().hit(Act::Down) && sel < n - 1) { sel++; consumedUD_ = true; theme().sndMove(); }
        if (input().hit(Act::Ok)) { act = true; theme().sndConfirm(); }
    }
    int top = (int)sc->offset;
    if (interactive() && hovered(r) && input().wheel != 0) top -= (int)input().wheel * 2;
    if (interactive() && foc && (input().hit(Act::Up) || input().hit(Act::Down))) {
        if (sel < top) top = sel;
        if (sel >= top + visible) top = sel - visible + 1;
    }
    top = std::clamp(top, 0, std::max(0, n - visible));
    sc->offset = (float)top;
    gfx().fill(r, Color(0, 0, 0, 110));
    gfx().pushClip(r);
    for (int i = 0; i < visible && top + i < n; i++) {
        int k = top + i;
        Rect row{r.x, r.y + i * rowH, r.w - 8, rowH};
        if (k == sel) theme().band(row, foc, foc ? 1.0f : 0.7f);
        theme().fit("list-item", items[k], Theme::kBody, (float)row.w - 16, Role::Body);
        Color c = k == sel ? (foc ? pal::focus : pal::text) : pal::textSoft;
        theme().textMid(items[k], (float)row.x + 10, (float)row.y, (float)rowH, Theme::kBody, c, Align::Left, 0, Role::Body);
        Input& in = input();
        if (interactive() && in.usingPointer && in.pointerReleased && pointerIn(row)) {
            if (sel == k) { act = true; theme().sndConfirm(); }
            else theme().sndMove();
            sel = k;
            setFocusInternal(id, false);
        }
    }
    gfx().popClip();
    if (n > visible) {
        int th = std::max(12, r.h * visible / n), ty = r.y + (r.h - th) * top / std::max(1, n - visible);
        gfx().fillF((float)r.right() - 3, (float)r.y, 2, (float)r.h, Color(255, 255, 255, 40));
        gfx().fillF((float)r.right() - 3, (float)ty, 2, (float)th, pal::pink);
    }
    return act;
}

// ------------------------------------------------------------------ modal dialog
int UI::messageBox(const std::string& id, const std::string& title, const std::string& text,
                   const std::vector<std::string>& buttons, Color titleColor) {
    modalThisFrame_ = true;
    bool openedNow = false;
    if (!modalActive_ || modalId_ != id) {
        if (!modalActive_) preModalFocus_ = focus_;
        modalId_ = id;
        modalActive_ = true;
        focus_ = id + "#b0";
        focusTime_ = now_;
        openedNow = true;
    }
    inModal_ = true;
    RectF v = gfx().visible();
    gfx().fillF(v.x, v.y, v.w, v.h, Color(0, 0, 0, 180));
    const int bw = 640;
    int textH = textHeight(bw - 60, text, Theme::kBody);
    int h = 30 + 44 + textH + 24 + 44 + 24;
    h = std::min(h, kH - 40);
    Rect box{kW / 2 - bw / 2, kH / 2 - h / 2, bw, h};
    gfx().fill(box, Color(0, 0, 0, 230));
    theme().band(box, false, 1.4f);
    gfx().fillF((float)box.x, (float)box.y, (float)box.w, 1.5f, pal::pink.fade(0.8f));
    gfx().fillF((float)box.x, (float)box.bottom() - 1.5f, (float)box.w, 1.5f, pal::purple.fade(0.8f));
    theme().star((float)box.x + 30, (float)box.y + 50, 14, pal::pink, (float)now_ * 0.5f);
    theme().text(title, (float)box.x + 48, (float)box.y + 34, Theme::kTitle * 0.8f, titleColor, Align::Left, (float)bw - 80);
    textBlock({box.x + 30, box.y + 74, bw - 60, textH + 4}, text, Theme::kBody, pal::textSoft);
    int nb = (int)buttons.size(), gap = 16, total = 0;
    std::vector<int> ws;
    for (auto& b : buttons) {
        int w = std::max(130, (int)theme().textW(b, Theme::kLabel) + 40);
        ws.push_back(w);
        total += w;
    }
    total += (nb - 1) * gap;
    int bx = box.x + (bw - total) / 2, result = -1;
    for (int i = 0; i < nb; i++) {
        if (button(id + "#b" + std::to_string(i), {bx, box.bottom() - 62, ws[i], 40}, buttons[i])) result = i;
        bx += ws[i] + gap;
    }
    if (input().hit(Act::Back) && nb > 0) {
        result = nb - 1;
        theme().sndBack();
    }
    // the press that opened the dialog must not also answer it
    if (openedNow) result = -1;
    inModal_ = false;
    if (result >= 0) {
        modalActive_ = false;
        modalId_.clear();
        focus_ = preModalFocus_;
    }
    return result;
}

// ------------------------------------------------------------------ scroll views
int UI::beginScroll(const std::string& id, Rect view) {
    int k = -1;
    for (size_t i = 0; i < scrolls_.size(); i++)
        if (scrolls_[i].id == id) k = (int)i;
    if (k < 0) {
        scrolls_.push_back({id});
        k = (int)scrolls_.size() - 1;
    }
    Scroll& s = scrolls_[k];
    s.view = view;
    curScroll_ = k;
    gfx().pushClip(view);
    return (int)std::lround(s.offset);
}

void UI::endScroll(int content) {
    if (curScroll_ < 0) return;
    Scroll& s = scrolls_[curScroll_];
    s.content = content;
    int maxOff = std::max(0, content - s.view.h);
    // keep the focused widget of this view visible
    for (auto& it : items_)
        if (it.id == focus_ && it.scroll == curScroll_ && !input().usingPointer) {
            int top = it.r.y + (int)std::lround(s.offset), bottom = top + it.r.h;  // content coordinates
            const int margin = 12;
            if (top - margin < s.view.y + (int)s.target) s.target = (float)(top - margin - s.view.y);
            if (bottom + margin > s.view.bottom() + (int)s.target) s.target = (float)(bottom + margin - s.view.bottom());
        }
    if (interactive() && hovered(s.view) && input().wheel != 0) s.target -= input().wheel * 60;
    s.target = std::clamp(s.target, 0.0f, (float)maxOff);
    float d = s.target - s.offset;
    s.offset = std::fabs(d) < 0.5f || nt::testEnv("NUI_SHOT") ? s.target : s.offset + d * 0.35f;
    gfx().popClip();
    if (maxOff > 0) {
        Rect v = s.view;
        int th = std::max(24, v.h * v.h / content), ty = v.y + (int)((v.h - th) * (s.offset / maxOff));
        gfx().fillF((float)v.right() + 4, (float)v.y, 2, (float)v.h, Color(255, 255, 255, 30));
        gfx().fillF((float)v.right() + 4, (float)ty, 2, (float)th, pal::pink.fade(0.8f));
    }
    curScroll_ = -1;
}

void UI::scrollBy(const std::string& id, float dy) {
    for (auto& s : scrolls_)
        if (s.id == id) s.target = std::clamp(s.target + dy, 0.0f, (float)std::max(0, s.content - s.view.h));
}

void UI::resetScroll(const std::string& id) {
    for (auto& s : scrolls_)
        if (s.id == id) s.offset = s.target = 0;
}

// ------------------------------------------------------------------ navigation
void UI::endFrame() {
    if (!modalThisFrame_ && modalActive_) {  // the modal vanished without a result
        modalActive_ = false;
        modalId_.clear();
        focus_ = preModalFocus_;
    }
    if (items_.empty()) return;
    const Item* cur = nullptr;
    for (auto& it : items_)
        if (it.id == focus_) cur = &it;
    if (!cur) {  // focus lost: first focusable (modal items first)
        for (auto& it : items_)
            if (!modalActive_ || it.modal) { focus_ = it.id; focusTime_ = now_; break; }
        return;
    }
    Input& in = input();
    int dx = 0, dy = 0;
    if (in.hit(Act::Up) && !consumedUD_) dy = -1;
    if (in.hit(Act::Down) && !consumedUD_) dy = 1;
    if (in.hit(Act::Left) && !consumedLR_) dx = -1;
    if (in.hit(Act::Right) && !consumedLR_) dx = 1;
    if (!dx && !dy) return;
    const Item* best = nullptr;
    long long bestScore = 1LL << 40;
    for (auto& it : items_) {
        if (&it == cur) continue;
        if (modalActive_ && !it.modal) continue;
        auto gapX = [&] { return std::max(0, std::max(it.r.x - (cur->r.x + cur->r.w), cur->r.x - (it.r.x + it.r.w))); };
        auto gapY = [&] { return std::max(0, std::max(it.r.y - (cur->r.y + cur->r.h), cur->r.y - (it.r.y + it.r.h))); };
        long long along, across;
        if (dy) {
            if (dy > 0 ? it.r.y < cur->r.y + cur->r.h - 2 : it.r.y + it.r.h > cur->r.y + 2) continue;
            along = gapY();
            across = gapX();
        } else {
            if (dx > 0 ? it.r.x < cur->r.x + cur->r.w - 2 : it.r.x + it.r.w > cur->r.x + 2) continue;
            along = gapX();
            across = gapY();
        }
        long long tie = std::abs(it.r.cx() - cur->r.cx()) + std::abs(it.r.cy() - cur->r.cy());
        long long score = (along + across * 4) * 1000 + tie;
        if (score < bestScore) { bestScore = score; best = &it; }
    }
    if (best) {
        setFocusInternal(best->id, true);
        ripple((float)best->r.x + 8, (float)best->r.cy(), pal::rippleBlue, 0.5f);
    }
}

}  // namespace nui

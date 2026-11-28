// NewtUI — immediate-mode UI for the Newtonica launcher (LAUNCHER_PLAN.md §4, §6), ported from the
// ZiGGURAT launcher's ZigUI (widget logic, spatial focus, pad/keyboard/mouse/touch, modal dialogs)
// with Newtonica's look: plain text buttons that turn red with the CButton letter-scramble, the
// translucent tally band, life-gauge sliders, ripple rings on focus (blue) and confirm (red).
//
//   nui::UI& ui = nui::ui();
//   ui.beginFrame(now);                       // after feeding SDL events to nui::input()
//   ui.toggle("vsync", row, "v-sync", cfg.vsync, "Synchronise with the display.");
//   ui.endFrame();                            // resolves navigation for the next frame
//
// Navigation: focus moves spatially between widgets registered this frame (d-pad/stick/arrows/WASD/
// Tab). Selector/Slider/Toggle consume Left/Right; List consumes Up/Down. Hover focuses, click
// activates, wheel scrolls lists and scroll views. LB/RB (Q/E) drive tabBar(). IDs are strings
// unique per screen; the focused id survives between frames.
// Scroll views: beginScroll() returns the scroll offset to subtract from content y; endScroll()
// with the content height keeps the focused widget visible.
#pragma once
#include <functional>
#include <string>
#include <vector>

#include "launcher/ui/Input.h"
#include "launcher/ui/Theme.h"

namespace nui {

struct Prompt { Act act; std::string label; };

class UI {
public:
    void beginFrame(double now);
    void endFrame();
    void drawEffects();                      // ripples (call after the screen, before dialogs)

    // ---- static drawing
    void label(const std::string& text, float x, float y, float size = Theme::kLabel, Color c = pal::text,
               Align a = Align::Left, float boxW = 0, Role r = Role::Display);
    // wrapped text; returns the used height
    int textBlock(Rect r, const std::string& text, float size = Theme::kBody, Color c = pal::textSoft,
                  Align a = Align::Left, Role role = Role::Body);
    int textHeight(int w, const std::string& text, float size = Theme::kBody, Role role = Role::Body) const;
    void section(Rect row, const std::string& title);   // small header with a star bullet
    void progress(Rect r, float frac, const std::string& caption = "");
    void helpLine(Rect r);
    void prompts(Rect r, const std::vector<Prompt>& items);

    // ---- focusable widgets
    bool button(const std::string& id, Rect r, const std::string& text, const std::string& help = "",
                Align a = Align::Center);
    bool bigButton(const std::string& id, Rect r, const std::string& text, const std::string& help = "");
    bool toggle(const std::string& id, Rect row, const std::string& label, bool& v, const std::string& help = "",
                const std::string& onText = "on", const std::string& offText = "off");
    bool selector(const std::string& id, Rect row, const std::string& label, const std::vector<std::string>& opts,
                  int& idx, const std::string& help = "");
    bool slider(const std::string& id, Rect row, const std::string& label, float& v, float lo, float hi, float step,
                const std::string& help = "", const std::string& valueText = "");
    // a row that shows a value and activates (e.g. a binding to remap); returns true on activate
    bool action(const std::string& id, Rect row, const std::string& label, const std::string& value,
                const std::string& help = "", Color valueColor = pal::textSoft);
    bool tabBar(const std::string& id, Rect r, const std::vector<std::string>& tabs, int& idx);
    // scrollable list; returns true when an item is activated (Ok/click). sel = highlighted item.
    bool list(const std::string& id, Rect r, const std::vector<std::string>& items, int& sel,
              const std::string& help = "", int rowH = 26);
    // a focusable, otherwise inert area (e.g. the controls test area); returns true while focused
    bool area(const std::string& id, Rect r, const std::string& help = "", bool captureNav = true);

    // ---- modal dialog: call every frame while open; returns the pressed button index or -1.
    // Back = the last button.
    int messageBox(const std::string& id, const std::string& title, const std::string& text,
                   const std::vector<std::string>& buttons, Color titleColor = pal::text);
    bool modalOpen() const { return modalActive_; }

    // ---- scroll views
    int beginScroll(const std::string& id, Rect view);
    void endScroll(int contentHeight);
    void resetScroll(const std::string& id);
    void scrollBy(const std::string& id, float dy);

    // ---- state
    void setDisabled(bool d) { disabled_ = d; }   // following widgets: dimmed, activation = error
    void dynamicValues(bool d) { dynamic_ = d; }   // following values come from the system: no overflow log
    void focus(const std::string& id);
    const std::string& focused() const { return focus_; }
    bool isFocused(const std::string& id) const { return focus_ == id; }
    void error();                            // error sound + small shake on the focused row
    double now() const { return now_; }
    bool back() const;                       // Back pressed this frame and not taken by a modal
    void ripple(float x, float y, Color c, float size = 1.0f);
    std::function<void()> onActivate;        // called when a widget activates
    std::function<void(Act)> onUnhandled;    // not used by widgets

private:
    struct Item { std::string id; Rect r; std::string help; bool modal; int scroll; };
    struct Scroll { std::string id; float offset = 0, target = 0; int content = 0; Rect view; };
    struct Ripple { float x, y; double t0; Color c; float size; };
    std::vector<Item> items_;
    std::vector<Scroll> scrolls_;
    std::vector<Ripple> ripples_;
    int curScroll_ = -1;
    std::string focus_, help_, prevFocus_;
    double focusTime_ = -10;
    std::string modalId_;
    bool modalThisFrame_ = false, modalActive_ = false, inModal_ = false;
    std::string preModalFocus_;
    double now_ = 0, shakeUntil_ = 0;
    bool consumedLR_ = false, consumedUD_ = false, disabled_ = false, dynamic_ = false;
    std::string pointerDownId_;

    bool interactive() const { return !modalActive_ || inModal_; }
    void reg(const std::string& id, Rect r, const std::string& help);
    bool pointerIn(Rect r) const;            // pointer inside r and inside the current clip
    bool hovered(Rect r) const;
    bool clicked(const std::string& id, Rect r);
    bool activated(const std::string& id, Rect r);
    void rowBack(const std::string& id, Rect row);
    int shakeX(const std::string& id) const;
    std::string glitch(const std::string& id, const std::string& s) const;
    void setFocusInternal(const std::string& id, bool sound);
    Color labelColor(const std::string& id) const;
};

UI& ui();

constexpr int kRowH = 34;   // settings row height (logical px)
constexpr int kRowGap = 2;

}  // namespace nui

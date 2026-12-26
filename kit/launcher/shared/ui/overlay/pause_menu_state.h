/**
 * @file        ui/overlay/pause_menu_state.h
 *
 * @brief       The pause menu without its drawing: what has the focus, what input does, where
 *              everything is and how texts fit. No window, no ImGui, no clock of its own, so
 *              tests/pause_menu can check it.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include <rex/ui/overlay/pause_menu.h>
#include <rex/ui/virtual_key.h>

namespace rex::ui::pause_menu {

// Window pixels, top left 0, 0.
struct Rect {
  float x0 = 0.0f, y0 = 0.0f, x1 = 0.0f, y1 = 0.0f;
  float width() const { return x1 - x0; }
  float height() const { return y1 - y0; }
  float middle_x() const { return (x0 + x1) * 0.5f; }
  float middle_y() const { return (y0 + y1) * 0.5f; }
  bool Contains(float x, float y) const { return x >= x0 && x < x1 && y >= y0 && y < y1; }
  bool Inside(const Rect& r) const {
    return x0 >= r.x0 - 0.5f && x1 <= r.x1 + 0.5f && y0 >= r.y0 - 0.5f && y1 <= r.y1 + 0.5f;
  }
};

enum class Face : uint8_t {
  kText,    // the game's font; the plain one in its heavier weight where that lacks a letter
  kHelp,    // the same with the plain font's normal weight, for longer texts
  kPrompt,  // the plain font only (key caps)
};
// How wide a text is with capitals `size` pixels high.
class TextMeasure {
 public:
  virtual ~TextMeasure() = default;
  virtual float Width(std::string_view text, float size, Face face) const = 0;
};

// One line made to fit `width`: smaller down to `smallest` of the size, then cut with "...".
struct FittedLine {
  std::string text;
  float size = 0.0f;
  float width = 0.0f;
};
FittedLine FitLine(const TextMeasure& measure, std::string_view text, float size, float width,
                   float smallest = 0.72f);
// A text wrapped into a box: lines kLineStep capitals apart, smaller when it needs more lines than
// fit, and cut with "..." if even that isn't enough. A word wider than the box is broken. In
// Face::kHelp.
struct FittedText {
  std::vector<std::string> lines;
  float size = 0.0f;
  float height = 0.0f;  // from the first line's capitals' top to the last one's baseline
};
constexpr float kLineStep = 1.75f;
FittedText FitText(const TextMeasure& measure, std::string_view text, float size, float width,
                   float height, float smallest = 0.72f);

// The device the prompts are for (rex::input::InputFamily's order).
enum class PromptDevice : uint8_t { kKeyboard, kXbox, kPlayStation, kNintendo, kSteam };
enum class PromptButton : uint8_t { kAccept, kBack, kChange, kPage, kDefaults, kClear, kApply };
struct Prompt {
  PromptButton button;
  std::string text;
};
// One key cap or pad button of a prompt.
struct PromptGlyph {
  enum class Shape : uint8_t {
    kKey,      // a key cap with `text`
    kKeyLeft,  // a key cap with an arrow
    kKeyRight,
    kDisc,   // a face button with `text`
    kCross,  // PlayStation's symbols
    kCircle,
    kSquare,
    kTriangle,
    kBumper,  // LB, R1 ...
    kDpad,    // the d-pad, left and right marked
  };
  Shape shape = Shape::kKey;
  std::string text;
  Color color = 0;  // the maker's colour for it, 0 = none
};
std::vector<PromptGlyph> PromptGlyphs(PromptDevice device, PromptButton button,
                                      bool nintendo_by_label);

// A row with, for rows with a value, its parts: < value >.
struct RowBox {
  Rect box;
  bool visible = false;  // false: scrolled out
  Rect label;
  FittedLine label_text;
  bool has_value = false;
  Rect left, value, right;  // the arrows' and the text's areas
  FittedLine value_text;
  FittedLine tag_text;  // "Restart needed", at the label area's right end; empty without room
};

struct Layout {
  float scale = 1.0f;  // pixels per unit
  Rect window, content;
  Rect title;
  FittedLine title_text;
  Rect column;  // round all rows
  std::vector<RowBox> rows;
  Rect rows_track, rows_thumb;  // empty when nothing is scrolled
  bool settings = false;        // the panel is the PC settings page
  Rect panel;
  Rect help_title;
  FittedLine help_title_text;
  Rect help;
  FittedText help_text;
  Rect tabs_bar;
  std::vector<Rect> tabs;
  std::vector<FittedLine> tab_texts;
  std::vector<RowBox> settings_rows;  // the open tab's
  Rect list_track, list_thumb;
  Rect settings_help;
  bool box_up = false;  // a question
  Rect box;
  Rect box_title;
  FittedLine box_title_text;
  Rect box_text_area;
  FittedText box_text;
  std::array<Rect, 2> buttons;
  Rect footer;
  struct PromptBox {
    Prompt prompt;
    std::vector<PromptGlyph> glyphs;
    std::vector<Rect> glyph_boxes;
    Rect box;  // all of it
    float text_x = 0.0f;
  };
  std::vector<PromptBox> prompts;
  float footer_text_size = 0.0f;
};

// Pixels per unit for a window this big: its height / 1080, but no smaller than keeps text readable
// on a small screen (0.8 at 1280 x 800), as long as the menu still fits.
float ScaleFor(float width, float height);

// What the player did, for the game's thread.
struct Output {
  enum class Kind : uint8_t { kChosen, kChanged, kClosed };
  Kind kind = Kind::kChosen;
  size_t row = 0;  // into rows()
  int index = 0;   // kChanged
};

class State {
 public:
  static constexpr double kFade = 0.12;         // seconds, in and out
  static constexpr double kRepeatDelay = 0.38;  // a held direction on the controller
  static constexpr double kRepeatStep = 0.085;

  // `key_name` gives a key's bind name ("" = can't be bound): rex::ui::VirtualKeyToString.
  State(const PauseMenuStyle& style, const PauseMenuTexts& texts, PauseMenuSettings* settings,
        std::string (*key_name)(VirtualKey));

  // `motion` off: no fade, no slide.
  void Open(std::vector<PauseMenuRow> rows, bool motion, double now);
  // The menu is a program's window, not something over a game: changes wait until they are saved or the
  // window closes, whichever row has the focus; choosing a row does not close it; the question comes at
  // the end only. Call it before Open.
  void AsWindow() { window_ = true; }
  // New rows while it is open: the focus stays on the same id.
  void SetRows(std::vector<PauseMenuRow> rows);
  // The game closes it: no action, pending settings dropped.
  void Close(double now);
  // The player closes it from outside (its key): as Close(), but with pending settings the question
  // comes first, once; it closes after the answer.
  void AskToClose(double now);
  // The settings were changed by somebody else: shows them as they are now.
  void Refresh();
  // Other words, for the next opening.
  void SetTexts(const PauseMenuTexts& texts) { texts_ = texts; }

  // Time passing: the fade, held directions. True if the picture changed.
  bool Tick(double now);
  // Input. All return true if the picture changed.
  bool KeyDown(VirtualKey key, bool repeat, bool alt, double now);
  void KeyUp(VirtualKey key);
  bool Pad(const PauseMenuPad& pad, double now);
  // `real`: the player moved it (the system may also place it).
  bool PointerMove(float x, float y, bool real = true);
  bool PointerDown(int button, double now);  // 0 left, 1 right, 2 middle
  bool PointerUp(int button, double now);
  bool Wheel(float notches);
  // Another window took the input: nothing counts as held, and what is held then has to be released
  // before it counts again.
  void ReleaseInput();
  // The device for the prompts. By label: a Nintendo pad's A (right) confirms.
  bool SetDevice(PromptDevice device, bool nintendo_by_label);

  // Whether this key press belongs to the menu (or, after it closed, to a key still held from it):
  // then the game must not see it. Function keys, the console's key and Alt combinations pass.
  // Ask before KeyDown.
  bool TakesKey(VirtualKey key, bool repeat, bool alt) const;
  // Keys pressed in the menu and not released yet.
  bool HoldsKeys() const;

  // Lays everything out for this window size. Call it before drawing and before pointer input
  // whenever the picture changed.
  void UpdateLayout(float width, float height, const TextMeasure& measure);

  bool visible() const { return phase_ != Phase::kClosed; }
  // The game stays paused.
  bool open() const { return phase_ == Phase::kOpen || phase_ == Phase::kChosen; }
  bool animating(double now) const;
  // 0 gone .. 1 there, eased; and how far it is slid out (1 = PauseMenuStyle::Layout::slide).
  float Presence(double now) const;
  std::vector<Output> TakeOutputs();

  const std::vector<PauseMenuRow>& rows() const { return rows_; }
  size_t focused_row() const { return row_; }
  bool in_settings() const { return in_settings_; }
  // The PC Settings row has the focus or its page is open.
  bool shows_settings() const;
  struct Page {
    std::string title;
    std::vector<PauseMenuSettings::Row> rows;
  };
  const std::vector<Page>& pages() const { return pages_; }
  size_t tab() const { return tab_; }
  size_t focused_setting() const { return setting_; }
  // The choice of this settings row differs from the one in use.
  bool Changed(const PauseMenuSettings::Row& row) const;
  bool capturing_key() const { return capturing_; }
  enum class Box : uint8_t { kNone, kConfirm, kApply };
  Box box() const { return box_; }
  int focused_button() const { return button_; }
  // What is lit: with keys or a controller the chosen one, with the pointer what it is on, and nothing
  // when it is beside everything.
  bool row_lit(size_t i) const { return Lit(HitKind::kRow, i, !in_settings_ && i == row_); }
  bool setting_lit(size_t i) const {
    return Lit(HitKind::kSetting, i, in_settings_ && i == setting_);
  }
  bool button_lit(int i) const { return Lit(HitKind::kButton, size_t(i), i == button_); }
  bool tab_lit(size_t i) const { return Lit(HitKind::kTab, i, false); }
  std::string button_text(int button) const;
  std::string box_title() const;
  std::string box_text() const;
  std::string setting_help() const;
  std::vector<Prompt> Prompts() const;
  PromptDevice device() const { return device_; }
  bool nintendo_by_label() const { return nintendo_by_label_; }
  const Layout& layout() const { return layout_; }
  const PauseMenuStyle& style() const { return style_; }
  const PauseMenuTexts& texts() const { return texts_; }
  // A label as the style writes it (capitals or not).
  std::string Cased(std::string_view text) const;

 private:
  enum class Phase : uint8_t { kClosed, kOpen, kChosen, kClosing };
  enum class HitKind : uint8_t {
    kNone,
    kRow,
    kRowLeft,
    kRowValue,
    kRowRight,
    kTab,
    kSetting,
    kSettingLeft,
    kSettingValue,
    kSettingRight,
    kButton,
    kPrompt,
  };
  struct Hit {
    HitKind kind = HitKind::kNone;
    size_t index = 0;
    bool operator==(const Hit&) const = default;
  };
  // Where the player goes once the settings page is left.
  struct After {
    bool close = false;
    bool choose = false;  // the row is chosen, not only focused
    size_t row = 0;
    bool stay = false;    // nowhere: only the question was asked
  };

  bool Takes() const { return phase_ == Phase::kOpen; }
  // Is this one lit? With keys or a controller the chosen one is; with the pointer what it is on, and
  // beside everything nothing is.
  bool Lit(HitKind first, size_t index, bool chosen) const {
    if (!pointing_) {
      return chosen;
    }
    const Hit hit = HitAt(pointer_x_, pointer_y_);
    const bool parts = first == HitKind::kRow || first == HitKind::kSetting;
    return hit.index == index && int(hit.kind) >= int(first) &&
           int(hit.kind) <= int(first) + (parts ? 3 : 0);
  }
  void Move(int step, bool repeat);
  void Change(int step, bool wrap);
  void ChangeTo(int index);
  void Accept(double now);
  void Back(double now);
  void Start(double now);
  void Tab(int step);
  void Jump(bool last);
  void Defaults();
  void Apply();
  void EnterValues();
  void ChooseRow(double now);
  void Resume(double now);
  void BeginClose(double now);
  void EnterSettings();
  void LeaveSettings(After after, double now);
  void FinishLeave(double now);
  void ReloadPages();
  void EndCapture(const std::string* bind);
  void SortRows();
  void ShowBox(Box box) {
    box_ = box;
    button_ = 0;
    layout_current_ = false;
  }
  Hit HitAt(float x, float y) const;
  // What the pointer is on right now, while it was the last thing used.
  void Activate(const Hit& hit, double now);
  void DragTo(float x);
  RowBox MakeRow(const Rect& box, float padding, bool value, float value_part) const;
  void FitRow(const TextMeasure& measure, RowBox& row, std::string_view label, float label_size,
              std::string_view value, float value_size, std::string_view tag) const;
  void LayoutRows(const TextMeasure& measure);
  void LayoutHelp(const TextMeasure& measure);
  void LayoutSettings(const TextMeasure& measure);
  void LayoutBox(const TextMeasure& measure);
  void LayoutFooter(const TextMeasure& measure);

  PauseMenuStyle style_;
  PauseMenuTexts texts_;
  PauseMenuSettings* settings_;
  std::string (*key_name_)(VirtualKey);

  Phase phase_ = Phase::kClosed;
  bool motion_ = true;
  bool window_ = false;
  double phase_since_ = 0.0;
  bool fade_done_ = false;
  std::vector<PauseMenuRow> rows_;
  size_t row_ = 0;
  bool in_settings_ = false;
  std::vector<Page> pages_;
  std::map<std::string, std::string, std::less<>> applied_;  // key: the choice in use
  size_t tab_ = 0;
  size_t setting_ = 0;
  bool capturing_ = false;
  Box box_ = Box::kNone;
  int button_ = 0;
  After after_;
  std::vector<Output> outputs_;

  // Scrolling, in rows; the layout brings the focus into view when asked.
  int rows_scroll_ = 0, list_scroll_ = 0;
  int rows_shown_ = 0, list_shown_ = 0;
  bool reveal_row_ = true, reveal_setting_ = true;

  std::array<bool, 256> keys_down_{};
  bool pad_seen_ = false;
  uint32_t pad_bits_ = 0;
  uint32_t pad_ignore_ = 0;  // held since before the menu opened
  uint32_t repeat_bit_ = 0;
  double repeat_at_ = 0.0;
  bool pointer_known_ = false;
  bool pointing_ = false;  // the pointer was used last: only what lies under it is lit
  Hit pointed_;
  float pointer_x_ = 0.0f, pointer_y_ = 0.0f;
  float anchor_x_ = 0.0f, anchor_y_ = 0.0f;  // where it rested when a controller took over
  Hit press_;
  bool pressing_ = false, dragging_ = false;
  float press_x_ = 0.0f;
  PromptDevice device_ = PromptDevice::kKeyboard;
  bool nintendo_by_label_ = false;

  Layout layout_;
  // False from a change of what is on screen until the next UpdateLayout: the pointer hits nothing.
  bool layout_current_ = false;
};

}  // namespace rex::ui::pause_menu

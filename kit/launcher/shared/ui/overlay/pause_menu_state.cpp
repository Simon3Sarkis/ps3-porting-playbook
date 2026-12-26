/**
 * @file        ui/overlay/pause_menu_state.cpp
 *
 * @brief       The pause menu without its drawing (pause_menu_state.h).
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#include "pause_menu_state.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

#include "text_utf8.h"

namespace rex::ui::pause_menu {

namespace {

// X_INPUT_GAMEPAD_* bits, kept local so the UI layer does not depend on input.
constexpr uint32_t kPadUp = 0x0001;
constexpr uint32_t kPadDown = 0x0002;
constexpr uint32_t kPadLeft = 0x0004;
constexpr uint32_t kPadRight = 0x0008;
constexpr uint32_t kPadStart = 0x0010;
constexpr uint32_t kPadLb = 0x0100;
constexpr uint32_t kPadRb = 0x0200;
constexpr uint32_t kPadA = 0x1000;
constexpr uint32_t kPadB = 0x2000;
constexpr uint32_t kPadX = 0x4000;
constexpr uint32_t kPadY = 0x8000;
// The left stick as buttons of its own, above the real ones.
constexpr uint32_t kStickUp = 0x10000;
constexpr uint32_t kStickDown = 0x20000;
constexpr uint32_t kStickLeft = 0x40000;
constexpr uint32_t kStickRight = 0x80000;
constexpr int kStickOn = 18000;   // of 32767
constexpr int kStickOff = 12000;  // a direction in use holds until here

float Round(float v) {
  return std::round(v);
}
Rect Rounded(float x0, float y0, float x1, float y1) {
  return {Round(x0), Round(y0), Round(x1), Round(y1)};
}
size_t Index(VirtualKey key) {
  return size_t(key);
}

// The bytes of `text` up to `count` characters, without half a character.
size_t CharacterEnd(std::string_view text, size_t from) {
  size_t next = from;
  overlay_text::NextCodepoint(text, next);
  return std::min(next, text.size());
}

std::string CutToWidth(const TextMeasure& measure, std::string_view text, float size, float width,
                       Face face) {
  size_t end = 0;
  while (end < text.size()) {
    const size_t next = CharacterEnd(text, end);
    if (measure.Width(std::string(text.substr(0, next)) + "...", size, face) > width) {
      break;
    }
    end = next;
  }
  while (end > 0 && text[end - 1] == ' ') {
    --end;
  }
  return std::string(text.substr(0, end)) + "...";
}

std::vector<std::string> Wrap(const TextMeasure& measure, std::string_view text, float size,
                              float width) {
  std::vector<std::string> lines;
  std::string line;
  size_t i = 0;
  auto finish = [&] {
    lines.push_back(std::move(line));
    line.clear();
  };
  while (i < text.size()) {
    if (text[i] == '\n') {
      finish();
      ++i;
      continue;
    }
    if (text[i] == ' ') {
      ++i;
      continue;
    }
    const size_t end = std::min(text.find_first_of(" \n", i), text.size());
    std::string word(text.substr(i, end - i));
    i = end;
    const std::string longer = line.empty() ? word : line + " " + word;
    if (measure.Width(longer, size, Face::kHelp) <= width) {
      line = longer;
      continue;
    }
    if (!line.empty()) {
      finish();
    }
    // A word wider than the box goes on in the next line.
    while (measure.Width(word, size, Face::kHelp) > width) {
      size_t fits = CharacterEnd(word, 0);
      while (fits < word.size()) {
        const size_t next = CharacterEnd(word, fits);
        if (measure.Width(std::string_view(word).substr(0, next), size, Face::kHelp) > width) {
          break;
        }
        fits = next;
      }
      if (fits >= word.size()) {
        break;
      }
      line = word.substr(0, fits);
      finish();
      word.erase(0, fits);
    }
    line = std::move(word);
  }
  if (!line.empty() || lines.empty()) {
    finish();
  }
  return lines;
}

}  // namespace

FittedLine FitLine(const TextMeasure& measure, std::string_view text, float size, float width,
                   float smallest) {
  FittedLine out;
  out.text = std::string(text);
  out.size = size;
  out.width = measure.Width(text, size, Face::kText);
  if (out.width <= width || width <= 0.0f) {
    return out;
  }
  // Widths grow with the size, but not exactly (the plain font's letters are hinted per size).
  float fitted = size * width / out.width;
  for (int i = 0; i < 4 && fitted > size * smallest; ++i) {
    out.width = measure.Width(text, fitted, Face::kText);
    if (out.width <= width) {
      out.size = fitted;
      return out;
    }
    fitted *= 0.985f * width / out.width;
  }
  out.size = size * smallest;
  out.width = measure.Width(text, out.size, Face::kText);
  if (out.width > width) {
    out.text = CutToWidth(measure, text, out.size, width, Face::kText);
    out.width = measure.Width(out.text, out.size, Face::kText);
  }
  return out;
}

FittedText FitText(const TextMeasure& measure, std::string_view text, float size, float width,
                   float height, float smallest) {
  FittedText out;
  auto lines_that_fit = [&](float s) {
    return std::max(1, int((height - s) / (s * kLineStep) + 1.001f));
  };
  auto finish = [&](float s) {
    out.size = s;
    out.height = s + float(out.lines.size() - 1) * s * kLineStep;
    return out;
  };
  for (float k = 1.0f; k > smallest - 0.001f; k -= 0.07f) {
    out.lines = Wrap(measure, text, size * k, width);
    if (int(out.lines.size()) <= lines_that_fit(size * k)) {
      return finish(size * k);
    }
  }
  const float s = size * smallest;
  out.lines = Wrap(measure, text, s, width);
  const size_t most = size_t(lines_that_fit(s));
  if (out.lines.size() > most) {
    out.lines.resize(most);
    out.lines.back() = CutToWidth(measure, out.lines.back(), s, width, Face::kHelp);
  }
  return finish(s);
}

std::vector<PromptGlyph> PromptGlyphs(PromptDevice device, PromptButton button,
                                      bool nintendo_by_label) {
  using Shape = PromptGlyph::Shape;
  if (device == PromptDevice::kKeyboard) {
    switch (button) {
      case PromptButton::kAccept:
        return {{Shape::kKey, "Enter"}};
      case PromptButton::kBack:
        return {{Shape::kKey, "Esc"}};
      case PromptButton::kChange:
        return {{Shape::kKeyLeft, ""}, {Shape::kKeyRight, ""}};
      case PromptButton::kPage:
        return {{Shape::kKey, "Q"}, {Shape::kKey, "E"}};
      case PromptButton::kDefaults:
        return {{Shape::kKey, "F5"}};
      case PromptButton::kClear:
        return {{Shape::kKey, "Del"}};
      case PromptButton::kApply:
        return {{Shape::kKey, "R"}};
    }
  }
  const bool ps = device == PromptDevice::kPlayStation;
  const bool nintendo = device == PromptDevice::kNintendo;
  // The Xbox's and the Deck's bottom, right and left button are A, B and X; on a Nintendo pad the
  // same places are labelled B, A and Y.
  const bool swap = nintendo && !nintendo_by_label;
  const bool colors = device == PromptDevice::kXbox;
  switch (button) {
    case PromptButton::kAccept:
      if (ps) {
        return {{Shape::kCross, "", 0x7FA8F0FF}};
      }
      return {{Shape::kDisc, swap ? "B" : "A", colors ? Color(0x6CC24AFF) : Color(0)}};
    case PromptButton::kBack:
      if (ps) {
        return {{Shape::kCircle, "", 0xF0606AFF}};
      }
      return {{Shape::kDisc, swap ? "A" : "B", colors ? Color(0xF0483CFF) : Color(0)}};
    case PromptButton::kDefaults:
      if (ps) {
        return {{Shape::kSquare, "", 0xE58CC8FF}};
      }
      return {{Shape::kDisc, swap ? "Y" : "X", colors ? Color(0x4A9CF0FF) : Color(0)}};
    case PromptButton::kApply:
      if (ps) {
        return {{Shape::kTriangle, "", 0x58C8A8FF}};
      }
      return {{Shape::kDisc, swap ? "X" : "Y", colors ? Color(0xF0C030FF) : Color(0)}};
    case PromptButton::kChange:
      return {{Shape::kDpad, ""}};
    case PromptButton::kPage: {
      const bool one = ps || device == PromptDevice::kSteam;
      return {{Shape::kBumper, one        ? "L1"
                               : nintendo ? "L"
                                          : "LB"},
              {Shape::kBumper, one        ? "R1"
                               : nintendo ? "R"
                                          : "RB"}};
    }
    case PromptButton::kClear:
      break;  // a key only
  }
  return {};
}

float ScaleFor(float width, float height) {
  const float natural = height / 1080.0f;
  // 820 x 1240 units: the least the layout works in.
  const float readable = std::min({0.8f, height / 820.0f, width / 1240.0f});
  return std::max(std::min(std::max(natural, readable), width / 1240.0f), 0.1f);
}

State::State(const PauseMenuStyle& style, const PauseMenuTexts& texts, PauseMenuSettings* settings,
             std::string (*key_name)(VirtualKey))
    : style_(style), texts_(texts), settings_(settings), key_name_(key_name) {}

std::string State::Cased(std::string_view text) const {
  return overlay_text::Upper(std::string(text), style_.uppercase);
}

void State::SortRows() {
  if (!settings_) {
    std::erase_if(
        rows_, [](const PauseMenuRow& row) { return row.place == PauseMenuRow::Place::kSettings; });
  }
  for (PauseMenuRow& row : rows_) {
    row.index = std::clamp(row.index, 0, std::max(0, int(row.choices.size()) - 1));
  }
  std::stable_sort(rows_.begin(), rows_.end(),
                   [](const PauseMenuRow& a, const PauseMenuRow& b) { return a.place < b.place; });
}

void State::Open(std::vector<PauseMenuRow> rows, bool motion, double now) {
  rows_ = std::move(rows);
  SortRows();
  motion_ = motion;
  layout_current_ = false;
  phase_ = Phase::kOpen;
  phase_since_ = now;
  fade_done_ = false;
  const auto start = std::find_if(rows_.begin(), rows_.end(),
                                  [](const PauseMenuRow& row) { return row.focus; });
  row_ = start != rows_.end() ? size_t(start - rows_.begin()) : 0;
  rows_scroll_ = list_scroll_ = 0;
  reveal_row_ = reveal_setting_ = true;
  in_settings_ = false;
  pages_.clear();
  applied_.clear();
  tab_ = setting_ = 0;
  capturing_ = false;
  ShowBox(Box::kNone);
  outputs_.clear();
  keys_down_.fill(false);
  pad_seen_ = false;
  pad_bits_ = pad_ignore_ = repeat_bit_ = 0;
  pointer_known_ = pressing_ = dragging_ = false;
}

void State::SetRows(std::vector<PauseMenuRow> rows) {
  layout_current_ = false;
  pressing_ = dragging_ = false;
  const std::string id = row_ < rows_.size() ? rows_[row_].id : std::string();
  rows_ = std::move(rows);
  SortRows();
  const auto it = std::find_if(rows_.begin(), rows_.end(),
                               [&](const PauseMenuRow& row) { return row.id == id; });
  row_ = it != rows_.end() ? size_t(it - rows_.begin()) : 0;
  if (box_ == Box::kConfirm && it == rows_.end()) {
    ShowBox(Box::kNone);
  }
  reveal_row_ = true;
}

void State::Close(double now) {
  if (phase_ != Phase::kOpen && phase_ != Phase::kChosen) {
    return;
  }
  if (in_settings_) {
    settings_->Revert();
    settings_->Hold(false);
    in_settings_ = false;
  }
  capturing_ = false;
  ShowBox(Box::kNone);
  BeginClose(now);
}

void State::AskToClose(double now) {
  if (window_) {
    if (phase_ == Phase::kOpen) {
      capturing_ = false;
      ShowBox(Box::kNone);
      Resume(now);
    }
    return;
  }
  if (phase_ != Phase::kOpen || !in_settings_ || !settings_->HasPendingChanges()) {
    Close(now);
    return;
  }
  capturing_ = false;
  if (box_ == Box::kApply) {
    after_ = {true, false, row_};  // the question is there already
    return;
  }
  LeaveSettings({true, false, row_}, now);
}

bool State::animating(double now) const {
  if (phase_ == Phase::kClosed || !motion_) {
    return false;
  }
  return phase_ == Phase::kClosing || now - phase_since_ < kFade;
}

float State::Presence(double now) const {
  if (phase_ == Phase::kClosed) {
    return 0.0f;
  }
  if (!motion_) {
    return phase_ == Phase::kClosing ? 0.0f : 1.0f;
  }
  const float t = float(std::clamp((now - phase_since_) / kFade, 0.0, 1.0));
  if (phase_ == Phase::kClosing) {
    return (1.0f - t) * (1.0f - t);
  }
  // A row can be chosen before the menu has faded in; phase_since_ stays the opening's then.
  return 1.0f - (1.0f - t) * (1.0f - t);
}

std::vector<Output> State::TakeOutputs() {
  return std::exchange(outputs_, {});
}

bool State::shows_settings() const {
  return in_settings_ ||
         (row_ < rows_.size() && rows_[row_].place == PauseMenuRow::Place::kSettings);
}

bool State::Tick(double now) {
  bool changed = false;
  if (phase_ == Phase::kClosing) {
    changed = true;
    if (!motion_ || now - phase_since_ >= kFade) {
      phase_ = Phase::kClosed;
      outputs_.push_back({Output::Kind::kClosed});
    }
    return changed;
  }
  if (motion_ && !fade_done_ && phase_ != Phase::kClosed) {
    changed = true;
    fade_done_ = now - phase_since_ >= kFade;
  }
  if (Takes() && !capturing_ && repeat_bit_ && now >= repeat_at_) {
    repeat_at_ = std::max(repeat_at_ + kRepeatStep, now);
    if (repeat_bit_ & (kPadUp | kStickUp)) {
      Move(-1, true);
    } else if (repeat_bit_ & (kPadDown | kStickDown)) {
      Move(1, true);
    } else if (repeat_bit_ & (kPadLeft | kStickLeft)) {
      Change(-1, false);
    } else {
      Change(1, false);
    }
    changed = true;
  }
  return changed;
}

// ---------------------------------------------------------------------------------------------
// What the player can do.

void State::Move(int step, bool repeat) {
  if (box_ != Box::kNone) {
    button_ = std::clamp(button_ + step, 0, 1);
    return;
  }
  // A fresh press at the end goes round; a held direction stops there.
  auto moved = [&](size_t at, size_t count) {
    if (count == 0) {
      return at;
    }
    const int to = int(at) + step;
    if (to < 0 || to >= int(count)) {
      return repeat ? at : (to < 0 ? count - 1 : size_t(0));
    }
    return size_t(to);
  };
  if (in_settings_) {
    setting_ = moved(setting_, tab_ < pages_.size() ? pages_[tab_].rows.size() : 0);
    reveal_setting_ = true;
    return;
  }
  row_ = moved(row_, rows_.size());
  reveal_row_ = true;
  if (shows_settings() && pages_.empty()) {
    ReloadPages();
  }
}

void State::Jump(bool last) {
  if (box_ != Box::kNone) {
    button_ = last ? 1 : 0;
  } else if (in_settings_) {
    const size_t count = tab_ < pages_.size() ? pages_[tab_].rows.size() : 0;
    setting_ = last && count ? count - 1 : 0;
    reveal_setting_ = true;
  } else {
    row_ = last && !rows_.empty() ? rows_.size() - 1 : 0;
    reveal_row_ = true;
    if (shows_settings() && pages_.empty()) {
      ReloadPages();
    }
  }
}

void State::ChangeTo(int index) {
  if (in_settings_) {
    if (tab_ >= pages_.size() || setting_ >= pages_[tab_].rows.size()) {
      return;
    }
    const PauseMenuSettings::Row row = pages_[tab_].rows[setting_];
    if (row.is_key || !row.grey.empty() || index == row.index || index < 0 || index >= int(row.choices.size())) {
      return;
    }
    settings_->Choose(row.key, index);
    ReloadPages();
    return;
  }
  if (row_ >= rows_.size()) {
    return;
  }
  PauseMenuRow& row = rows_[row_];
  if (index == row.index || index < 0 || index >= int(row.choices.size())) {
    return;
  }
  row.index = index;
  outputs_.push_back({Output::Kind::kChanged, row_, index});
}

void State::Change(int step, bool wrap) {
  if (box_ != Box::kNone) {
    button_ = std::clamp(button_ + step, 0, 1);
    return;
  }
  int index = 0, count = 0;
  if (in_settings_) {
    if (tab_ >= pages_.size() || setting_ >= pages_[tab_].rows.size()) {
      return;
    }
    const auto& row = pages_[tab_].rows[setting_];
    index = row.index;
    count = row.is_key ? 0 : int(row.choices.size());
  } else if (row_ < rows_.size()) {
    if (rows_[row_].place == PauseMenuRow::Place::kSettings && step > 0) {
      EnterSettings();
      return;
    }
    index = rows_[row_].index;
    count = int(rows_[row_].choices.size());
  }
  if (count < 2) {
    return;
  }
  const int to = index + step;
  ChangeTo(wrap ? (to + count) % count : std::clamp(to, 0, count - 1));
}

void State::Accept(double now) {
  if (box_ == Box::kConfirm) {
    const bool yes = button_ == 1;
    ShowBox(Box::kNone);
    if (yes) {
      ChooseRow(now);
    }
    return;
  }
  if (box_ == Box::kApply) {
    const bool apply = button_ == 0;
    ShowBox(Box::kNone);
    if (apply) {
      settings_->Apply();
    } else {
      settings_->Revert();
    }
    if (window_) {
      after_ = {};
      ReloadPages();
      if (!settings_->HasPendingChanges()) {  // else they could not be saved: it stays open
        BeginClose(now);
      }
      return;
    }
    FinishLeave(now);
    return;
  }
  if (in_settings_) {
    if (tab_ < pages_.size() && setting_ < pages_[tab_].rows.size() &&
        pages_[tab_].rows[setting_].is_key) {
      capturing_ = pages_[tab_].rows[setting_].grey.empty();  // a grey row waits for no key
      return;
    }
    Change(1, true);
    return;
  }
  if (row_ >= rows_.size()) {
    return;
  }
  const PauseMenuRow& row = rows_[row_];
  if (row.place == PauseMenuRow::Place::kResume) {
    Resume(now);
  } else if (row.place == PauseMenuRow::Place::kSettings) {
    EnterSettings();
  } else if (!row.choices.empty()) {
    Change(1, true);
  } else if (!row.confirm.empty()) {
    ShowBox(Box::kConfirm);  // the focus on No
  } else {
    ChooseRow(now);
  }
}

void State::ChooseRow(double now) {
  outputs_.push_back({Output::Kind::kChosen, row_});
  if (window_) {
    return;
  }
  if (rows_[row_].stay_open) {
    phase_ = Phase::kChosen;
  } else {
    BeginClose(now);
  }
}

void State::Resume(double now) {
  if (window_) {
    if (settings_->HasPendingChanges()) {
      ShowBox(Box::kApply);
    } else {
      BeginClose(now);
    }
    return;
  }
  const auto it = std::find_if(rows_.begin(), rows_.end(), [](const PauseMenuRow& row) {
    return row.place == PauseMenuRow::Place::kResume;
  });
  if (it != rows_.end()) {
    row_ = size_t(it - rows_.begin());
    outputs_.push_back({Output::Kind::kChosen, row_});
  }
  BeginClose(now);
}

void State::BeginClose(double now) {
  // From where the fade in had come to, if it was still running.
  const float presence = Presence(now);
  phase_ = Phase::kClosing;
  phase_since_ = now;
  if (motion_ && presence < 1.0f) {
    phase_since_ -= double(1.0f - std::sqrt(presence)) * kFade;
  }
  repeat_bit_ = 0;
  pressing_ = dragging_ = false;
}

void State::Back(double now) {
  if (box_ != Box::kNone) {
    ShowBox(Box::kNone);
  } else if (in_settings_) {
    LeaveSettings({false, false, row_}, now);
  } else {
    Resume(now);
  }
}

void State::Start(double now) {
  if (box_ != Box::kNone) {
    ShowBox(Box::kNone);
  } else if (in_settings_) {
    LeaveSettings({true, false, row_}, now);
  } else {
    Resume(now);
  }
}

void State::Tab(int step) {
  if (box_ != Box::kNone || !shows_settings() || pages_.empty()) {
    return;
  }
  if (!in_settings_) {
    EnterSettings();
  }
  const int count = int(pages_.size());
  tab_ = size_t((int(tab_) + step + count) % count);
  setting_ = 0;
  list_scroll_ = 0;
  reveal_setting_ = true;
  layout_current_ = false;
}

void State::Defaults() {
  if (in_settings_ && box_ == Box::kNone && settings_->HasDefaults()) {
    settings_->RestoreDefaults();
    ReloadPages();
  }
}

void State::Refresh() {
  if (in_settings_ || window_) {
    ReloadPages();
  }
}

void State::Apply() {
  if (window_) {
    if (box_ == Box::kNone && settings_->HasPendingChanges()) {
      settings_->Apply();
      ReloadPages();
    }
    return;
  }
  if (in_settings_ && box_ == Box::kNone && settings_->HasPendingChanges()) {
    after_ = {false, false, row_, true};
    ShowBox(Box::kApply);
  }
}

void State::ReloadPages() {
  if (!settings_) {
    return;
  }
  std::vector<Page> pages;
  for (PauseMenuSettings::Row& row : settings_->Rows()) {
    if (row.choices.empty()) {
      continue;
    }
    row.index = std::clamp(row.index, 0, int(row.choices.size()) - 1);
    auto it = std::find_if(pages.begin(), pages.end(),
                           [&](const Page& page) { return page.title == row.page; });
    if (it == pages.end()) {
      pages.push_back({row.page, {}});
      it = std::prev(pages.end());
    }
    it->rows.push_back(std::move(row));
  }
  const size_t before = tab_ < pages_.size() ? pages_[tab_].rows.size() : 0;
  pages_ = std::move(pages);
  tab_ = std::min(tab_, pages_.empty() ? size_t(0) : pages_.size() - 1);
  const size_t count = pages_.empty() ? 0 : pages_[tab_].rows.size();
  setting_ = std::min(setting_, count ? count - 1 : 0);
  if (count != before) {
    layout_current_ = false;
  }
}

bool State::Changed(const PauseMenuSettings::Row& row) const {
  if (window_) {
    return row.changed;
  }
  const auto it = applied_.find(row.key);
  return it != applied_.end() && size_t(row.index) < row.choices.size() &&
         it->second != row.choices[size_t(row.index)];
}

void State::EnterValues() {
  applied_.clear();
  for (const Page& page : pages_) {
    for (const auto& row : page.rows) {
      applied_[row.key] = row.choices[size_t(row.index)];
    }
  }
}

void State::EnterSettings() {
  if (in_settings_ || !settings_) {
    return;
  }
  settings_->Hold(true);
  ReloadPages();
  if (pages_.empty()) {
    settings_->Hold(false);
    return;
  }
  EnterValues();
  in_settings_ = true;
  setting_ = 0;
  list_scroll_ = 0;
  reveal_setting_ = true;
}

void State::LeaveSettings(After after, double now) {
  after_ = after;
  capturing_ = false;
  if (!window_ && settings_->HasPendingChanges()) {
    ShowBox(Box::kApply);
    return;
  }
  FinishLeave(now);
}

void State::FinishLeave(double now) {
  if (after_.stay) {
    after_ = {};
    ReloadPages();
    EnterValues();
    return;
  }
  settings_->Hold(false);
  in_settings_ = false;
  applied_.clear();
  ReloadPages();
  const After after = std::exchange(after_, {});
  if (after.close) {
    Resume(now);
    return;
  }
  row_ = std::min(after.row, rows_.empty() ? size_t(0) : rows_.size() - 1);
  reveal_row_ = true;
  if (after.choose) {
    Accept(now);
  }
}

void State::EndCapture(const std::string* bind) {
  capturing_ = false;
  if (bind && tab_ < pages_.size() && setting_ < pages_[tab_].rows.size()) {
    settings_->ChooseKey(pages_[tab_].rows[setting_].key, *bind);
    ReloadPages();
  }
}

// ---------------------------------------------------------------------------------------------
// Input.

bool State::TakesKey(VirtualKey key, bool repeat, bool alt) const {
  const size_t i = Index(key);
  if (i >= keys_down_.size()) {
    return false;
  }
  if (phase_ == Phase::kClosed || phase_ == Phase::kClosing) {
    // The repeats of a key still held from the menu; a new press of it is the game's (the release
    // was missed, e.g. while another window was in front).
    return keys_down_[i] && repeat;
  }
  if (alt && key != VirtualKey::kMenu && key != VirtualKey::kLMenu && key != VirtualKey::kRMenu) {
    return false;
  }
  if (capturing_) {
    return true;
  }
  const bool function_key = key >= VirtualKey::kF1 && key <= VirtualKey::kF24;
  if (function_key) {
    // F5 = defaults, on the settings page only.
    return key == VirtualKey::kF5 && in_settings_;
  }
  return key != VirtualKey::kOem3 && key != VirtualKey::kSnapshot;
}

bool State::HoldsKeys() const {
  return std::any_of(keys_down_.begin(), keys_down_.end(), [](bool down) { return down; });
}

bool State::KeyDown(VirtualKey key, bool repeat, bool alt, double now) {
  const size_t i = Index(key);
  if (i >= keys_down_.size() || !TakesKey(key, repeat, alt)) {
    return false;
  }
  if (repeat && !keys_down_[i]) {
    return false;  // held since before the menu opened
  }
  keys_down_[i] = true;
  if (!Takes()) {
    return false;
  }
  // A question with no answer lit, because the pointer is beside both: the first key only lights one.
  const bool blind = pointing_ && box_ != Box::kNone && !button_lit(0) && !button_lit(1);
  pointing_ = false;
  if (blind && key == VirtualKey::kReturn) {
    return true;
  }
  if (capturing_) {
    if (repeat) {
      return false;
    }
    if (key == VirtualKey::kEscape) {
      EndCapture(nullptr);
      return true;
    }
    const std::string bind =
        key == VirtualKey::kDelete || !key_name_ ? std::string() : key_name_(key);
    if (bind.empty() && key != VirtualKey::kDelete) {
      return false;  // not a key that can be bound: keep waiting
    }
    EndCapture(&bind);
    return true;
  }
  switch (key) {
    case VirtualKey::kUp:
    case VirtualKey::kW:
      Move(-1, repeat);
      return true;
    case VirtualKey::kDown:
    case VirtualKey::kS:
      Move(1, repeat);
      return true;
    case VirtualKey::kLeft:
    case VirtualKey::kA:
      Change(-1, false);
      return true;
    case VirtualKey::kRight:
    case VirtualKey::kD:
      Change(1, false);
      return true;
    default:
      break;
  }
  if (repeat) {
    return false;
  }
  switch (key) {
    case VirtualKey::kReturn:
    case VirtualKey::kSpace:
      Accept(now);
      return true;
    case VirtualKey::kEscape:
    case VirtualKey::kBack:
      Back(now);
      return true;
    case VirtualKey::kQ:
    case VirtualKey::kPrior:
      Tab(-1);
      return true;
    case VirtualKey::kE:
    case VirtualKey::kNext:
      Tab(1);
      return true;
    case VirtualKey::kHome:
      Jump(false);
      return true;
    case VirtualKey::kEnd:
      Jump(true);
      return true;
    case VirtualKey::kF5:
      Defaults();
      return true;
    case VirtualKey::kR:
      Apply();
      return true;
    case VirtualKey::kDelete:
      if (in_settings_ && box_ == Box::kNone && tab_ < pages_.size() &&
          setting_ < pages_[tab_].rows.size() && pages_[tab_].rows[setting_].is_key) {
        const std::string none;
        EndCapture(&none);
        return true;
      }
      return false;
    default:
      return false;
  }
}

void State::KeyUp(VirtualKey key) {
  if (const size_t i = Index(key); i < keys_down_.size()) {
    keys_down_[i] = false;
  }
}

bool State::Pad(const PauseMenuPad& pad, double now) {
  uint32_t bits = pad.buttons;
  // The stick counts as the direction it is pushed furthest in, with some play before it lets go.
  const int x = pad.left_x, y = pad.left_y;
  const bool across = std::abs(x) > std::abs(y);
  auto stick = [&](uint32_t bit, int value, bool main_axis) {
    const bool was = (pad_bits_ & bit) != 0;
    if (value > (was ? kStickOff : kStickOn) && (main_axis || was)) {
      bits |= bit;
    }
  };
  stick(kStickLeft, -x, across);
  stick(kStickRight, x, across);
  stick(kStickUp, y, !across);
  stick(kStickDown, -y, !across);

  if (!pad_seen_) {
    pad_seen_ = true;
    pad_ignore_ = bits;
    pad_bits_ = bits;
  }
  pad_ignore_ &= bits;
  const uint32_t pressed = bits & ~pad_bits_ & ~pad_ignore_;
  pad_bits_ = bits;
  if (repeat_bit_ && !(bits & repeat_bit_)) {
    repeat_bit_ = 0;
  }
  if (!pressed || !Takes()) {
    return false;
  }
  if (capturing_) {
    if (pressed & (kPadB | kPadStart)) {
      EndCapture(nullptr);
      return true;
    }
    return false;
  }
  pointing_ = false;
  // One thing at a time: what leaves the menu first.
  if ((pressed & kPadStart) && !(bits & kPadRb)) {  // RB + START is the SDK's menu chord
    Start(now);
  } else if (pressed & kPadB) {
    Back(now);
  } else if (pressed & kPadA) {
    Accept(now);
  } else if (pressed & kPadX) {
    Defaults();
  } else if (pressed & kPadY) {
    Apply();
  } else if (pressed & kPadLb) {
    Tab(-1);
  } else if (pressed & kPadRb) {
    Tab(1);
  } else {
    struct Direction {
      uint32_t bits;
      int move, change;
    };
    static constexpr Direction kDirections[] = {{kPadUp | kStickUp, -1, 0},
                                                {kPadDown | kStickDown, 1, 0},
                                                {kPadLeft | kStickLeft, 0, -1},
                                                {kPadRight | kStickRight, 0, 1}};
    for (const Direction& d : kDirections) {
      if (pressed & d.bits) {
        repeat_bit_ = pressed & d.bits;
        repeat_at_ = now + kRepeatDelay;
        if (d.move) {
          Move(d.move, false);
        } else {
          Change(d.change, false);
        }
        return true;
      }
    }
    return false;
  }
  repeat_bit_ = 0;
  return true;
}

void State::ReleaseInput() {
  keys_down_.fill(false);
  pad_seen_ = false;
  repeat_bit_ = 0;
  pressing_ = dragging_ = false;
}

bool State::SetDevice(PromptDevice device, bool nintendo_by_label) {
  const bool changed = device != device_ || nintendo_by_label != nintendo_by_label_;
  if (device != device_) {
    anchor_x_ = pointer_x_;
    anchor_y_ = pointer_y_;
  }
  device_ = device;
  nintendo_by_label_ = nintendo_by_label;
  return changed;
}

State::Hit State::HitAt(float x, float y) const {
  if (!layout_current_) {
    return {};
  }
  auto in_row = [&](const RowBox& row, size_t i, HitKind kind) -> Hit {
    // The kinds follow each other: the row, its left arrow, its value, its right arrow.
    const int base = int(kind);
    if (row.has_value) {
      if (row.left.Contains(x, y)) {
        return {HitKind(base + 1), i};
      }
      if (row.value.Contains(x, y)) {
        return {HitKind(base + 2), i};
      }
      if (row.right.Contains(x, y)) {
        return {HitKind(base + 3), i};
      }
    }
    return {kind, i};
  };
  for (size_t i = 0; i < layout_.prompts.size(); ++i) {
    if (layout_.prompts[i].box.Contains(x, y)) {
      return {HitKind::kPrompt, i};
    }
  }
  if (layout_.box_up) {
    for (size_t i = 0; i < layout_.buttons.size(); ++i) {
      if (layout_.buttons[i].Contains(x, y)) {
        return {HitKind::kButton, i};
      }
    }
    return {};
  }
  for (size_t i = 0; i < layout_.rows.size(); ++i) {
    if (layout_.rows[i].visible && layout_.rows[i].box.Contains(x, y)) {
      return in_row(layout_.rows[i], i, HitKind::kRow);
    }
  }
  if (layout_.settings) {
    for (size_t i = 0; i < layout_.tabs.size(); ++i) {
      if (layout_.tabs[i].Contains(x, y)) {
        return {HitKind::kTab, i};
      }
    }
    for (size_t i = 0; i < layout_.settings_rows.size(); ++i) {
      if (layout_.settings_rows[i].visible && layout_.settings_rows[i].box.Contains(x, y)) {
        return in_row(layout_.settings_rows[i], i, HitKind::kSetting);
      }
    }
  }
  return {};
}

bool State::PointerMove(float x, float y, bool real) {
  const bool moved = real && pointer_known_ && (x != pointer_x_ || y != pointer_y_);
  if (!pointer_known_ || !real) {
    anchor_x_ = x;
    anchor_y_ = y;
  }
  pointer_known_ = true;
  pointer_x_ = x;
  pointer_y_ = y;
  if (!moved || !Takes() || capturing_) {
    return false;
  }
  // With a controller in hand a bumped mouse doesn't count.
  if (device_ != PromptDevice::kKeyboard && !pressing_ &&
      std::abs(x - anchor_x_) + std::abs(y - anchor_y_) < 8.0f) {
    return false;
  }
  if (pressing_ && (press_.kind == HitKind::kSettingValue || press_.kind == HitKind::kRowValue)) {
    if (!dragging_ && std::abs(x - press_x_) > 8.0f * layout_.scale) {
      dragging_ = true;
    }
    if (dragging_) {
      DragTo(x);
      return true;
    }
    return false;
  }
  const Hit hit = HitAt(x, y);
  const bool other = !pointing_ || pointed_ != hit;
  pointing_ = true;
  pointed_ = hit;
  switch (hit.kind) {
    case HitKind::kRow:
    case HitKind::kRowLeft:
    case HitKind::kRowValue:
    case HitKind::kRowRight:
      // With the settings page open a pointer crossing the rows must not leave it.
      if (in_settings_ || row_ == hit.index) {
        return other;
      }
      row_ = hit.index;
      if (shows_settings() && pages_.empty()) {
        ReloadPages();
      }
      return true;
    case HitKind::kSetting:
    case HitKind::kSettingLeft:
    case HitKind::kSettingValue:
    case HitKind::kSettingRight:
      if (!in_settings_ || setting_ == hit.index) {
        return other;
      }
      setting_ = hit.index;
      return true;
    case HitKind::kButton:
      if (button_ == int(hit.index)) {
        return other;
      }
      button_ = int(hit.index);
      return true;
    default:
      return other;
  }
}

void State::DragTo(float x) {
  const bool setting = press_.kind == HitKind::kSettingValue;
  const auto& boxes = setting ? layout_.settings_rows : layout_.rows;
  if (press_.index >= boxes.size()) {
    return;
  }
  const Rect& value = boxes[press_.index].value;
  const size_t count =
      setting ? pages_[tab_].rows[press_.index].choices.size() : rows_[press_.index].choices.size();
  if (count < 2 || value.width() <= 0.0f) {
    return;
  }
  const float part = std::clamp((x - value.x0) / value.width(), 0.0f, 1.0f);
  ChangeTo(int(std::lround(part * float(count - 1))));
}

bool State::PointerDown(int button, double now) {
  if (!Takes()) {
    return false;
  }
  if (capturing_) {
    const std::string bind = button == 0 ? "LMB" : button == 1 ? "RMB" : "MMB";
    EndCapture(&bind);
    press_ = {};
    return true;
  }
  if (button == 1) {
    if (!window_ || in_settings_ || box_ != Box::kNone) {
      Back(now);
    }
    return true;
  }
  if (button != 0) {
    return false;
  }
  press_ = HitAt(pointer_x_, pointer_y_);
  press_x_ = pointer_x_;
  pressing_ = true;
  dragging_ = false;
  switch (press_.kind) {
    case HitKind::kRow:
    case HitKind::kRowLeft:
    case HitKind::kRowValue:
    case HitKind::kRowRight:
      if (!in_settings_) {
        row_ = press_.index;
        if (shows_settings() && pages_.empty()) {
          ReloadPages();
        }
      }
      return true;
    case HitKind::kTab:
    case HitKind::kSetting:
    case HitKind::kSettingLeft:
    case HitKind::kSettingValue:
    case HitKind::kSettingRight:
      EnterSettings();
      if (!in_settings_) {
        press_ = {};
      } else if (press_.kind != HitKind::kTab) {
        setting_ = press_.index;
      }
      return true;
    case HitKind::kButton:
      button_ = int(press_.index);
      return true;
    default:
      return false;
  }
}

bool State::PointerUp(int button, double now) {
  if (button != 0 || !pressing_) {
    return false;
  }
  pressing_ = false;
  const bool dragged = std::exchange(dragging_, false);
  if (!Takes() || dragged || press_.kind == HitKind::kNone ||
      HitAt(pointer_x_, pointer_y_) != press_) {
    return false;
  }
  Activate(press_, now);
  return true;
}

void State::Activate(const Hit& hit, double now) {
  switch (hit.kind) {
    case HitKind::kRowLeft:
      if (!in_settings_) {
        Change(-1, false);
        return;
      }
      break;
    case HitKind::kRowRight:
      if (!in_settings_) {
        Change(1, false);
        return;
      }
      break;
    case HitKind::kSettingLeft:
    case HitKind::kSettingRight:
      if (!pages_[tab_].rows[setting_].is_key) {
        Change(hit.kind == HitKind::kSettingLeft ? -1 : 1, false);
        return;
      }
      Accept(now);
      return;
    case HitKind::kSettingValue:
      Accept(now);
      return;
    case HitKind::kSetting:
      // The label only takes the focus; a key row waits for its key.
      if (pages_[tab_].rows[setting_].is_key) {
        Accept(now);
      }
      return;
    case HitKind::kTab:
      if (hit.index < pages_.size() && tab_ != hit.index) {
        tab_ = hit.index;
        setting_ = 0;
        list_scroll_ = 0;
        reveal_setting_ = true;
        layout_current_ = false;
      }
      return;
    case HitKind::kButton:
      Accept(now);
      return;
    case HitKind::kPrompt:
      if (hit.index < layout_.prompts.size()) {
        switch (layout_.prompts[hit.index].prompt.button) {
          case PromptButton::kAccept:
            Accept(now);
            break;
          case PromptButton::kBack:
            Back(now);
            break;
          case PromptButton::kChange:
            Change(1, true);
            break;
          case PromptButton::kPage:
            Tab(1);
            break;
          case PromptButton::kDefaults:
            Defaults();
            break;
          case PromptButton::kApply:
            Apply();
            break;
          case PromptButton::kClear:
            break;
        }
      }
      return;
    default:
      break;
  }
  // A row of the column.
  if (!in_settings_) {
    Accept(now);
  } else if (rows_[hit.index].place != PauseMenuRow::Place::kSettings) {
    // With a value it only gets the focus; its question or action is one more click away.
    const PauseMenuRow& row = rows_[hit.index];
    LeaveSettings({row.place == PauseMenuRow::Place::kResume, window_, hit.index}, now);
  }
}

bool State::Wheel(float notches) {
  if (!Takes() || notches == 0.0f) {
    return false;
  }
  if (capturing_) {
    const std::string bind = notches > 0.0f ? "WheelUp" : "WheelDown";
    EndCapture(&bind);
    return true;
  }
  if (box_ != Box::kNone || !pointer_known_) {
    return false;
  }
  const int step = notches > 0.0f ? 1 : -1;
  const Hit hit = HitAt(pointer_x_, pointer_y_);
  const bool on_setting = hit.kind == HitKind::kSettingValue || hit.kind == HitKind::kSettingLeft ||
                          hit.kind == HitKind::kSettingRight;
  const bool on_row_value = hit.kind == HitKind::kRowValue || hit.kind == HitKind::kRowLeft ||
                            hit.kind == HitKind::kRowRight;
  // Over the focused row's value it changes the value, elsewhere it scrolls.
  if (on_setting && in_settings_ && hit.index == setting_ && !pages_[tab_].rows[setting_].is_key) {
    Change(step, false);
    return true;
  }
  if (on_row_value && !in_settings_ && hit.index == row_) {
    Change(step, false);
    return true;
  }
  auto scroll = [&](int& at, int shown, size_t count) {
    const int to = std::clamp(at - step, 0, std::max(0, int(count) - shown));
    return std::exchange(at, to) != to;
  };
  if (layout_.settings && layout_.panel.Contains(pointer_x_, pointer_y_)) {
    return scroll(list_scroll_, list_shown_, layout_.settings_rows.size());
  }
  if (layout_.column.Contains(pointer_x_, pointer_y_)) {
    return scroll(rows_scroll_, rows_shown_, rows_.size());
  }
  return false;
}

// ---------------------------------------------------------------------------------------------
// Texts.

std::string State::button_text(int button) const {
  if (box_ == Box::kApply) {
    return Cased(button == 0 ? texts_.apply_yes : texts_.discard);
  }
  return Cased(button == 0 ? texts_.no : texts_.yes);
}

std::string State::box_title() const {
  if (box_ == Box::kApply) {
    return Cased(texts_.apply_title);
  }
  return row_ < rows_.size() ? Cased(rows_[row_].label) : std::string();
}

std::string State::box_text() const {
  if (box_ != Box::kApply) {
    return row_ < rows_.size() ? rows_[row_].confirm : std::string();
  }
  std::string names;
  for (const Page& page : pages_) {
    for (const auto& row : page.rows) {
      if (row.restart && Changed(row)) {
        names += (names.empty() ? "" : ", ") + row.label;
      }
    }
  }
  return names.empty() ? texts_.apply_text : texts_.apply_restart_text + " " + names + ".";
}

std::string State::setting_help() const {
  if (tab_ >= pages_.size() || setting_ >= pages_[tab_].rows.size()) {
    return {};
  }
  const auto& row = pages_[tab_].rows[setting_];
  if (!row.grey.empty()) {
    return row.grey;
  }
  std::string help = row.help;
  if (row.restart) {
    help += (help.empty() ? "" : " ") + texts_.restart_help;
  }
  return help;
}

std::vector<Prompt> State::Prompts() const {
  if (phase_ == Phase::kChosen) {
    return {};
  }
  const bool keyboard = device_ == PromptDevice::kKeyboard;
  if (capturing_) {
    std::vector<Prompt> prompts = {{PromptButton::kBack, texts_.cancel}};
    if (keyboard) {
      prompts.push_back({PromptButton::kClear, texts_.clear});
    }
    return prompts;
  }
  if (box_ != Box::kNone) {
    return {{PromptButton::kAccept, texts_.select}, {PromptButton::kBack, texts_.back}};
  }
  if (in_settings_) {
    std::vector<Prompt> prompts;
    const bool key = tab_ < pages_.size() && setting_ < pages_[tab_].rows.size() &&
                     pages_[tab_].rows[setting_].is_key;
    prompts.push_back({key ? PromptButton::kAccept : PromptButton::kChange, texts_.change});
    if (pages_.size() > 1) {
      prompts.push_back({PromptButton::kPage, texts_.page});
    }
    if (settings_->HasDefaults()) {
      prompts.push_back({PromptButton::kDefaults, texts_.defaults});
    }
    if (settings_->HasPendingChanges()) {
      prompts.push_back({PromptButton::kApply, texts_.apply});
    }
    prompts.push_back({PromptButton::kBack, texts_.back});
    return prompts;
  }
  const bool value = row_ < rows_.size() && !rows_[row_].choices.empty();
  return {{value ? PromptButton::kChange : PromptButton::kAccept,
           value ? texts_.change : texts_.select},
          {PromptButton::kBack, texts_.resume}};
}

// ---------------------------------------------------------------------------------------------
// Where everything is.

RowBox State::MakeRow(const Rect& box, float padding, bool value, float value_part) const {
  const float s = layout_.scale;
  RowBox row;
  row.box = box;
  row.visible = true;
  row.label = {Round(box.x0 + padding), box.y0, Round(box.x1 - padding), box.y1};
  row.has_value = value;
  if (value) {
    const float arrow = Round(38.0f * s);
    const float start = Round(box.x1 - box.width() * value_part);
    row.label.x1 = start - Round(10.0f * s);
    const float end = Round(box.x1 - std::min(padding, 12.0f * s));
    row.left = {start, box.y0, start + arrow, box.y1};
    row.right = {end - arrow, box.y0, end, box.y1};
    row.value = {row.left.x1, box.y0, row.right.x0, box.y1};
  }
  return row;
}

namespace {

// Which rows show: `room` pixels, rows `step` apart. Keeps `focus` in view when `reveal`.
int PlaceRows(int count, float room, float step, float gap, int focus, bool reveal, int& scroll) {
  const int fit = std::max(1, int((room + gap) / step + 0.01f));
  const int shown = std::min(count, fit);
  if (reveal) {
    scroll = std::clamp(scroll, focus - shown + 1, std::max(focus, 0));
  }
  scroll = std::clamp(scroll, 0, std::max(0, count - shown));
  return shown;
}

void PlaceThumb(const Rect& track, int first, int shown, int count, float least, Rect& thumb) {
  const float height = std::max(least, track.height() * float(shown) / float(count));
  const float top =
      track.y0 + (track.height() - height) * float(first) / float(std::max(1, count - shown));
  thumb = {track.x0, Round(top), track.x1, Round(top + height)};
}

}  // namespace

void State::UpdateLayout(float width, float height, const TextMeasure& measure) {
  layout_ = {};
  layout_current_ = true;
  Layout& l = layout_;
  const auto& d = style_.layout;
  l.scale = ScaleFor(width, height);
  const float s = l.scale;
  l.window = {0.0f, 0.0f, width, height};
  const float content = std::min(width, height * 16.0f / 9.0f);
  l.content = Rounded((width - content) * 0.5f, 0.0f, (width + content) * 0.5f, height);
  // Narrow windows give up margins and gaps before text.
  const float units = content / s;
  const float margin = std::min(d.margin, units * 0.05f);
  const float column = std::min(d.column_width, units * 0.37f);
  const float left = l.content.x0 + margin * s, right = l.content.x1 - margin * s;
  const float bottom = height - d.footer_bottom * s;
  l.footer = Rounded(left, bottom - d.footer_height * s, right, bottom);
  l.title = Rounded(left, d.title_top * s, right, (d.title_top + d.title_height) * s);
  l.column = Rounded(left, d.rows_top * s, left + column * s, l.footer.y0 - 24.0f * s);
  if (d.title_in_column) {
    l.title.x1 = l.column.x1;
  }
  const float panel_x = l.column.x1 + std::min(d.panel_gap, units * 0.035f) * s;
  const float panel_end = right - std::min(d.panel_right, units * 0.035f) * s;
  l.panel = Rounded(panel_x, d.panel_top * s, std::min(panel_end, panel_x + d.panel_width * s),
                    l.footer.y0 - 24.0f * s);
  l.settings = shows_settings() && !pages_.empty();
  if (d.title_in_panel) {
    l.title.x0 = Round(l.panel.x0 + d.panel_padding * s);
    l.title.x1 = Round(l.panel.x1 - d.panel_padding * s);
  }
  l.title_text =
      FitLine(measure, Cased(texts_.title), style_.title.size * s, l.title.width() - d.title_x * s);
  LayoutRows(measure);
  if (l.settings) {
    LayoutSettings(measure);
  } else {
    LayoutHelp(measure);
  }
  if (box_ != Box::kNone) {
    LayoutBox(measure);
  }
  LayoutFooter(measure);
}

void State::FitRow(const TextMeasure& measure, RowBox& row, std::string_view label,
                   float label_size, std::string_view value, float value_size,
                   std::string_view tag) const {
  const float s = layout_.scale;
  row.label_text = FitLine(measure, Cased(label), label_size, row.label.width());
  if (row.has_value) {
    row.value_text =
        FitLine(measure, Cased(value), value_size, row.value.width() - 8.0f * s, 0.75f);
  }
  if (tag.empty()) {
    return;
  }
  // The label may get a little smaller for the tag, not more.
  FittedLine fitted;
  fitted.text = Cased(tag);
  fitted.size = style_.restart.size * s;
  fitted.width = measure.Width(fitted.text, fitted.size, Face::kText);
  const float room = row.label.width() - fitted.width - 18.0f * s;
  if (room < row.label_text.width) {
    const FittedLine smaller = FitLine(measure, Cased(label), label_size, std::max(room, 1.0f));
    if (smaller.size < label_size * 0.88f || smaller.text != row.label_text.text) {
      return;
    }
    row.label_text = smaller;
  }
  row.tag_text = fitted;
}

void State::LayoutRows(const TextMeasure& measure) {
  Layout& l = layout_;
  const auto& d = style_.layout;
  const float s = l.scale;
  const float step = (d.row_height + d.row_gap) * s;
  const int count = int(rows_.size());
  rows_shown_ = PlaceRows(count, l.column.height(), step, d.row_gap * s, int(row_), reveal_row_,
                          rows_scroll_);
  reveal_row_ = false;
  l.column.y1 = Round(l.column.y0 + float(rows_shown_) * step - d.row_gap * s);
  l.rows.resize(rows_.size());
  for (int i = 0; i < count; ++i) {
    const int at = i - rows_scroll_;
    if (at < 0 || at >= rows_shown_) {
      continue;
    }
    const float y = l.column.y0 + float(at) * step;
    Rect box = Rounded(l.column.x0, y, l.column.x1, y + d.row_height * s);
    if (i == int(row_)) {
      box.x0 += Round(d.focused_shift * s);
      box.x1 += Round(d.focused_shift * s);
    }
    const PauseMenuRow& row = rows_[size_t(i)];
    RowBox& placed = l.rows[size_t(i)];
    placed = MakeRow(box, d.row_padding * s, !row.choices.empty(), 0.46f);
    const bool focused = i == int(row_);
    FitRow(measure, placed, row.label, (focused ? style_.row_focused : style_.row).size * s,
           row.choices.empty() ? std::string() : row.choices[size_t(row.index)],
           (focused ? style_.value_focused : style_.value).size * s, {});
  }
  if (rows_shown_ < count) {
    const float x = l.column.x0 - 18.0f * s;
    l.rows_track = Rounded(x, l.column.y0, x + style_.scroll_width * s, l.column.y1);
    PlaceThumb(l.rows_track, rows_scroll_, rows_shown_, count, 28.0f * s, l.rows_thumb);
  }
}

void State::LayoutHelp(const TextMeasure& measure) {
  Layout& l = layout_;
  const auto& d = style_.layout;
  const float s = l.scale;
  if (row_ >= rows_.size() || rows_[row_].help.empty()) {
    if (!d.title_in_panel) {
      l.panel = {};
    }
    return;
  }
  const float padding = d.panel_padding * s;
  const float title = style_.panel_title.size * s, text = style_.help.size * s;
  const float x0 = l.panel.x0 + padding, x1 = l.panel.x1 - padding;
  l.help_title = Rounded(x0, l.panel.y0 + padding, x1, l.panel.y0 + padding + title);
  l.help_title_text = FitLine(measure, Cased(rows_[row_].label), title, x1 - x0);
  const float top = l.help_title.y1 + 36.0f * s;
  const std::string help = overlay_text::Upper(rows_[row_].help, style_.uppercase_help);
  l.help_text = FitText(measure, help, text, x1 - x0, l.panel.y1 - padding - top);
  l.help = Rounded(x0, top, x1, top + l.help_text.height);
  // Room for two lines, so the panel doesn't jump from row to row.
  if (!d.title_in_panel) {
    l.panel.y1 = Round(std::max(l.help.y1, top + text * (1.0f + kLineStep)) + padding);
  }
}

void State::LayoutSettings(const TextMeasure& measure) {
  Layout& l = layout_;
  const auto& d = style_.layout;
  const float s = l.scale;
  const float padding = d.panel_padding * s;
  const float x0 = l.panel.x0 + padding, x1 = l.panel.x1 - padding;
  l.tabs_bar = Rounded(x0, l.panel.y0 + padding * 0.75f, x1,
                       l.panel.y0 + padding * 0.75f + d.tab_height * s);
  // Tabs as wide as their text; squeezed together when that is too wide.
  const float size = style_.tab.size * s, gap = d.tab_gap * s, around = 22.0f * s;
  std::vector<float> widths;
  float text_total = 0.0f;
  for (const Page& page : pages_) {
    widths.push_back(measure.Width(Cased(page.title), size, Face::kText));
    text_total += widths.back();
  }
  const float count = float(pages_.size());
  const float room = l.tabs_bar.width() - gap * (count - 1.0f);
  const float pad = std::clamp((room - text_total) / (2.0f * count), 8.0f * s, around);
  const float shrink = std::min(1.0f, (room - 2.0f * pad * count) / std::max(1.0f, text_total));
  float x = l.tabs_bar.x0;
  for (size_t i = 0; i < pages_.size(); ++i) {
    const float w = widths[i] * shrink;
    l.tabs.push_back(Rounded(x, l.tabs_bar.y0, x + w + 2.0f * pad, l.tabs_bar.y1));
    // The measured width is the text's own: leave a hair for rounding.
    l.tab_texts.push_back(FitLine(measure, Cased(pages_[i].title), size, w + 1.0f, 0.6f));
    x += w + 2.0f * pad + gap;
  }

  l.settings_help = Rounded(x0, l.panel.y1 - padding * 0.75f - d.help_height * s, x1,
                            l.panel.y1 - padding * 0.75f);
  const std::string help = overlay_text::Upper(setting_help(), style_.uppercase_help);
  const float inside = d.setting_padding * s;
  l.help = {l.settings_help.x0 + inside, l.settings_help.y0 + 12.0f * s,
            l.settings_help.x1 - inside, l.settings_help.y1 - 12.0f * s};
  l.help_text =
      FitText(measure, help, style_.help.size * s * 0.9f, l.help.width(), l.help.height());
  // In the middle of its box, whether it takes one line or three.
  l.help.y0 = Round(l.help.middle_y() - l.help_text.height * 0.5f);
  l.help.y1 = l.help.y0 + l.help_text.height;

  const Rect list = Rounded(x0, l.tabs_bar.y1 + 16.0f * s, x1, l.settings_help.y0 - 14.0f * s);
  const auto& rows = pages_[tab_].rows;
  const float step = (d.setting_height + d.setting_gap) * s;
  list_shown_ = PlaceRows(int(rows.size()), list.height(), step, d.setting_gap * s, int(setting_),
                          reveal_setting_, list_scroll_);
  reveal_setting_ = false;
  const bool scrolls = list_shown_ < int(rows.size());
  const float row_x1 = scrolls ? list.x1 - (style_.scroll_width + 12.0f) * s : list.x1;
  l.settings_rows.resize(rows.size());
  for (int i = 0; i < int(rows.size()); ++i) {
    const int at = i - list_scroll_;
    if (at < 0 || at >= list_shown_) {
      continue;
    }
    const float y = list.y0 + float(at) * step;
    RowBox& placed = l.settings_rows[size_t(i)];
    placed = MakeRow(Rounded(list.x0, y, row_x1, y + d.setting_height * s), d.setting_padding * s,
                     true, d.value_part);
    const PauseMenuSettings::Row& row = rows[size_t(i)];
    const bool focused = in_settings_ && i == int(setting_);
    std::string value = row.choices[size_t(row.index)];
    if (focused && capturing_) {
      value = texts_.press_key;
    } else if (row.is_key && value.empty()) {
      value = texts_.no_key;
    }
    FitRow(measure, placed, row.label, (focused ? style_.setting_focused : style_.setting).size * s,
           value, (focused ? style_.value_focused : style_.value).size * s,
           row.restart ? std::string_view(texts_.restart_needed) : std::string_view());
  }
  if (scrolls) {
    l.list_track = Rounded(list.x1 - style_.scroll_width * s, list.y0, list.x1,
                           list.y0 + float(list_shown_) * step - d.setting_gap * s);
    PlaceThumb(l.list_track, list_scroll_, list_shown_, int(rows.size()), 28.0f * s, l.list_thumb);
  }
}

void State::LayoutBox(const TextMeasure& measure) {
  Layout& l = layout_;
  const auto& d = style_.layout;
  const float s = l.scale;
  l.box_up = true;
  const float width = std::min(d.box_width * s, l.content.width() * 0.8f);
  const float padding = d.box_padding * s;
  const float inside = width - 2.0f * padding;
  const float title = style_.box_title.size * s;
  l.box_title_text = FitLine(measure, box_title(), title, inside);
  const std::string text = overlay_text::Upper(box_text(), style_.uppercase_help);
  l.box_text = FitText(measure, text, style_.box_text.size * s, inside, 240.0f * s);
  const float between = 30.0f * s, over_buttons = 40.0f * s;
  const float height =
      padding + title + between + l.box_text.height + over_buttons + d.button_height * s + padding;
  const float x0 = l.content.middle_x() - width * 0.5f;
  const float y0 = l.window.middle_y() - height * 0.52f;
  l.box = Rounded(x0, y0, x0 + width, y0 + height);
  l.box_title = Rounded(x0 + padding, y0 + padding, x0 + width - padding, y0 + padding + title);
  const float text_y = l.box_title.y1 + between;
  l.box_text_area = Rounded(l.box_title.x0, text_y, l.box_title.x1, text_y + l.box_text.height);
  const float gap = 20.0f * s;
  const float button = std::min(d.button_width * s, (inside - gap) * 0.5f);
  const float button_y = l.box.y1 - padding - d.button_height * s;
  const float first = l.content.middle_x() - button - gap * 0.5f;
  for (int i = 0; i < 2; ++i) {
    const float x = first + float(i) * (button + gap);
    l.buttons[size_t(i)] = Rounded(x, button_y, x + button, button_y + d.button_height * s);
  }
}

void State::LayoutFooter(const TextMeasure& measure) {
  Layout& l = layout_;
  const float s = l.scale;
  std::vector<Prompt> prompts = Prompts();
  const float room = l.footer.width();
  // Everything smaller together when the prompts are wider than the footer.
  float k = 1.0f;
  for (int pass = 0; pass < 3; ++pass) {
    const float size = style_.footer.size * s * k;
    const float glyph = size * 1.95f, gap = size * 0.55f, between = size * 2.1f;
    l.prompts.clear();
    float x = 0.0f;
    for (const Prompt& prompt : prompts) {
      Layout::PromptBox box;
      box.prompt = prompt;
      box.prompt.text = Cased(prompt.text);
      box.glyphs = PromptGlyphs(device_, prompt.button, nintendo_by_label_);
      const float start = x;
      for (const PromptGlyph& g : box.glyphs) {
        float w = glyph;
        if (!g.text.empty() && g.shape != PromptGlyph::Shape::kDisc) {
          w = std::max(w, measure.Width(g.text, size * 0.78f, Face::kPrompt) + size * 1.1f);
        }
        const float middle = l.footer.middle_y();
        box.glyph_boxes.push_back(Rounded(x, middle - glyph * 0.5f, x + w, middle + glyph * 0.5f));
        x += w + size * 0.3f;
      }
      x += gap - size * 0.3f;
      box.text_x = x;
      x += measure.Width(box.prompt.text, size, Face::kText);
      box.box = {start - gap * 0.5f, l.footer.y0, x + gap * 0.5f, l.footer.y1};
      l.prompts.push_back(std::move(box));
      x += between;
    }
    l.footer_text_size = size;
    const float total = x - between;
    if (prompts.empty() || total <= room) {
      float shift = l.footer.x0;
      if (style_.layout.footer_align == Align::kRight) {
        shift = l.footer.x1 - total;
      } else if (style_.layout.footer_align == Align::kCenter) {
        shift = l.footer.middle_x() - total * 0.5f;
      }
      shift = Round(shift);
      for (auto& box : l.prompts) {
        box.box.x0 += shift;
        box.box.x1 += shift;
        box.text_x += shift;
        for (Rect& r : box.glyph_boxes) {
          r.x0 += shift;
          r.x1 += shift;
        }
      }
      return;
    }
    k *= room / total * 0.98f;
  }
}

}  // namespace rex::ui::pause_menu

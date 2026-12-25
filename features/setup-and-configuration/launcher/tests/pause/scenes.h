// The menus the five games would show, and settings that behave like the SDK's (SettingsModel).
#pragma once

#include <string>
#include <vector>

#include <rex/ui/overlay/pause_menu.h>

struct Game {
  std::string id;     // the style header's name
  std::string title;  // PauseMenuTexts::title
  rex::ui::PauseMenuStyle style;
  std::vector<rex::ui::PauseMenuRow> rows;
};
// With `game_styles` headers the five games in their styles, else one in the plain style.
std::vector<Game> Games();
// The same menu with texts longer than any game's, and more rows than fit.
std::vector<rex::ui::PauseMenuRow> LongRows();

class FakeSettings : public rex::ui::PauseMenuSettings {
 public:
  explicit FakeSettings(bool long_texts = false);
  std::vector<Row> Rows() override { return hold_ ? pending_ : applied_; }
  void Hold(bool hold) override {
    hold_ = hold;
    pending_ = applied_;
  }
  void Choose(std::string_view key, int index) override;
  void ChooseKey(std::string_view key, std::string_view bind) override;
  bool HasPendingChanges() override;
  void Apply() override {
    applied_ = pending_;
    ++applies;
  }
  void Revert() override {
    pending_ = applied_;
    ++reverts;
  }
  bool HasDefaults() override { return true; }
  void RestoreDefaults() override { pending_ = defaults_; }

  int applies = 0, reverts = 0;
  bool held() const { return hold_; }
  int IndexOf(std::string_view key) const;  // in use

 private:
  bool hold_ = false;
  std::vector<Row> applied_, pending_, defaults_;
};

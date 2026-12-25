/**
 * @file        ui/overlay/pause_menu_pending.h
 *
 * @brief       The pause menu's changes to a settings model until Apply. A model that holds changes
 *              itself (SettingsModel::HoldChanges) does it; for one that doesn't, the choices are
 *              kept here and made all at once.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#pragma once

#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace rex::ui::pause_menu {

template <typename Model>
class PendingModel {
 public:
  explicit PendingModel(Model* model) : model_(model) {}

  // The model's rows as the player has set them.
  auto Rows() const {
    auto rows = model_->Rows();
    for (auto& row : rows) {
      const auto it = choices_.find(row.key);
      if (it != choices_.end() && it->second < int(row.choices.size())) {
        row.index = it->second;
      }
    }
    return rows;
  }

  void Hold(bool hold) {
    choices_.clear();
    if constexpr (kHolds) {
      model_->HoldChanges(hold);
    }
  }

  void Choose(std::string_view key, int index) {
    if constexpr (kHolds) {
      model_->Choose(key, index);
    } else {
      for (const auto& row : model_->Rows()) {
        if (row.key == key && row.index == index) {
          choices_.erase(row.key);
          return;
        }
      }
      choices_[std::string(key)] = index;
    }
  }

  bool HasChanges() const {
    if constexpr (kHolds) {
      return model_->HasPendingChanges();
    } else {
      return !choices_.empty();
    }
  }

  void Apply() {
    if constexpr (kHolds) {
      if (model_->HasPendingChanges()) {
        model_->ApplyChanges();
      }
    } else if (!choices_.empty()) {
      // In the model's order: its lists depend on earlier rows (refresh rates on the display).
      for (const auto& row : model_->Rows()) {
        if (const auto it = choices_.find(row.key); it != choices_.end()) {
          model_->Choose(row.key, it->second);
        }
      }
      choices_.clear();
      model_->SaveAll();
    }
  }

  void Revert() {
    if constexpr (kHolds) {
      model_->RevertChanges();
    }
    choices_.clear();
  }

  void RestoreDefaults() {
    if constexpr (kHolds) {
      model_->RestoreDefaults();
    } else {
      for (const auto& row : model_->DefaultRows()) {
        Choose(row.key, row.index);
      }
    }
  }

 private:
  static constexpr bool kHolds = requires(Model& m) {
    m.HoldChanges(true);
    m.HasPendingChanges();
    m.ApplyChanges();
    m.RevertChanges();
  };

  Model* model_;
  std::map<std::string, int> choices_;  // key: index, until Apply; unused if the model holds them
};

}  // namespace rex::ui::pause_menu

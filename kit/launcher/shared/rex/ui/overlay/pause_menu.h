/**
 * @file        rex/ui/overlay/pause_menu.h
 *
 * @brief       A pause menu drawn by the port over the game's last frame, in the game's own style:
 *              the game's rows, the PC settings opened in place, questions, prompts for the device
 *              in hand. Mouse, keyboard and controller.
 *
 * The game stays in its own pause state underneath, with its pause screen's drawing hidden by the
 * game's hooks. In the app (UI thread, once the window and the drawer exist):
 *
 * @code
 * rex::ui::PauseMenuConfig config;
 * config.style = mygame::MakePauseMenuStyle();  // pause_menu_style.h
 * config.settings = rex::ui::MakePauseMenuSettings(settings_model, extras);
 * ConnectPauseMenu(config);                     // ReXApp: controllers, blocking the game's input
 * pause_menu_ = std::make_unique<rex::ui::PauseMenu>(imgui_drawer(), window(), std::move(config));
 * @endcode
 *
 * In the game's hooks (its guest thread):
 *
 * @code
 * pause_menu->Open(rows);    // the game has just paused; the Resume row's action unpauses it
 * pause_menu->RunActions();  // every frame, paused or not: runs what the player chose
 * @endcode
 *
 * Threads: Open, Close, IsOpen, HidesGameMenu and Prepare from any thread. The rows' actions,
 * `changed` and `closed` run only inside RunActions, on the thread that calls it, never on the UI
 * thread. Settings are read and applied on the UI thread.
 *
 * While closed the menu has no dialog, no input listener and no thread, and asks for no repaints.
 * While open it repaints for input, its 120 ms animation and the game's own frames only.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <rex/ui/overlay/pause_menu_style.h>

namespace rex::ui {

class ImGuiDrawer;
class SettingsModel;
class Window;

// One row of the menu's left column. Leave out what the game wouldn't offer now.
struct PauseMenuRow {
  // The rows are shown in this order whatever order they come in; kGame rows keep theirs.
  enum class Place : uint8_t {
    kResume,    // also what Esc, B and START do
    kGame,      // the game's own rows
    kSettings,  // opens the PC settings in place (left out without PauseMenuConfig::settings)
    kLeave,     // the game's "leave to menu"
    kQuit,      // quit to desktop
  };
  std::string id;
  std::string label;
  std::string help;  // shown on the right while the row has the focus
  Place place = Place::kGame;
  // A question asked first ("Restart the race?"); the focus starts on No. Empty = no question.
  std::string confirm;
  // The menu stays on screen after the row was chosen, taking no more input, until Close(): for
  // quit to desktop, and rows whose next screen takes a moment.
  bool stay_open = false;
  // The menu opens on this row instead of the first: the one it was left on, when it comes back
  // after a page of the game's own.
  bool focus = false;
  // A row with a value of the game's own (camera, subtitles): left and right step through
  // `choices`.
  std::vector<std::string> choices;
  int index = 0;
  // Run by RunActions(): when the row is chosen (at once, while the menu fades out) and when its
  // value changes.
  std::function<void()> action;
  std::function<void(int index)> changed;
};

// The PC settings page's contents. MakePauseMenuSettings gives the usual one; a game with settings
// code of its own can implement this instead. Everything is called on the UI thread.
class PauseMenuSettings {
 public:
  struct Row {
    std::string key;   // stable id
    std::string page;  // the tab it is on; tabs come in the order their first rows do
    std::string label;
    std::string help;
    bool restart = false;  // takes effect the next time the game starts
    std::vector<std::string> choices;
    int index = 0;
    // A key binding: choosing it waits for a key or mouse button; `choices` holds the one text
    // shown.
    bool is_key = false;
    // Why the row can't be used now (another setting has taken it over): drawn dark, left and right
    // do nothing, and this is its help. Empty = it can be used.
    std::string grey;
    // Not saved yet, for a menu in a window of its own (State::AsWindow), whose Rows() know it.
    bool changed = false;
  };
  virtual ~PauseMenuSettings() = default;

  virtual std::vector<Row> Rows() = 0;
  // From Hold(true) to Hold(false) changes only show in Rows(), until Apply().
  virtual void Hold(bool hold) = 0;
  virtual void Choose(std::string_view key, int index) = 0;
  // A captured key by its bind name ("E", "LMB", "WheelUp"), "" to clear it.
  virtual void ChooseKey(std::string_view key, std::string_view bind) {
    (void)key;
    (void)bind;
  }
  virtual bool HasPendingChanges() = 0;
  virtual void Apply() = 0;
  virtual void Revert() = 0;
  // Every choice to its default (still pending until Apply); the prompt shows if HasDefaults().
  virtual bool HasDefaults() { return false; }
  virtual void RestoreDefaults() {}
};

// Settings of the port itself, beside the SDK's.
struct PauseMenuExtras {
  // One cvar as a row: `values` are what is written, `choices` what the player reads.
  struct CvarRow {
    std::string cvar;
    std::string page;  // "Display", "Graphics" ... or a page of its own
    std::string label;
    std::string help;
    std::vector<std::string> choices;
    std::vector<std::string> values;
    bool restart = false;
  };
  std::vector<CvarRow> rows;
  // The game's keys page: the actions in the order players read them, and their keybind_* cvars.
  struct KeyRow {
    std::string action;  // "Fire"
    std::string cvar;    // "keybind_right_trigger"
  };
  std::vector<KeyRow> keys;
  std::string keys_page = "Keys";
  std::string keys_help = "Choose it, then press the new key or mouse button. Delete clears it.";
  // SettingsModel keys this game leaves out ("frame_rate").
  std::vector<std::string> hide;
  // The player's settings file, where these rows are saved (the model saves its own).
  std::filesystem::path settings_path;
  // The settings file the port ships with: what Defaults puts these rows and keys back to. Without
  // it, or for what it doesn't name, the cvars' built-in defaults.
  std::filesystem::path defaults_path;
};

// The SDK's settings (SettingsModel, which must outlive the menu) and the port's own rows.
std::unique_ptr<PauseMenuSettings> MakePauseMenuSettings(SettingsModel* model,
                                                         PauseMenuExtras extras = {});

// Every text the menu brings itself, for translation.
struct PauseMenuTexts {
  std::string title = "Paused";
  std::string yes = "Yes";
  std::string no = "No";
  std::string apply_title = "Apply changes?";
  std::string apply_text = "Your new settings are not in use yet.";
  std::string apply_restart_text = "These take effect the next time the game starts:";
  std::string apply = "Apply";      // the prompt that asks the question at any time
  std::string apply_yes = "Apply";  // the question's answer
  std::string discard = "Discard";
  std::string restart_needed = "Restart needed";
  std::string restart_help = "Takes effect the next time the game starts.";
  std::string press_key = "Press a key...";
  std::string no_key = "None";
  // Prompts.
  std::string select = "Select";
  std::string back = "Back";
  std::string resume = "Resume";
  std::string change = "Change";
  std::string page = "Page";
  std::string defaults = "Defaults";
  std::string cancel = "Cancel";
  std::string clear = "Clear";
};

// A controller's state as XInput gives it (X_INPUT_GAMEPAD's bits and axes, y up).
struct PauseMenuPad {
  uint16_t buttons = 0;
  int16_t left_x = 0;
  int16_t left_y = 0;
};

struct PauseMenuConfig {
  PauseMenuStyle style;
  PauseMenuTexts texts;
  std::unique_ptr<PauseMenuSettings> settings;  // none = no PC Settings row
  // The controllers' state, all merged, whether or not the game gets input. UI thread. False if
  // none is connected.
  std::function<bool(PauseMenuPad& pad)> poll_gamepad;
  // Keeps controller and keyboard from the game while the menu is open. UI thread. The input system
  // then keeps buttons still held at the end from the game itself.
  std::function<void(bool block)> block_game_input;
  // True while one of the SDK's own windows is over the menu (the quit question): the menu then
  // takes no input. UI thread.
  std::function<bool()> covered;
  // The menu has faded out, whichever way it closed: after the chosen row's action, which runs at
  // once. For cleaning up; the Resume row's action is what lets the game go on. Runs in
  // RunActions().
  std::function<void()> closed;
  // True = no fade or slide (the game's own "reduce motion"). Asked at each opening, UI thread.
  std::function<bool()> no_motion;
  // Among the window's input listeners: over the game's input (0), under the SDK's own dialogs
  // (64).
  size_t input_z_order = 32;
};

class PauseMenu {
 public:
  // UI thread, as the destructor.
  PauseMenu(ImGuiDrawer* drawer, Window* window, PauseMenuConfig config);
  ~PauseMenu();
  PauseMenu(const PauseMenu&) = delete;
  PauseMenu& operator=(const PauseMenu&) = delete;

  // Shows the menu with these rows, the focus on the first or the one marked `focus`. While it is open: new rows, the focus
  // stays on the same id.
  void Open(std::vector<PauseMenuRow> rows);
  // Fades it out, as if the game had resumed; pending settings are dropped.
  void Close();
  // From Open() until the player closes it or Close(): the game has to stay paused.
  bool IsOpen() const;
  // From Open() until it has faded out: the game's own pause screen must not be drawn.
  bool HidesGameMenu() const;
  // Runs what the player chose since the last call, on this thread. Nearly free with nothing to do.
  void RunActions();
  // Reads the game's font now, on a thread of its own, instead of at the first opening. Call it
  // once the game's files are there (optional: the first opening waits up to 250 ms for the font).
  void Prepare();

 private:
  class Impl;
  std::shared_ptr<Impl> impl_;
};

}  // namespace rex::ui

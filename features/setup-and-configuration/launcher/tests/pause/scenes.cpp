#include "scenes.h"

#include <utility>

#include "overlay/overlay.h"
#include "overlay/style.h"

using rex::ui::PauseMenuRow;
using Place = PauseMenuRow::Place;

namespace {

PauseMenuRow Row(Place place, std::string label, std::string help, std::string confirm = {}) {
  PauseMenuRow row;
  row.id = label;
  row.label = std::move(label);
  row.help = std::move(help);
  row.place = place;
  row.confirm = std::move(confirm);
  return row;
}
PauseMenuRow Choice(std::string label, std::string help, std::vector<std::string> choices,
                    int index) {
  PauseMenuRow row = Row(Place::kGame, std::move(label), std::move(help));
  row.choices = std::move(choices);
  row.index = index;
  return row;
}
const char* kSettingsHelp = "Display, graphics, performance, sound and controls of the PC version.";
PauseMenuRow Quit(std::string label = "Quit to Desktop") {
  PauseMenuRow row = Row(Place::kQuit, std::move(label), "Closes the game.",
                         "Progress since the last save is lost.");
  row.stay_open = true;
  return row;
}

}  // namespace

std::vector<Game> Games() {
  std::vector<Game> games;
  games.push_back({"twisted_metal", "Paused", tmx::ui::make_pause_style(), {Row(Place::kResume, "Resume", "Back to the game."), Row(Place::kSettings, "PC Settings", "Display, graphics, sound and controls of the PC version."), Quit()}});
  games.push_back({"twisted_metal_long", "Paused", tmx::ui::make_pause_style(), LongRows()});
  return games;
}

std::vector<PauseMenuRow> LongRows() {
  std::vector<PauseMenuRow> rows = {
      Row(Place::kResume, "Zum Spiel zurückkehren und weiterspielen", "Zurück ins Spiel."),
      Choice("Kameraperspektive während des Ballwechsels",
             "Bestimmt, von wo aus der Ballwechsel gezeigt wird, und ob die Kamera dem Spieler "
             "über den ganzen Platz folgt.",
             {"Standardperspektive", "Fernsehübertragung wie im Stadion", "Nah"}, 1),
      Row(Place::kSettings, "PC-Einstellungen und Tastenbelegung", kSettingsHelp),
      Row(Place::kLeave, "Mission abbrechen und zum Hauptmenü",
          "Beendet die laufende Mission und kehrt zum Hauptmenü zurück. Der Fortschritt seit dem "
          "letzten Speicherpunkt geht verloren, die Statistik der Mission wird nicht gewertet und "
          "gesammelte Gegenstände müssen noch einmal gesucht werden.",
          "Der Fortschritt seit dem letzten Speicherpunkt geht verloren, die Statistik der Mission "
          "wird nicht gewertet und gesammelte Gegenstände müssen noch einmal gesucht werden. "
          "Wirklich abbrechen und zum Hauptmenü zurückkehren?"),
      Quit("Spiel beenden und zurück zum Desktop")};
  for (int i = 1; i <= 9; ++i) {
    rows.push_back(Row(Place::kGame, "Weitere Zeile des Spiels Nummer " + std::to_string(i),
                       "Eine Zeile mehr, damit die Liste scrollt."));
  }
  return rows;
}

FakeSettings::FakeSettings(bool long_texts) {
  auto add = [&](const char* page, const char* label, const char* help, bool restart,
                 std::vector<std::string> choices, int index) {
    Row row;
    row.key = label;
    row.page = page;
    row.label = label;
    row.help = help;
    row.restart = restart;
    row.choices = std::move(choices);
    row.index = index;
    applied_.push_back(std::move(row));
  };
  add("Display", "Screen mode",
      "Borderless covers the screen; exclusive also lets you pick the refresh rate.", false,
      {"Windowed", "Borderless", "Exclusive"}, 1);
  add("Display", "Display", "The monitor the game is shown on.", false,
      {"1: Monitor A", "2: Monitor B"}, 0);
  add("Display", "Refresh rate",
      "Exclusive fullscreen only; windowed and borderless use the desktop's rate.", false,
      {"Current (165 Hz)", "60 Hz", "120 Hz", "144 Hz", "165 Hz"}, 0);
  add("Display", "Vsync", "On: no tearing, slightly more latency.", false, {"Off", "On"}, 1);
  add("Display", "Aspect ratio", "Wider shapes show more of the scene; the menus stay 16:9.", false,
      {"16:9", "Auto", "16:10", "21:9", "32:9"}, 1);
  add("Display", "Performance overlay",
      "Basic: frame rate. Advanced: also frame time, CPU, GPU, memory, temperatures and power.",
      false, {"Off", "Basic", "Advanced"}, 0);
  add("Graphics", "Resolution",
      "The size everything is drawn at, menus too. 1280 x 720 as on the console; the smallest "
      "sizes "
      "are for weak GPUs.",
      true, {"640 x 360", "960 x 540", "1280 x 720", "1920 x 1080", "2560 x 1440", "3840 x 2160"},
      3);
  add("Graphics", "Anti-aliasing", "Smooths jagged edges; a little softer.", false,
      {"Off", "FXAA", "FXAA extreme"}, 1);
  add("Graphics", "Texture filtering",
      "Anisotropic filtering: sharper ground and walls at shallow angles.", false,
      {"Game default", "2x", "4x", "8x", "16x"}, 4);
  add("Graphics", "Upscaling",
      "How the picture is fitted to the screen: a plain stretch, AMD FSR 1 or AMD CAS.", false,
      {"Bilinear", "AMD FSR 1", "AMD CAS"}, 1);
  add("Graphics", "Sharpening", "With AMD FSR 1 or AMD CAS: 1 softest, 5 sharpest.", false,
      {"1", "2", "3", "4", "5"}, 2);
  add("Performance", "Frame rate",
      "Automatic: 60 as on the console, or the nearest rate above it that your 165 Hz display "
      "shows "
      "evenly. The game keeps its normal speed.",
      false, {"Automatic (83 FPS)", "Match display (165 FPS)", "60 FPS", "120 FPS"}, 0);
  add("Performance", "New shaders",
      "At once: built when first seen, a short hitch if it takes long. Background: no hitch, but "
      "the "
      "object can appear a moment late.",
      true, {"At once", "In background"}, 0);
  add("Audio", "Volume", "Everything the game plays.", false,
      {"Off", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%"}, 8);
  add("Audio", "Speakers",
      "Stereo: the game's 5.1 mix folded to two channels. Surround: its own 5.1 mix.", true,
      {"Stereo", "Surround 5.1"}, 0);
  add("Controller", "Vibration", "Rumble strength; 100% as on the console.", false,
      {"Off", "50%", "100%"}, 2);
  add("Controller", "Stick deadzone", "Ignores small stick movements: for worn sticks that drift.",
      false, {"Game default", "5%", "10%", "15%"}, 0);
  add("Controller", "Nintendo buttons",
      "Switch pads. By position: the bottom button confirms, as on an Xbox pad. By label: A "
      "confirms.",
      false, {"By position", "By label"}, 0);
  const std::pair<const char*, const char*> keys[] = {
      {"Forward", "W"},      {"Backward", "S"},      {"Left", "A"},
      {"Right", "D"},        {"Fire", "Left click"}, {"Aim", "Right click"},
      {"Reload", "R"},       {"Crouch", "C / Ctrl"}, {"Next weapon", "Wheel down"},
      {"Night vision", "N"}, {"Map", "Tab"},         {"Give order", ""}};
  for (const auto& [action, bind] : keys) {
    add("Keys", action, "Choose it, then press the new key or mouse button. Delete clears it.",
        false, {bind}, 0);
    applied_.back().is_key = true;
  }
  if (long_texts) {
    for (Row& row : applied_) {
      row.label += " (nur bei vollem Bildschirm und angeschlossenem Netzteil)";
      row.help += " " + row.help + " " + row.help;
      if (!row.is_key) {
        row.choices[size_t(row.index)] += ", empfohlen für diesen Bildschirm";
        row.restart = true;
      }
      row.page = row.page == "Display" ? "Bildschirmdarstellung" : row.page + "-Einstellungen";
    }
  }
  defaults_ = applied_;
  if (!long_texts) {
    applied_[6].index = 4;  // Resolution differs from its default
  }
  pending_ = applied_;
}

void FakeSettings::Choose(std::string_view key, int index) {
  for (Row& row : hold_ ? pending_ : applied_) {
    if (row.key == key) {
      row.index = index;
    }
  }
}
void FakeSettings::ChooseKey(std::string_view key, std::string_view bind) {
  for (Row& row : hold_ ? pending_ : applied_) {
    if (row.key == key) {
      row.choices = {std::string(bind)};
    }
  }
}
bool FakeSettings::HasPendingChanges() {
  for (size_t i = 0; i < applied_.size(); ++i) {
    if (applied_[i].index != pending_[i].index || applied_[i].choices != pending_[i].choices) {
      return true;
    }
  }
  return false;
}
int FakeSettings::IndexOf(std::string_view key) const {
  for (const Row& row : applied_) {
    if (row.key == key) {
      return row.index;
    }
  }
  return -1;
}

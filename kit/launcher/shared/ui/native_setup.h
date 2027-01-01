/**
 * @file        rex/ui/native_setup.h
 * @brief       A small native setup window for a recompiled game (Windows): asks for the player's disc
 *              images and an install folder, runs the game's install steps behind one progress bar,
 *              makes the shortcuts and ends with Play. No settings: those live in the game.
 *
 * The game supplies its name, the discs it asks for (with the recommended dump), a check per disc
 * (refuse another game or version before anything is copied) and its install steps. Helpers below do
 * the common work: extract a disc image, run a child program that writes a progress file, make an
 * .ico from an image of the game's own files, shortcuts, free space.
 *
 * Look: Windows 11 (Fluent) colours and type, following the system's light/dark setting and accent
 * colour; Mica behind the window where the system has it.
 *
 * Test switches (category "Setup"): setup_shortcut_folder (shortcuts go there instead of the desktop
 * and Start menu), setup_test_choices (fill the page and press Install), setup_test_snap_dir (save
 * each page as a PNG, drawn by the window itself), setup_test_theme (light / dark).
 */

#pragma once
// Taken from the rexglue SDK (BSD 3-Clause, see launcher/shared/LICENSE). Changed for our PC ports: see native_setup.cpp.

#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace rex::ui::setup {

// A disc the window asks for.
struct DiscSlot {
  std::string label;             // "Disc 1 (Play Disc)"
  std::string recommended;       // file name of the dump the port was made from
  uint64_t recommended_size = 0;  // its size in bytes (0 = not shown)
  std::string recommended_sha1;  // its SHA-1 (empty = not shown)
  bool optional = false;
  std::string missing_note;      // shown for an optional disc that isn't given
  // A "Folder..." button next to "Browse...": an extracted game folder instead of a disc image
  // (check_disc gets the folder; checked the same way).
  bool folder_ok = false;
  bool file_ok = true;           // a "Browse..." button for a file
  std::string filter_name = "Disc images (*.iso)", filter = "*.iso";
  std::string empty_note;        // while nothing is chosen
};

struct DiscCheck {
  bool ok = false;
  std::string message;
  // ok but worth a word (amber sign), e.g. "another dump than the recommended one: not tested".
  bool warn = false;
  // not there, and that is fine: the game is installed without it (Options::look). Said in a friendly line, no red sign.
  bool fine = false;
  // this line needs nothing: what it would bring is there already, or the game does without. Said as "not needed".
  bool spare = false;
  std::string more;  // what the player can do about it, in smaller words
};

// What a step sees while it runs (on the install thread).
class StepContext {
 public:
  virtual ~StepContext() = default;
  virtual void Progress(double fraction) = 0;  // 0..1 within the step
  virtual void Detail(std::string text) = 0;   // the small line under the bar
  virtual bool Cancelled() const = 0;
};

struct Step {
  std::string label;  // "Extracting Disc 1"
  double weight = 1;  // its share of the bar
  // Returns an empty string when done, else the message shown to the player.
  std::function<std::string(StepContext&)> run;
};

struct Choices {
  std::vector<std::filesystem::path> discs;  // one per slot; empty = not given
  std::vector<bool> without;                 // per slot: it goes on without this one (Options::settle says so)
  bool get_optional = true;                  // "Get what is missing" brings what is not needed too
  int get_only = -1;                         // "Get it" in one line: only what this slot needs
  std::filesystem::path install_dir;
  bool desktop_shortcut = true;
  bool start_menu_shortcut = true;
  bool extra = true;             // Options::extra_label's switch
  bool modern = true;            // Options::controls_label's switch
};

// What a look through one folder found: a line per slot (Options::look).
struct Answer {
  std::filesystem::path path;                 // what is used; empty = nothing right, check says why
  DiscCheck check;
  std::filesystem::path seen;                 // what check speaks about when path is empty
  std::vector<std::filesystem::path> others;  // as good as path: the player chooses
  bool outside = false;                       // not in the folder: a line that is right already stays
};
struct LookAnswer {
  std::vector<Answer> slots;
  std::string note;         // one more line under them
  bool stopped = false;     // by the player
  std::filesystem::path in;  // the folder that is shown as the place; empty = the one that was asked for
  std::vector<uint8_t> art;  // the game's picture (PNG), if there is one
};

// One thing that "Get what is missing" brings (Options::missing).
struct GetItem {
  std::string name, from;    // "RPCS3", "github.com/RPCS3, the page of its makers"
  uint64_t bytes = 0;
  bool optional = false;
  int slot = -1;             // the line that it is for: "Get it" stands there too
};

// The game's own look for the window in place of Windows' plain one: the parts as pictures, made by the program for every size. What is said, where it stands and what can be clicked stays the same.
struct Skin {
  enum Part { kGround, kButton, kButtonLit, kButtonDown, kMain, kMainLit, kMainDown, kMainOff, kTrack, kBar };
  // Blue in the lowest byte, colours multiplied by alpha, width * height of them. kGround is the whole window; top and bottom: the part of it, in units, on which the
  // contents stand. A button's picture is larger than the button by `reach` units on every side (a soft light round it).
  std::function<std::vector<uint32_t>(Part, int width, int height, float scale, float top, float bottom)> paint;
  float reach = 0.0f;
  float width = 600.0f, margin = 24.0f;      // of the window, and from its edge to the part with the contents
  float above = 18.0f, below = 12.0f;        // between the head and that part, and between it and the buttons
  std::vector<uint8_t> font;                 // a TrueType file for the title, headings and buttons; empty: Windows' own
  float font_size = 1.0f;                    // for letters that are smaller or larger than Windows' at the same size
  bool capitals = false;                     // these texts in capitals
  uint32_t text = 0, text2 = 0, off = 0, head = 0, head2 = 0, link = 0, line = 0, button = 0, main = 0, success = 0, caution = 0, error = 0;  // 0xRRGGBB; head: on the ground; button, main: the texts on them
};

struct Options {
  // Optional: the look as it is known now. Asked at the start and after every search: another pointer = another look (the player's copy brought pictures).
  std::function<std::shared_ptr<const Skin>()> skin;
  std::string game_name;     // "Forza Motorsport 3"
  std::string window_title;  // default: game_name + " Setup"
  std::string intro;         // one line under the name
  std::vector<DiscSlot> discs;  // one that is `hidden` is not shown and not asked for
  // Checks a disc the player picked (slot index, path).
  std::function<DiscCheck(size_t, const std::filesystem::path&)> check_disc;
  // Optional: the game's own picture from a disc that checked out (slot, path): PNG bytes, e.g. the
  // dashboard tile. Shown next to the game's name and used as the window's (title bar and taskbar)
  // icon. Nothing is shipped: until a disc is given the window has the program's own icon.
  std::function<std::vector<uint8_t>(size_t, const std::filesystem::path&)> disc_art;
  // Optional: the same picture known from the start (an installed copy's update window).
  std::vector<uint8_t> art;
  // Optional: ONE choice instead of one per slot. The page then begins with "choose the folder": look goes
  // through it (on a thread of its own; Detail = where it is, Progress = how many folders, Cancelled = stop)
  // and the page shows a line per slot with what was found, each of which can still be changed by hand.
  // It also gets what was chosen for a single line (slot, else -1), and what was dropped on the window. A file
  // means that file.
  std::function<LookAnswer(const std::filesystem::path&, int slot, StepContext&)> look;
  std::string look_note, look_filter_name, look_filter;  // look_note: shown while there is no game yet
  std::filesystem::path look_first;  // looked through as soon as the window is there
  // Optional: the order in which the lines are shown (slot numbers).
  std::vector<size_t> order;
  // Optional: the lines depend on each other (one brings what another is missing). Called after every change; may
  // change what each line says and Choices::without.
  std::function<void(Choices&, std::vector<DiscCheck>&, std::vector<bool>& shown)> settle;
  // Optional: "Get what is missing". missing: what would be brought for these choices, shown with its address and size;
  // empty = the card is not shown. get_steps: the steps that bring it, run only when the player presses the button.
  // got: they are done, put what came into the choices. The page then shows the lines anew.
  std::function<std::vector<GetItem>(const Choices&)> missing;
  std::function<std::vector<Step>(const Choices&)> get_steps;
  std::function<void(Choices&)> got;
  std::string get_note, get_busy = "Getting what is missing. It can be stopped and goes on from there.";
  std::vector<std::pair<std::string, std::string>> get_links;  // words and the page they open in the player's browser
  std::string install_label = "INSTALL";
  uint32_t accent[2] = {0, 0};  // the game's own colour (0xRRGGBB) for the light and the dark look; 0 = the one Windows has
  // Optional: another folder to install into when the drive of the first has too little room; empty = none.
  std::function<std::filesystem::path(const Choices&)> other_dir;
  // An update: the folder of the installed version. It stays there whatever the free space is: the saved games lie in it. Only the
  // player can choose another one; then these are said instead of intro, busy_text and install_label.
  std::filesystem::path installed_at;
  std::string beside_intro, beside_busy, beside_label = "INSTALL";
  // Optional: is there an installed version in this folder? It is asked for a folder that the player drops or chooses. Empty = no.
  std::function<std::filesystem::path(const std::filesystem::path&, bool below)> installation;
  // Optional: why the choices don't go together, though each is right by itself; empty = they do.
  std::function<std::string(const Choices&)> together;
  // Optional: once a disc is picked, other slots' discs found next to it (empty = none).
  std::function<std::filesystem::path(size_t, const std::filesystem::path&)> find_disc;
  std::filesystem::path default_install_dir;  // default: %LOCALAPPDATA%\Programs\<game_name>
  // One more switch above the shortcuts, shown while extra_shown says so (empty label = none).
  std::string extra_label;
  std::function<bool(const Choices&)> extra_shown;
  // The controls the game begins with, a switch of its own with a line under it for on and for off. Shown while controls_shown says so: not where settings exist already.
  std::string controls_label, controls_on, controls_off;
  std::function<bool(const Choices&)> controls_shown;
  // Bytes the install needs (shown and checked against the free space); 0 = unknown.
  std::function<uint64_t(const Choices&)> space_needed;
  // Optional: why nothing can be installed in this folder (a drive that is not there, a name that is too long); empty = it can. Shown under the folder.
  std::function<std::string(const std::filesystem::path&)> check_dir;
  // Optional: the same, for what depends on the other choices (not inside the player's copy of the game).
  std::function<std::string(const Choices&)> check_place;
  // The steps, made when the player presses Install.
  std::function<std::vector<Step>(const Choices&)> make_steps;
  std::string done_text;  // under "<game> is installed"
  std::string busy_text = "Installing. This takes a few minutes.";
  std::string nothing_changed = "Nothing on your discs was changed. You can try again.";
  // Update mode: no questions, the steps of `preset` run at once (a new port version, a new graphics
  // driver).
  bool run_at_once = false;
  // Done: close with kPlay at once (no Done page, no click), e.g. after a shader update at launch.
  bool play_when_done = false;
  // Install where the program is (preset.install_dir), with no folder choice and no shortcuts: a copy that
  // another program manages (RecompLauncher: RECOMPLAUNCHER set), which may not be copied elsewhere.
  bool in_place = false;
  Choices preset;
};

// kOther: the player has pointed at an installed version (Options::installation); chosen->install_dir is its folder. The caller
// shows the window again for that one.
enum class Outcome { kPlay, kClosed, kUnavailable, kOther };

// Shows the window and returns when it closes. *chosen gets the choices that were installed.
// kUnavailable on platforms without the window (the caller falls back to its own way).
Outcome Run(const Options& options, Choices* chosen);

// ---- Helpers for steps ----

// Copies the files of from (top level, plus the folders named in dirs; "*" = every folder) into to,
// skipping names in skip (case-insensitive; "*.ext" matches an extension). Files already there with
// the same size are kept (a stopped install resumes). Returns an error message or "".
std::string CopyFolder(const std::filesystem::path& from, const std::filesystem::path& to,
                       const std::vector<std::string>& dirs, const std::vector<std::string>& skip,
                       StepContext& ctx);

// Runs a program (no console window) and waits. Every 100 ms on_poll is called (read a progress
// file there). Cancel stops it. Returns an error message or "".
std::string RunProgram(const std::filesystem::path& exe, const std::vector<std::string>& args,
                       const std::filesystem::path& work_dir, StepContext& ctx,
                       const std::function<void()>& on_poll);

// A shortcut (.lnk). Returns an error message or "".
std::string MakeShortcut(const std::filesystem::path& lnk, const std::filesystem::path& target,
                         const std::filesystem::path& icon, const std::string& description);

// Where the shortcuts go: the desktop and the Start menu's Programs folder, or both
// setup_shortcut_folder when it is set (tests).
std::filesystem::path DesktopFolder();
std::filesystem::path StartMenuFolder();
// Where a game goes when nobody says otherwise: %LOCALAPPDATA%\Programs\NAME
std::filesystem::path DefaultDir(const std::string& game_name);
// The name of the folder that is added to a chosen one: that of default_install_dir, else game_name without what a folder's name cannot hold.
std::filesystem::path FolderName(const Options& o);

// Free bytes on the drive of path (or of its nearest existing parent).
uint64_t FreeSpace(const std::filesystem::path& path);

// Sets a window's icon (HWND) from an .ico file: title bar and taskbar.
void ApplyWindowIcon(void* native_window, const std::filesystem::path& ico);

// "7.30 GB"
std::string FormatBytes(uint64_t bytes);

// The graphics card the Vulkan backend picks (the vulkan_device setting, else the discrete GPU first, as
// the SDK's VulkanProvider) as one line: vendor and device IDs, driver version, pipeline cache UUID and
// name. Its driver-side pipelines are only valid for this line: save it with the prepared shaders and
// compare it at each start. Empty if Vulkan isn't there.
std::string GpuFingerprint();

// For tests and the command line, in place of the SDK's settings of the same names.
struct TestSwitches {
  std::string shortcut_folder;  // shortcuts go here instead of the desktop and the Start menu
  std::string choices;          // "slot1|slot2|...|install folder": fill in and press Install; closes when done
  std::string snap_dir;         // every page as a PNG
  std::string theme;            // "light" or "dark"
  bool play = false;            // press Play at the end instead of closing
  // The page driven from inside, for tests; commands with ; between them, each after the search has ended:
  // look PATH | begin PATH (doesn't wait for the end) | slot NUMBER PATH (as "Change..." does) | drop PATH |
  // say (the choices into the log) | press NAME (again, stop, install, cancel,
  // other SLOT NUMBER, get, getone SLOT, yes, back (the question before a download), optional, link NUMBER (into the log), options, extra, controls) | snap NAME | wait MS | close. The clicks go through the window's
  // own mouse messages, to the middle of what was drawn last.
  std::string script;
  // Pictures for a guide: folders are shown under other names, "REAL=SHOWN|REAL=SHOWN", and "free=NUMBER" gigabytes ("freeC=NUMBER": on this drive). Only what is drawn changes.
  std::string show_as;
  int snap_at = 0;              // one more picture, "progress", when so many percent are done
  bool stay_on_choices = false; // only show (and snap) the first page, then close
  int screen_dpi = 0, screen_w = 0, screen_h = 0;  // a pretended screen: its scaling (96 = 100 %) and the room without the taskbar
  int gpu = -1;                 // the graphics card to describe in GpuFingerprint, -1 = as the game picks
};
extern TestSwitches test;
void Log(const std::string& line);  // set by the program: one line for its log
extern std::function<void(const std::string&)> log_to;

}  // namespace rex::ui::setup

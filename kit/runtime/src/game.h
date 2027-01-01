// What a game adds to the runtime: one struct of functions. The game fills in what it has (a source of its own with `static const bool on = [] { game.flip = ...; return true; }();`), before main begins;
// everything may be missing, and then the runtime does without. What a game says in words and numbers is in its game.txt (game_file.h). The runtime never names a game and includes none of its headers.
#pragma once
#include <atomic>
#include <functional>
#include <memory>
#include <tmx/ppu.h>
#include <span>
#include <string>
#include <vector>
#include "game_file.h"
namespace tmx { struct SpuProgram; namespace input { struct Feels; struct Happens; } }
namespace tmx::rt::gpu { struct Blit; struct State; struct Flat { float part = 1, from = 0; bool alone = false; float right = -1, tall = 1, top = 0; bool plain() const { return part == 1 && !from && tall == 1 && !top && right <= -1; } }; }      // Flat: the part of the picture's width that a draw takes, and where it begins (0..1). alone: it is the whole picture, what is beside it becomes black. right: more than -1: only the left half of the draw goes to `from`, and its right half (what lies right of the middle of the picture) goes here: for a line of signs that a game draws in one piece. tall, top: the same for the height, 0 is the upper edge: signs of another size
namespace tmx::rt {
struct FileView {                                                     // what the game reads instead of a file of the disc: the file with changes that are made in memory (GameFunctions::view)
    using Read = std::function<u64(u64 at, void* to, u64 bytes)>;      // the player's own file; answers how many bytes it gave, fewer at the end or after an error
    virtual ~FileView() = default; virtual u64 size() const = 0; virtual u64 read(const Read& file, u64 at, void* to, u64 bytes) const = 0;      // on any thread, on several at once
};
struct Damage { const char* file; u64 at; u8 wrong[16], right[16]; };      // 16 bytes that are damaged in some copies of the disc, and what they have to be (files.cpp)
u32 commands_read();                                                  // gcm.cpp: the address of the graphics command that the drawing thread is at, 0 if there is none
u32 chip_offset_of(u32 ea);                                            // where the graphics chip sees this place, in graphics memory or in main memory that is mapped for it; ~0: nowhere
extern std::atomic<u32> shots_wanted;                                  // tests: so many of the next pictures go to TMX_SHOT, from the moment that a game's own part knows
bool copy_guest(u32 at, void* to, u32 bytes);                           // slow_places.cpp: the game's memory, for a look from another thread at any moment. false: there is none (the level was taken down): nothing was copied
struct PlayerPlace { char level[48]{}; float x = 0, y = 0, z = 0, look = 0, metre = 1; bool there = false; };      // level: its name or number, as the game's makers or players call it, never text that somebody has typed; there: x, y, z are filled in, in units of which `metre` make a metre; look: the direction in degrees
struct GameFunctions {
    // at the start (main.cpp), in this order
    void (*code_ready)() = nullptr;                                   // the table of functions is filled and not yet handed to the translated code: the game may put functions of its own into it (hooks.txt). The settings are loaded
    void (*start)() = nullptr;                                        // right after that
    void (*window_start)(bool window) = nullptr;                      // the window's hooks are set, the first thread does not run yet. window: false in a run without one
    // while it runs
    void (*file)(const std::string& guest, std::wstring& host) = nullptr;      // files.cpp, a file is looked for to be read: `host` is where it lies, and may be changed to another one
    std::shared_ptr<const FileView> (*view)(const std::string& guest, u64 bytes, const FileView::Read& file) = nullptr;      // files.cpp, asked once for every file of the disc that the game reads or wants to know the size of; nullptr: as it is
    const Damage* damage = nullptr; u32 damage_count = 0;             // files.cpp: known damage of copies of the disc
    void (*network_started)(u8* m) = nullptr;                         // np.cpp, sceNp2Init has just answered: a place where a game asks for the first time who is signed in
    u32 (*language)() = nullptr;                                      // services.cpp: the console's number of the language, 1 = English
    bool (*code_hook)(Ppu& c, u8* m, u32 at) = nullptr;               // rate.cpp, a place of patches.txt with `first` or `instead`; false: nothing is planned there, which ends the program
    void (*rate_changed)(u32 fps) = nullptr;                          // rate.cpp: from now on so many a second, 0 = as many as possible. The first call comes at the start, before the memory and the program are there
    // a wait for a job that nobody takes (sync.cpp). waits: this call of event_queue_receive without a time limit is such a wait; it is asked every 2 ms then. left_behind: a job lay there, the wait is over with an empty event
    bool (*waits_for_job)(const Ppu& c) = nullptr; bool (*job_left_behind)(Ppu& c, u8* m) = nullptr;
    // pictures
    void (*display_set)(u8* m) = nullptr;                             // gcm.cpp, cellGcmSetFlipMode: usually the last thing a game does when it sets up the display
    void (*marked)(u32 number) = nullptr; void (*asked)(u32 at) = nullptr;      // gcm.cpp, both on the drawing thread: it came to a report of the kind 0x70 + number (0 to 15), which the chip does not have, so a mark for us; and to a question for visibility whose answer belongs to that address
    void (*reported)(u32 at, u64 samples) = nullptr;                  // gcm.cpp: such an answer was written (pixels seen), in the order of the questions; on the drawing thread or the one that waits for the card
    void (*flip)(u8* m) = nullptr;                                    // gcm.cpp: the game asks for a flip, on its own thread
    bool (*reader_leaves)(const Ppu& c) = nullptr;                    // gcm.cpp, cellGcmAddressToOffset: this call comes when the game is about to overwrite the jump at which the reader of the queue waits; true: the reader goes on first
    void (*card_start)(u8* m) = nullptr; void (*card_stop)() = nullptr;      // effects of the game on the graphics card: after the chip has started and before it stops
    u32 (*vertex_program)(const gpu::State& s, u32 (*to)[4]) = nullptr;      // rsx.cpp, when a vertex program was sent: how many steps of another one stand in `to` (room for gpu::kProgram), which is used instead from its first place on; 0: the one that was sent. On "graphics", often, so quickly
    bool (*scaled_copy)(const gpu::Blit& b) = nullptr;                // rsx.cpp, before every scaled copy; true: it is done
    gpu::Flat (*flat)(const gpu::State& s, u32 primitive, std::span<const u32> inline_data) = nullptr;      // rsx.cpp, every draw: signs and other flat things that would become too wide in a picture wider than 16:9 (picture_shape in surfaces.cpp). Called on "graphics", so quickly
    std::string (*settings_before)(const std::string& text) = nullptr;      // settings.cpp: settings.ini as an older version of the port left it, put right and written again before it is read; empty: nothing to do
    const char* (*standard)(const char* part, const char* name) = nullptr;      // settings.cpp: another standard value than the kit's, for the file that is written at the first start; nullptr: the kit's
    bool (*option)(const std::string& name, const std::string& value) = nullptr;      // a setting of [picture] that belongs to the game was changed while it runs, on any thread; false: there is no such option or value
    void (*hands)(u32 port, u32* press, u32* axis) = nullptr;         // pads.cpp: what this player's controller, keys and mouse give the game now, before it gets it. press: 16 buttons in the order of PadInput, 0 to 255; axis: right x, right y, left x, left y, 0 to 255
    // players and devices. A port is a controller of the console, 0 to 6
    int (*first_port)() = nullptr;                                    // the port of the first player on this PC, -1: nobody plays
    u32 (*where)(u32 port) = nullptr; u32 (*scheme)(u32 port) = nullptr;      // what this player does now, and which of the game's button layouts is chosen: numbers of the game's input tables
    bool (*in_match)(u32 port) = nullptr;                             // this player is in the middle of something that is lost when the game is left
    u32 (*players)() = nullptr;                                       // the ports that have a player of this PC in the game now, a bit for each; 0 = not known. From the thread of the devices
    void (*triggers)(u32 port, input::Feels& out) = nullptr;          // what lies in the triggers of this player now, for a DualSense. About a hundred times a second from the thread of the devices, while "adaptive_triggers" is on
    void (*happens)(u32 port, input::Happens& out) = nullptr;         // what is happening to this player now, for real haptics (haptics.h): engine, ground, shots, blows. Counters only grow; everything else 0 to 1. The same thread, also about a hundred times a second. Without it "Full" is as "Vibration"
    u32 (*spu_place)(const SpuProgram& p) = nullptr;                  // where a translated SPU program lies in the version of the game that runs, if that is not where it was found (p.guest)
    bool (*in_play)() = nullptr; bool (*paused)() = nullptr;          // pause_self.cpp, only together: one player of this PC is in the middle of the game, and its clock runs; the game's own pause is on
    bool (*place)(PlayerPlace& out) = nullptr;                        // slow_places.cpp: where the player is now, about ten times a second on the thread that shows the pictures, only while in_play says yes. It has to stand any value: read what a pointer names with copy_guest(). false: not known now
    double (*clock)() = nullptr;                                      // measure.cpp: the game's own time in seconds, the sum of the steps it really took; it stands in a pause and may jump at a new level. EVERY GAME NEEDS IT: without it nobody sees that the game runs too fast above 30 (one did, up to 450 %, until 29 December 2026)
};
inline constinit GameFunctions game;
inline constinit bool second_user = false;          // saves.cpp: a second player on this PC signs in with a user of the console of their own (cellUserInfoSelectUser_ListType): number 2, "Player 2", saved games in home/00000002. Else there is only user 1
inline constinit bool rear_alone = false;           // outputs.cpp, with mixes_surround: some sounds go to the rear speakers only (rain, wind, all that is behind the player), and with two speakers the game drops them. It hears "6" then at the least, and audio.cpp mixes the rear into the front
inline constinit bool mixes_surround = false;       // outputs.cpp: the game mixes 5.1 or 7.1 itself (measured: LESSONS.md, "Surround sound"), so it is told how many speakers this PC has. Else it hears "2"
inline constinit bool surround_is_chosen = false;   // audio.cpp, with mixes_surround: "auto" means two speakers, 5.1 and 7.1 are the player's choice. Many a PC claims 5.1 (a television, a headset) where only the front two are heard: then all speech is gone, for it lies in the centre and behind (a player, 29 December 2026)
inline constinit bool time_from_start = false;      // threads.cpp: the console's time base begins with the program (at 60 s), not with this PC. For a game that keeps its time as a float: after days it goes on in steps of 1/32 s, longer than a picture
std::string what_the_game_brings(u32 taken_over);                       // brings.cpp: one line for the start of the log, so that a list or a function that got lost is seen. taken_over: functions of the table that the game has replaced
u32 film_playing(std::string* name = nullptr);                          // sail.cpp: a number of its own for the film that runs now through cellSail (0: none), and its file
constexpr u32 kPlayerPorts = 7;
inline bool somebody_in_match() { if (game.in_match) for (u32 p = 0; p < kPlayerPorts; p++) if (game.in_match(p)) return true; return false; }

inline bool extra_runs;                                                 // the program that runs is the other version of it, which the player has brought ([extra] in game.txt). Known before code_ready() is called
// Which of the game's programs runs: 0 unless TMX_PROGRAM names another one (main.cpp)
inline u32 program_running;
inline const GameFile::Program& program_now() { return game_file().programs[program_running]; }
}

// Controllers, keyboard and mouse. The game sees PlayStation 3 controllers in up to seven ports; this layer fills them from whatever is plugged in.
// It has no part of the game's runtime in it (the two exceptions are in input_game.cpp), so the launcher uses the same files. Every function may be called from any thread.
#pragma once
#include "input_triggers.h"
#include "haptics.h"
#include <cstdint>
#include <string>
#include <vector>
namespace tmx::input {
// ---- what the game knows: the buttons and stick directions of its controller, in the order of the console's button words (the same as PadInput in pads.h)
enum Input : uint8_t { SELECT, L3, R3, START, UP, RIGHT, DOWN, LEFT, L2, R2, L1, R1, TRIANGLE, CIRCLE, CROSS, SQUARE, LX_MINUS, LX_PLUS, LY_MINUS, LY_PLUS, RX_MINUS, RX_PLUS, RY_MINUS, RY_PLUS, INPUTS };   // Y minus is up
constexpr uint32_t PORTS = 7, PLAYERS = 4;
struct Pad { uint8_t press[16]; uint8_t stick[4]; uint16_t motion[4]; };   // press: 0..255 by Input; stick: right x, right y, left x, left y, 0..255, 128 = middle, up = 0; motion: x, y, z, turning: 0..1023 as the console gives them

// ---- what a player can bind: the same 24, then the game's own actions, which lead to the right button in each of the game's three control schemes, then the menus
enum Target : uint8_t {
    T_FORWARD = INPUTS, T_BACK, T_LEFT, T_RIGHT, T_TIGHT_TURN, T_TURBO, T_JUMP, T_BRAKE, T_DASH, T_FIRE, T_SIDEARM, T_PREVIOUS, T_NEXT, T_SPECIAL, T_TARGET, T_FREEZE, T_SHIELD, T_REAR, T_MINE,
    T_RISE, T_SINK, T_LOOK_LEFT, T_LOOK_RIGHT, T_LOOK_UP, T_LOOK_DOWN, T_CAMERA, T_PAUSE, T_LIGHTS, T_DOORS, T_DETONATE, T_LEAN_BACK, T_LEAN_FORWARD, T_PHOTO,
    T_MENU_UP, T_MENU_DOWN, T_MENU_LEFT, T_MENU_RIGHT, T_MENU_OK, T_MENU_BACK, T_MENU_X, T_MENU_Y, T_MENU_L, T_MENU_R, T_MENU_START, T_MENU_SELECT, T_MENU_L2, T_MENU_R2, T_MENU_SCROLL_UP, T_MENU_SCROLL_DOWN, TARGETS
};
enum Where : uint8_t { IN_CAR, IN_HELICOPTER, AT_GUN, IN_MENU, IN_SHOT, IN_AIM };   // what a key means depends on it. AT_GUN: a turret of a friend's Juggernaut, the right stick aims. IN_SHOT: something fired that is steered (gurney, rat rocket), its speed is the right stick. IN_AIM: the game turns the view by the way of the mouse itself (take_mouse), no stick is moved
// A game with keys of its own names, for each of the 24 inputs of its controller, what the player reads and the standard keys. The actions of the list above (T_FORWARD to T_LEAN_FORWARD) are off then, those of the menus stay
struct OwnKey { const char* title; int key[3]; };
void own_keys(const OwnKey* keys, bool photo = false);                                    // INPUTS of them; they stay with the game. Before the options are read: every key goes back to its standard. nullptr: the list above again. photo: the game has a photo mode, with a key of its own (T_PHOTO)
enum Scheme : uint8_t { CLASSIC, DUAL_STICK, RACE };                  // the game's "Wireless Controller Mapping"

// ---- devices
enum Pictures : uint8_t { PLAYSTATION, XBOX, NINTENDO, KEYBOARD, PICTURE_SETS };   // PlayStation is the game's own set
enum Kind : uint8_t { OTHER_PAD, XBOX_360, XBOX_ONE, DUALSHOCK_3, DUALSHOCK_4, DUALSENSE, SWITCH_PRO, JOYCON_PAIR, JOYCON_LEFT, JOYCON_RIGHT, STEAM, KEYS, KINDS };   // XBOX_ONE: One, Elite, Series
struct Device {
    uint32_t id; std::string name; Kind kind; Pictures pictures; int port;   // port: 0.. = player 1.., -1 = none
    bool rumble, trigger_rumble, adaptive_triggers, light, motion, pressure, wireless; int battery; bool twin = false, steam = false, deck = false;   // steam: it comes by way of Steam Input; deck: the Steam Deck's own. battery: percent, -1 = not known. twin: another program shows this controller a second time, this one is not used (input_double.h)
};
std::vector<Device> devices();                                        // controllers that are there now, and the keyboard with the mouse (kind KEYS, id 0) if it is in use as a player
const char* kind_name(Kind); const char* pictures_name(Pictures);

// ---- running
struct Host {                                                         // what the layer asks its surroundings. Null = the answer behind it
    bool (*in_front)();                                               // a window of this program is in front: keys, mouse and capture count only then (looks at Windows)
    Where (*where)(uint32_t port);                                    // (IN_CAR)
    Scheme (*scheme)(uint32_t port);                                  // (CLASSIC)
    int (*first_port)();                                              // the port whose player leads the menus, -1 = not known (-1)
    void (*say)(const char*);                                         // one line for the log (nothing)
    uint32_t (*menu)();                                               // the players the open menu listens to, a bit for each port, 0 = not known. If it is set, keys and mouse work in every menu, whoever drives with them (null: they belong to the player of the option and to nobody else)
    void (*lost)(uint32_t port, bool gone);                           // the controller somebody plays with is gone, or it (or another one, or a key) is there again: to stop the game meanwhile. If it is set the layer does not press Start itself. From the thread of the devices
    const char* (*own_mappings)();                                    // a file for the controllers that this player has taught, UTF-8 (none: they are forgotten at the end)
    void (*leads)(bool mouse);                                        // the mouse or a controller has taken the lead: show or hide the pointer now (nothing). Any thread, must come back at once
    uint32_t (*players)();                                            // the ports that have a player of this PC in the game now, a bit for each, 0 = not known (0). From the thread of the devices
    void (*triggers)(uint32_t port, Feels& out);                      // what lies in the triggers of this player now, for a DualSense (nothing). About a hundred times a second from the thread of the devices, while the option "adaptive_triggers" is on
    void (*happens)(uint32_t port, Happens& out);                     // what is happening to this player now, for real haptics (nothing; haptics.h). About a hundred times a second from the thread of the devices, while the option "haptics" is on full
    bool free_pointer = false;                                        // a window of settings, not a game: the pointer is never held in it, whatever the mouse does in the game
};
extern Host host;                                                     // to be filled before start()
bool start(); void stop();                                            // start comes back at once, controllers appear within a second or two; false = no thread. Both may be called again
void quiet(bool close = false);                                       // for the end of the program: all motors off and all triggers loose now, and nothing is sent to a controller after that. They can still be read, for an error window. close: not even that, and it comes back when the last packet has gone out (some 30 ms, 0.8 s at most)
void pause(bool on);                                                  // on: the game gets resting controllers, for a menu of ours in front of it

bool works_behind();                                                  // option: controllers count while another window is in front
uint32_t connected();                                                 // bit n: port n has a controller. The keyboard counts as one, but not after the controller that was played with is gone: then the port stays empty, and the game says so, until a key is pressed or a controller comes back
void read(uint32_t port, Pad& out);                                   // one look of the game, once a frame: presses that began and ended since the last look are in it, and series of presses (turbo) go on by one step
void look(Pad& out, bool with_keys = true);                            // for menus of ours: all controllers together, and the menu keys; without any effect on the game's looks
void forget();                                                        // presses that nobody has looked at yet are dropped: for the time when something else has the controllers
bool anything_down();                                                 // any key or button at all
void rumble(uint32_t port, uint8_t small_motor, uint8_t large_motor); // as the console: small on or off, large 0..255; stays until it is changed
void light(uint32_t port, uint32_t rgb);                              // a colour from the game for the light bar, 0xRRGGBB; 0xFFFFFFFF = back to the option

// ---- pictures and names
Pictures pictures(); Pictures pictures(uint32_t port);                // the set to show now: option "pictures", or the device used last. The first is for menus
uint32_t pictures_changed();                                          // a number that grows when pictures(), a key or the meaning of a key has changed: draw again
Input stands_on(Input, bool menu = false);                                         // the button of the console's controller at whose place the player presses now for this one: R1 put on the right trigger = R2; INPUTS: at a place that the console's controller does not have (touchpad, paddles), pad_code says which. For signs in hints
enum Seat { ON_FOOT, SITS, DRIVES }; void seats(Seat (*of)(uint32_t port), Input job, int code);      /* for a set of buttons that is made for walking and shooting. DRIVES: the console's own buttons count, as in a menu. SITS: the player's, but not this one `code` for this `job`, as long as the job has another button too: a strike on the stick must not leave the car */ Seat seat_of(uint32_t port); int pad_code(Input, bool menu = false);                                            // the player's button for it, PAD_CODE and on; 0: none
const char* label(Pictures, Input);                                   // "Cross", "A", "B" ... (not KEYBOARD)
std::string prompt(Input, uint32_t port = 0);                         // the name for a picture on the screen now: like label, or the key that does the job of this button here and in this scheme; empty = no key does it
int prompt_key(Input, uint32_t port = 0); int prompt_key(Input, Where, Scheme);                             // the code of that key, 0 = none
int prompt_key(Target);                                               // the first key of an action, for texts that say what the player does and not which button it is
void pointing(bool clicks = false);                                   // a menu with a pointer is open: until a quarter of a second after the last call the mouse makes no steps in menus. clicks: its left button is no key there either, whoever knows what lies under the pointer asks clicks_seen()
void menus_point_everywhere(bool on);                                  // every menu of this game has a pointer: then the mouse never makes steps in menus, also not in the moments when the pointer is hidden. Without it small moves add up until one is a step: a mouse that trembles kept clicking to the left in a list (26 December 2026)
void seats_apart(bool on, bool several = false);                      // several: more than one plays here now, so whoever comes back gets the old place even if player 1 is still away. on: two people, one at the keyboard: it has its place for itself, controllers take the others. Off (as at the start): the keyboard shares player 1 with a controller. For the game to say, as often as it likes, any thread
// The game's effects, for a feeling made of them (felt.h): from the thread that plays them. Loudness as the game counts it, 0 to 1; sounds_heard says from which on something is felt and from which on fully. Sony's ADPCM; loop: the byte where it goes on, ~0 = it ends
bool sounds_wanted(); void sounds_heard(float from, float full);
void sound_begins(int voice, const uint8_t* adpcm, uint32_t bytes, uint32_t loop, float hz, float left, float right, float mine = 0, uint32_t who = ~0u); void sound_mine(int voice, float mine, uint32_t who = ~0u); uint32_t who_holds(Input);      /* the players who hold this button of the console's controller now, or its key, one bit each: whose shot it is when several play at one PC */ void sound_goes(int voice, float hz, float left, float right); void sound_ends(int voice); void sound_begins_mp3(int voice, const uint8_t* mp3, uint32_t bytes, bool round, float rate, float fast, float left, float right, float mine = 0, uint32_t who = ~0u);      /* the same for a whole MP3 of so many samples a second, played so many times as fast. round: it begins again at its end */      // voice: 0 to 255. mine: 0 the world, 1 the player's own shot, between: a step, a hand on the weapon; also afterwards (sound_mine), when the next voice shows it
uint32_t pads_there(); uint32_t presses_seen();                         // how many controllers there are; how often a key or mouse button was pressed so far
uint32_t clicks_seen();                                               // how often the left button was pressed so far
bool holds_pointer();                                                 // the pointer has to stay in the window now: the mouse steers, and it is a game (host.free_pointer)
bool uses_mouse();                                                    // the mouse steers something now: no pointer on the picture
bool take_mouse(uint32_t port, float& right, float& down);            // IN_AIM: the way of the mouse since the last call, in counts times the player's option; false = it did not move, or belongs to nobody here. What nobody takes for a tenth of a second is dropped
float mouse_zoomed(float seen);                                      // what the way of the mouse is to be multiplied with while the view is zoomed. seen: tan of half the angle that is seen now, divided by the same without a zoom; 1 = no zoom. So the picture goes as far under the hand as without one, at every step of a scope, times the player's option "zoom_speed"
bool match_runs();                                                    // no menu and no pause: never a pointer on the picture
bool keys_were_last(uint32_t port);                                        // this player used the keyboard or the mouse last, not a controller: for what a game does only for sticks (aim assist)
bool mouse_leads();                                                   // the mouse was used last, not a controller (input_leader.h): the pointer is shown, and stays
void pointer_at(int x, int y); void pointer_clicked();                // from the window: where the pointer is; a click that brought the window to the front

// ---- keys: 1..255 virtual keys of Windows (mouse buttons too), then these; pad buttons have codes as well, so that paddles can carry actions
enum : int { WHEEL_UP = 0x100, WHEEL_DOWN, NUMPAD_ENTER, CODES_KEYS, PAD_CODE = 0x200, PAD_L2 = 0x220, PAD_R2, CODES };
struct Hands { Pad pad; float stick[4]; bool key[CODES_KEYS], taps[CODES_KEYS]; int dx, dy, wheel, x, y; };      // stick: left x, y, right x, y, -1 .. 1, down is plus; taps: pressed since the last look; x, y: the pointer in the window
void hands(Hands& out); bool asked_photo();                            // for a mode of ours that takes everything for itself while the game gets nothing: all controllers together, every key, the way of the mouse since the last look. asked_photo: the key or button T_PHOTO was pressed, said once
std::string key_name(int code); int key_code(const std::string& name);  // English names; letters as on the player's own keyboard. 0 = not known
void capture(bool on); int captured();                                // for "press a key": from capture(true) on nothing reaches the game; captured() gives the first key or pad button, once, else 0. Escape is a key like the others here

// ---- a controller nobody knows is taught by the player: teach(true), then press any button on it, then what is asked for. Escape on the keyboard ends it, the right arrow goes on without an answer
struct Teaching { bool on = false, found = false, done = false; int ask = 0, asks = 0, answers = 0; std::string name; };       // found: it is known which controller. ask: a Lesson::Ask (input_teach.h). done: it is over; answers: how many buttons and sticks it has now, 0 = nothing was changed
void teach(bool on); Teaching teaching();

// ---- options, as text for the settings file and as a list for the launcher and the menu
struct Option { std::string name, group, title, help, value, standard; std::vector<std::string> choices; int from, to; };   // choices empty: a number from..to, or a list of keys (from == to), e.g. "W, Up"
std::vector<Option> options();
std::string get(const std::string& name); bool set(const std::string& name, const std::string& value);   // set: false = name or value not known, nothing is changed
bool standard(const char* name, const char* value);                   // a game that wants another standard value than the layer has: once, before the settings are read (where own_keys is called). value has to live on
std::string save(); void load(const std::string& text);               // "name = value" lines, those that differ from the standard; load ignores what it does not know
bool key_held(Target);      /* a key or mouse button that the player has for it is down now, whatever the game is doing */ const char* target_name(Target); const char* target_title(Target); std::vector<int> keys_of(Target, bool pad = false);

// ---- what a window of ours or a test puts in instead of Windows
int wheel_notch(uint32_t port);                                       // the notch of the wheel that this look (read) gave to the game, WHEEL_UP or WHEEL_DOWN, 0 = none. It is a press of one look: what a game does as long as a button is held (a scope) needs more than that, and how long a look is goes by the picture rate
void feed_key(int code, bool down); void feed_mouse(int dx, int dy); void feed_wheel(int notches); void release_keys(); void test_keys();      // test_keys: what is fed counts although no window of ours is in front, for automatic runs. The real keyboard and mouse are not looked at for that
struct Feedback { uint16_t low, high, left_trigger, right_trigger; uint32_t rgb; int player; uint32_t count, effects; std::vector<uint8_t> effect; };   // what came back to a pretended controller
uint32_t pretend(Kind, const char* name = nullptr, uint16_t vendor = 0, uint16_t product = 0);   // a pretended controller inside this program, seen by the layer like a real one; 0 = failed. OTHER_PAD: plain axes and buttons, known only through the mapping list
void pretend_button(uint32_t id, int code, uint8_t value);            // PAD_CODE + n, PAD_L2, PAD_R2 (0..255); OTHER_PAD: PAD_CODE + n is its own n-th button
void pretend_stick(uint32_t id, int axis, int value);                 // 0 left x, 1 left y, 2 right x, 3 right y, -32768..32767, down is plus
void pretend_motion(uint32_t id, float ax, float ay, float az, float gx, float gy, float gz);
void pretend_gone(uint32_t id); Feedback pretend_feedback(uint32_t id); std::string pretend_guid(uint32_t id); void pretend_quiet_never();      // the last: as if quiet() had not been called
bool add_mappings(const std::string& text);                           // lines of an SDL mapping list, e.g. gamecontrollerdb.txt
}

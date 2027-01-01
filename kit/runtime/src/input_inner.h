// What the parts of the input layer share. Only for input*.cpp.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "input.h"
#include "input_double.h"
#include "input_leader.h"
#include "input_teach.h"
#include <array>
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
namespace tmx::input {
extern SRWLOCK lock;                                                  // guards everything below
// A thread that has it already may take it once more. The game is asked where its players are with the lock held (key_event, uses of where_of), and what a game does there may ask back (key_held): a lock of Windows
// that is taken twice by one thread waits for ever. Seen in a review, 27 December 2026: mouse moved, then a key: the game stood still for good
inline thread_local int lock_depth = 0;
struct Lock { Lock() { if (!lock_depth++) AcquireSRWLockExclusive(&lock); } ~Lock() { if (!--lock_depth) ReleaseSRWLockExclusive(&lock); } Lock(const Lock&) = delete; Lock& operator=(const Lock&) = delete; };
constexpr int PAD_CODES = CODES - PAD_CODE;                           // SDL's buttons by number, then the two triggers

struct Slot {                                                         // a controller of Windows. The thread writes what it does, read() takes it
    bool there = false; Device info; std::string key;                 // key: the same for the same controller when it comes back
    uint8_t value[PAD_CODES]{}, peak[PAD_CODES]{}, seen[PAD_CODES]{}; int16_t axis[4]{}; // peak: the highest it went up to since the last look (not what was held and let go: the gap of a double tap would be a look shorter); seen: the same for hands(), which has looks of its own; axis: left x, left y, right x, right y
    float accel[3]{}, gyro[3]{}; bool motion_seen = false, flick = false; double flick_at = -9;
    uint8_t small = 0, large = 0; uint32_t rgb = 0xFFFFFFFF; bool fresh = true;   // wanted by the game; fresh: the thread has to send it
    double used_at = -99; int twin_of = -1;
};
constexpr int SLOTS = 8;
extern Slot slots[SLOTS];
struct KeyState { bool down[CODES_KEYS]{}, spent[CODES_KEYS]{}; uint8_t taps[CODES_KEYS]{}; int dx = 0, dy = 0; double used_at = -99, moved_at = -99; };   // taps: presses since the last look. spent: held since before a menu came or went, counts again after it was let go
extern KeyState keys;

struct Config {                                                       // the options in the form they are used in
    int pictures = -1, keyboard_port = 0; bool keyboard_shares = true, background = false;
    int rumble = 100, trigger_motors = 0, adaptive = 0, haptics = 0, haptics_strength = 100, light = -1, dead_zone = 0, stick_edge = 0, trigger_zone = 12; bool direct_sticks = false, nintendo_labels = false, swap_sticks = false, menu_fixed = true, motion = true, pressure = true; int ps3_driver = 2, poll = 4;
    int mouse_car = 1, mouse_menu = 1, steer_ramp = 100; float mouse_speed = 100, mouse_zoom = 100; bool invert_y = false;
    std::vector<int> key[TARGETS], pad[TARGETS];
};
extern Config config; extern uint32_t config_version;
const std::vector<int>& pad_keys(int target, bool menu);             // the controller buttons for it: in menus the standard ones, whatever the player has changed for the game (option menu_buttons)
void config_init(); extern const OwnKey* own; bool used_here(int target);   // own: the game's own keys, else null; used_here: this action exists in this game

void leads(int slot, double t); extern Leader leader;                 // with the lock held
extern Teaching lesson; extern bool lesson_skips;                      // teach(): a copy for everybody; the right arrow was pressed
bool twins(int copy, int real);                                       // these two controllers are one (with the lock held); false: no, both have a player in the game
void apart(int copy);                                                 // they are two after all (with the lock held)
void players_are(uint32_t ports);                                     // host.players, asked by the thread of the devices without the lock
extern uint32_t lost_now;                                             // host.lost: a bit for each port
extern bool capturing; extern int captured_code; extern bool paused_by_us;
double now();                                                         // seconds
void say(const char* f, ...); bool in_front();
void used(int slot, double t); bool keys_play(uint32_t port);                                        // slot -1 = keyboard and mouse: this one was used just now (with the lock held)
void give_ports();                                                    // after a controller came or went (with the lock held)
void leaves(int slot);                                                // this one is about to go (with the lock held)
bool devices_start(); void devices_stop(); void devices_wake();
void lost_releases(double t); extern bool (*windows_says)(int code);     // a key whose release never came (input_devices.cpp); windows_says: is it down? For tests       // the thread that owns SDL and the raw keyboard and mouse
Pictures pictures_of(Kind);
int stick_byte(float x);                                              // -1..1 as the game understands it -> 0..255, the opposite of the game's own dead zone
}

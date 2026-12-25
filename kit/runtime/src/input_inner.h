// What the parts of the input layer share. Only for input*.cpp.
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include "input.h"
#include <windows.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
namespace tmx::input {
extern SRWLOCK lock;                                                  // guards everything below
struct Lock { Lock() { AcquireSRWLockExclusive(&lock); } ~Lock() { ReleaseSRWLockExclusive(&lock); } };
constexpr int PAD_CODES = CODES - PAD_CODE;                           // SDL's buttons by number, then the two triggers

struct Slot {                                                         // a controller of Windows. The thread writes what it does, read() takes it
    bool there = false; Device info; std::string key;                 // key: the same for the same controller when it comes back
    uint8_t value[PAD_CODES]{}, peak[PAD_CODES]{}; int16_t axis[4]{}; // peak: the highest since the last look; axis: left x, left y, right x, right y
    float accel[3]{}, gyro[3]{}; bool motion_seen = false, flick = false; double flick_at = -9;
    uint8_t small = 0, large = 0; uint32_t rgb = 0xFFFFFFFF; bool fresh = true;   // wanted by the game; fresh: the thread has to send it
    double used_at = -99;
};
constexpr int SLOTS = 8;
extern Slot slots[SLOTS];
struct KeyState { bool down[CODES_KEYS]{}, spent[CODES_KEYS]{}; uint8_t taps[CODES_KEYS]{}; int dx = 0, dy = 0; double used_at = -99, moved_at = -99; };   // taps: presses since the last look. spent: held since before a menu came or went, counts again after it was let go
extern KeyState keys;

struct Config {                                                       // the options in the form they are used in
    int pictures = -1, keyboard_port = 0; bool keyboard_shares = true, background = false;
    int rumble = 100, trigger_mode = 0, light = -1, dead_zone = 0, trigger_zone = 12; bool direct_sticks = false, nintendo_labels = false, swap_sticks = false, motion = true, pressure = true, sony_driver = true; int poll = 4;
    int mouse_car = 1, mouse_speed = 100, mouse_menu = 1, steer_ramp = 100; bool invert_y = false;
    std::vector<int> key[TARGETS], pad[TARGETS];
};
extern Config config; extern uint32_t config_version;
void config_init(); extern const OwnKey* own; bool used_here(int target);   // own: the game's own keys, else null; used_here: this action exists in this game

extern bool capturing; extern int captured_code; extern bool paused_by_us;
double now();                                                         // seconds
void say(const char* f, ...); bool in_front();
void used(int slot, double t);                                        // slot -1 = keyboard and mouse: this one was used just now (with the lock held)
void give_ports();                                                    // after a controller came or went (with the lock held)
void leaves(int slot);                                                // this one is about to go (with the lock held)
bool devices_start(); void devices_stop(); void devices_wake();       // the thread that owns SDL and the raw keyboard and mouse
Pictures pictures_of(Kind);
int stick_byte(float x);                                              // -1..1 as the game understands it -> 0..255, the opposite of the game's own dead zone
}

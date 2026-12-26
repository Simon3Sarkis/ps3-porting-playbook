// The way to the coils of a DualSense on its cable: Windows shows the controller as a sound output with four channels, 3 and 4 are the left and the right coil. By radio there is no such way for programs: there the motors stay as they are.
#pragma once
#include "haptics.h"
#include <atomic>
#include <mutex>
namespace tmx::input {
struct Line { std::mutex lock; Feeling feeling; Haptics how = Haptics::OFF; float strength = 1; };      // lock guards all of it: the thread of the devices says what happens, the thread of the sound writes it
extern Line line;
void line_want(bool on);                                               // from the thread of the devices, as often as it likes: one DualSense hangs on a cable and wants to be felt. Opens and closes on a thread of its own
void line_pretend(bool on);                                             // for tests: as if the coils were being driven
bool line_there();                                                     // the coils are being driven: no motors then, they would switch the coils off
extern std::atomic<int> line_motors;                                    // what the game asked of player 1's motors last, for the recording
void line_record();                                                    // for tests: TMX_HAPTICS_TELL=FILE writes what player 1 would feel, whether there is a controller or not: FILE.txt (what happens) and FILE.wav (the signal). Nothing goes to a device
void line_stop();                                                      // the end: silence, then closed
}

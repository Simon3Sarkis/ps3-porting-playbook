// Which of the PC's sound outputs the game plays on: [sound] device, "auto" = the one Windows uses, else the number Windows knows it by. When the chosen one is not there, or does not open, Windows' own takes its place until it is back.
#pragma once
#include "rt.h"
#include <mmdeviceapi.h>
namespace tmx::rt {
struct SoundDevice { std::string id, name; };                         // id: as it stands in settings.ini
std::vector<SoundDevice> sound_devices();                             // those that are plugged in now; asks Windows on a thread of its own, so any thread may call it (takes some milliseconds)
void sound_device_set(const std::string& id);                         // any thread, works at once
extern std::atomic<u32> sound_device_changes;                          // grows when a device has come or gone: ask for the list again
// for audio.cpp
std::string sound_device_name();                                       // of the one that plays now, "" while there is none
bool sound_device_open(IMMDeviceEnumerator* all, IMMDevice** out);     // the one to play on now
void sound_device_failed();                                           // it did not open: until something changes the usual one is taken
bool sound_device_try_now();                                          // it has just failed, the usual one can be tried without a wait
HANDLE sound_device_news(IMMDeviceEnumerator* all);                    // an event: play on another one now. all: begins to listen to Windows (once)
extern IMMDeviceEnumerator* (*sound_devices_made_up)();                // tests: devices that nobody hears
}

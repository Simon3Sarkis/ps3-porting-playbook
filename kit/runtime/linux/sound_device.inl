// The sound device on Linux, included by audio.cpp: SDL 3 finds PipeWire, PulseAudio or ALSA by itself at run time and moves along when another device becomes the usual one. SDL's thread asks for samples just before they are needed.
// Which device: sound_devices.inl. What the speakers get goes through speak() in audio.cpp, as on Windows
#include <SDL3/SDL.h>
static struct Device { u32 channels = 0, rate = 0; std::vector<std::array<float, SOUND_CHANNELS>> gain; std::vector<float> frames, mixed; } device;
static bool device_format(SDL_AudioSpec& s, int& frames) { static const bool on = SDL_InitSubSystem(SDL_INIT_AUDIO); return on && SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &s, &frames); }
static u32 device_channels() { SDL_AudioSpec s{}; int n = 0; return device_format(s, n) ? (u32)s.channels : 0; }
static void SDLCALL device_asks(void*, SDL_AudioStream* to, int bytes, int) {
    u32 n = device.channels, want = ((u32)std::max(bytes, 0) + n * 4 - 1) / (n * 4); if (!want) return; device.frames.resize(want * SOUND_CHANNELS); device.mixed.resize(want * n); const double store_had = bridge.level; bridge.pull(device.frames.data(), want);
#ifndef TMX_PUBLIC                                                    // for tests, not in what is given to others: TMX_DEVICE_LOG, TMX_DEVICE_FILE: what the device asked and got; TMX_DEVICE_SILENT: it gets silence
    static FILE* const asked = getenv("TMX_DEVICE_LOG") ? fopen(getenv("TMX_DEVICE_LOG"), "wb") : nullptr; if (asked) { double r[4] = { (double)micros(), (double)want, store_had, (double)bridge.dry }; fwrite(r, 1, sizeof r, asked); }
#endif
    speak(device.frames.data(), device.mixed.data(), want, n, (const float(*)[SOUND_CHANNELS])device.gain.data());
#ifndef TMX_PUBLIC
    static FILE* const went = getenv("TMX_DEVICE_FILE") ? fopen(getenv("TMX_DEVICE_FILE"), "wb") : nullptr; if (went) fwrite(device.mixed.data(), 4, want * n, went); static const bool silent = getenv("TMX_DEVICE_SILENT") != nullptr; if (silent) std::fill(device.mixed.begin(), device.mixed.end(), 0.0f);
#endif
    SDL_PutAudioStreamData(to, device.mixed.data(), (int)(want * n * 4));
}
static DWORD WINAPI output_main(void*) {
    SetThreadDescription(GetCurrentThread(), L"sound output"); SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, "512"); SDL_SetHint(SDL_HINT_APP_NAME, game_file().title.c_str()); SDL_AudioStream* stream = nullptr; bool told = false; DeviceNow as{};
    bridge.patient();
    for (;; sound_device_wait(1000)) {                                // looks once a second, and at once when the player chooses another device. With the usual one SDL looks after everything
        const DeviceNow now = sound_device_choice(); if (stream && (now.id != as.id || now.turn != as.turn)) { SDL_DestroyAudioStream(stream); stream = nullptr; loud = 0; Guard g_; report_.device = false; }
        if (stream) { sound_device_plays(SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(stream))); continue; } as = now;      // the usual one may have become another one: SDL goes along by itself
        SDL_AudioSpec s{}; int frames = 0; if (!now.id && !device_format(s, frames)) { if (!told) log("sound: no device (%s)", SDL_GetError()); told = true; continue; }
        const SDL_AudioDeviceID on = now.id ? (SDL_AudioDeviceID)now.id : SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK; if (now.id && !SDL_GetAudioDeviceFormat(on, &s, &frames)) { sound_device_failed(); continue; }
        u32 n = s.channels >= 1 && s.channels <= 8 ? (u32)s.channels : 2; u32 mask = n == 8 ? 0x63F : n == 6 ? 0x60F : n == 7 ? 0x70F : 0; device.channels = n; device.rate = (u32)s.freq; device.gain.assign(n, {}); sound_matrix(n, mask, (float(*)[SOUND_CHANNELS])device.gain.data());   // SDL's order: six are front, centre, low, side; seven have one behind
        SDL_AudioSpec own{ SDL_AUDIO_F32, (int)n, (int)SOUND_RATE }; stream = SDL_OpenAudioDeviceStream(on, &own, device_asks, nullptr); if (!stream) { if (!told) log("sound: the device does not open (%s)", SDL_GetError()); told = true; if (now.id) sound_device_failed(); continue; } told = false;
        SDL_GetAudioDeviceFormat(SDL_GetAudioStreamDevice(stream), &s, &frames); device.rate = (u32)s.freq; { Guard g_; report_.device = true; report_.opened++; report_.channels = n; report_.rate = device.rate; report_.period = (u32)frames; report_.queued = (u32)frames; } sound_device_plays(SDL_GetAudioDeviceName(SDL_GetAudioStreamDevice(stream)));
        log("sound: %s, %u channels, %u Hz, period %d samples, about %.0f ms from the game's block to the device's end", SDL_GetCurrentAudioDriver(), n, device.rate, frames, (SOUND_BLOCK + bridge.reserve + 2.0 * frames) * 1000 / SOUND_RATE); SDL_ResumeAudioStreamDevice(stream);
    }
}

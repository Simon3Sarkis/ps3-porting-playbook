// The library functions as early games call them: the older forms of controllers, network, saved games and the opening of film decoders. What is behind them is tested with the newer forms
#include "test.h"
#include "game.h"
#include <utility>
#include "input.h"
#include "pads.h"
#include "sound.h"
#include <filesystem>
static const u64 PAD = 0xFFFFFFFF80121100ull;
template <class F> static bool soon(F f) { for (int i = 0; i < 600; i++) { if (f()) return true; Sleep(5); } return f(); }
static void old_pads(Ppu& c) {
    L(cellPadEnd); u32 i = mem(0x300), d = mem(136); CHECK(L(cellPadGetInfo, i) == PAD + 4 && L(cellPadInfoPressMode, 0) == PAD + 4 && L(cellPadSetPressMode, 0, 1) == PAD + 4); auto front = pad_host.in_front; pad_host.in_front = [] { return false; };      // no window has been in front so far, and that must stay so: the tests of the controllers behind this one count on it
    CHECK(!L(cellPadInit, 7)); CHECK(input::set("keyboard_player", "off")); CHECK(L(cellPadGetInfo, 0) == PAD + 2);      // else the keyboard is player 1, and the first controller joins it
   
    memset(g + i, 0xEE, 0x300); CHECK(!L(cellPadGetInfo, i)); u32 had = rd(i + 4); CHECK(rd(i) == 7 && !rd(i + 8) && g[i + 520 + 126] == 0 && g[i + 520 + 127] == 0xEE);      // exactly 647 bytes
    u32 a = input::pretend(input::DUALSENSE); CHECK(a); CHECK(soon([&] { L(cellPadGetInfo, i); return rd(i + 4) == had + 1; })); u32 p = 0; while (p < 6 && g[i + 520 + p] != 1) p++; CHECK(g[i + 520 + p] == 1 && ld16(g + i + 12 + 2 * p) == 0x054C && ld16(g + i + 266 + 2 * p) == 0x0268); CHECK(g[i + 520 + 6] == 0 && ld16(g + i + 12 + 12) == 0);
    CHECK(!L(cellPadGetInfo, i)); CHECK(g[i + 520 + p] == 1);                                              // the news are no part of this form
    CHECK(L(cellPadInfoPressMode, p) == 1 && L(cellPadInfoSensorMode, p) == 1); CHECK(L(cellPadInfoPressMode, 6) == PAD + 7 && L(cellPadInfoSensorMode, 6) == PAD + 7 && L(cellPadInfoPressMode, 127) == PAD + 2);
    auto length = [&] { CHECK(!L(cellPadClearBuf, p)); CHECK(!L(cellPadGetData, p, d)); return rd(d); }; CHECK(length() == 8); CHECK(!L(cellPadSetPressMode, p, 1)); CHECK(length() == 20); CHECK(!L(cellPadSetSensorMode, p, 1)); CHECK(length() == 24); CHECK(!L(cellPadSetSensorMode, p, 0)); CHECK(length() == 20); CHECK(!L(cellPadSetPressMode, p, 0)); CHECK(length() == 8);
    CHECK(L(cellPadSetPressMode, p, 2) == PAD + 2 && L(cellPadSetSensorMode, 6, 1) == PAD + 7); input::pretend_gone(a); CHECK(soon([&] { L(cellPadGetInfo, i); return !g[i + 520 + p]; })); CHECK(rd(i + 4) == had && ld16(g + i + 12 + 2 * p) == 0); CHECK(!L(cellPadEnd)); pad_host.in_front = front;
}
static void old_np(Ppu& c) { const auto was = std::exchange(game.network_started, nullptr); struct Back { void (*f)(u8*); ~Back() { game.network_started = f; } } back{ was };      // what a game does there needs its program
   
    u32 pool = mem(128), p = mem(64); L(sceNp2Term); CHECK(L(sceNpTerm) == 0xFFFFFFFF8002AA01ull); CHECK(L(sceNpBasicRegisterHandler, p, p, 0) == 0xFFFFFFFF8002A662ull); CHECK(L(sceNpManagerRequestTicket, p, p, 0, 0, 0, 0) == 0xFFFFFFFF8002AA01ull); CHECK(L(sceNpInit, 0x20000, 0) == 0xFFFFFFFF8002AA03ull);
    CHECK(!L(sceNpInit, 0x20000, pool)); CHECK(L(sceNpInit, 0x20000, pool) == 0xFFFFFFFF8002AA02ull); CHECK(!L(sceNpManagerGetStatus, p)); CHECK(rd(p) == ~0u); CHECK(L(sceNpBasicRegisterHandler, 0, p, 0) == 0xFFFFFFFF8002A665ull); CHECK(!L(sceNpBasicRegisterHandler, p, p, 0)); CHECK(L(sceNpBasicGetEvent, p, p, p, p) == 0xFFFFFFFF8002A66Aull);
    CHECK(L(sceNpManagerRequestTicket, p, p, 0, 0, 0, 0) == 0xFFFFFFFF8002AA0Cull); CHECK(L(sceNpManagerRequestTicket, p, 0, 0, 0, 0, 0) == 0xFFFFFFFF8002AA03ull); CHECK(!L(sceNpBasicUnregisterHandler)); CHECK(!L(sceNpTerm)); CHECK(L(sceNpManagerGetStatus, p) == 0xFFFFFFFF8002AA01ull);
}
// ---- a saved game: one file, written and read as some games do it (stat, file, file again)
static u32 profile, own, step, stats, fresh, number_of_files; static bool nothing;
static u64 save_stat(Ppu& c, u8* m) { u32 r = A(0), a = A(1), s = A(2); stats++; own = rd(r + 16); fresh = rd(a + 4); number_of_files = rd(a + 0x660); if (nothing) { st32(m + r, (u32)-4); return 0; } if (step == 1) { st32(m + s, a + 0x40); st32(m + s + 4, 1); } else { st32(m + s, 0); st32(m + s + 4, 0); } st32(m + s + 8, 0); st32(m + r + 16, 0); st32(m + r, 0); return 0; }
static bool saving; static u64 save_file(Ppu& c, u8* m) { u32 r = A(0), get = A(1), s = A(2); if (step == 2) { CHECK(rd(get) == 0x3388); st32(m + r, 1); step = 3; return 0; } step = 2; st32(m + s, saving ? 1 : 0); st32(m + s + 8, 0); st32(m + s + 28, str("PROFILE.SAV")); st32(m + s + 36, 0x3388); st32(m + s + 40, 0x3388); st32(m + s + 44, profile); st32(m + r, 0); return 0; }
static void old_saves(Ppu& c) {
    std::string was = paths.user; paths.user = place("oldsaves"); std::error_code e; std::filesystem::remove_all(paths.user, e); static u32 st = native_descriptor(save_stat), fi = native_descriptor(save_file); profile = mem(0x3388); u32 b = mem(40), list = mem(128), dir = str("ABCD12345_PROFILE"); memset(g + b, 0, 40); st32(g + b + 4, 1); st32(g + b + 32, 56); st32(g + b + 36, list); 
    c.r[10] = 0x1234; nothing = true; step = 1; saving = false; CHECK(L(cellSaveDataAutoLoad, 0, dir, 0, b, st, fi, ~0u) == 0xFFFFFFFF8002B401ull); CHECK(stats == 1 && fresh == 1 && own == 0); nothing = false;      // register 10 is no argument of these forms
    step = 0; saving = true; CHECK(L(cellSaveDataAutoSave, 0, dir, 0, b, st, fi, ~0u) == 0xFFFFFFFF8002B404ull);      // a new one that is to be saved needs its parameters, one that is loaded does not
    for (u32 i = 0; i < 0x3388; i++) g[profile + i] = (u8)(i * 7 + (i >> 8)); step = 1; saving = true; CHECK(!L(cellSaveDataAutoSave, 0, dir, 0, b, st, fi, ~0u)); CHECK(step == 3 && fresh == 1); CHECK(std::filesystem::file_size(paths.user + "/dev_hdd0/home/00000001/savedata/ABCD12345_PROFILE/PROFILE.SAV", e) == 0x3388);
    memset(g + profile, 0, 0x3388); step = 0; saving = false; CHECK(!L(cellSaveDataAutoLoad, 0, dir, 0, b, st, fi, ~0u)); CHECK(step == 3 && !fresh && number_of_files == 1); bool same = true; for (u32 i = 0; i < 0x3388; i++) same = same && g[profile + i] == (u8)(i * 7 + (i >> 8)); CHECK(same); std::filesystem::remove_all(paths.user, e); paths.user = was;
}
static u64 quiet_call(Ppu&, u8*) { return 0; }
static void old_films(Ppu& c) {
    static u32 f = native_descriptor(quiet_call); u32 type = mem(16), at = mem(16), res = mem(32), cb = mem(8), h = mem(4); st32(g + cb, f); st32(g + cb + 4, 5); st32(g + type, 1); st32(g + type + 4, 42); CHECK(!L(cellVdecQueryAttr, type, at)); u32 size = rd(at), room = library_memory.take(size, 128); CHECK(size >= 0x1000 && g[at + 4] == 4);
    st32(g + res, room); st32(g + res + 4, size); st32(g + res + 8, 1000); st32(g + res + 12, 0x4000); st32(g + res + 16, 250); st32(g + res + 20, 4); CHECK(!L(cellVdecOpen, type, res, cb, h)); CHECK(!L(cellVdecStartSeq, rd(h))); CHECK(!L(cellVdecClose, rd(h))); library_memory.give(room);
    // sound: the size of the stack stands behind the SPU's priority. Asked for with a stack that no console could have, the older form must refuse and the newer one, which reads another word there, must not
    st32(g + type, 2); CHECK(!L(cellAdecQueryAttr, type, at)); size = rd(at); room = library_memory.take(size, 128); st32(g + res, size); st32(g + res + 4, room); st32(g + res + 8, 1000); st32(g + res + 12, 200); st32(g + res + 16, 0x4000); CHECK(!L(cellAdecOpen, type, res, cb, h)); CHECK(!L(cellAdecClose, rd(h)));
    st32(g + res + 16, 0x20000000); CHECK(L(cellAdecOpen, type, res, cb, h) == 0xFFFFFFFF80610001ull); st32(g + res + 12, 0x4000); CHECK(!L(cellAdecOpenEx, type, res, cb, h));
    // a decoder that is not closed after its sequence: the same memory may be used for the next one
    u32 par = mem(64); memset(g + par, 0, 64); g[par] = 1; g[par + 1] = 2; stf(g + par + 4, 1); stf(g + par + 8, 1); g[par + 12] = 2; g[par + 13] = 2; stf(g + par + 20, 1); const u32 places[6] = { 0, 2, 1, 3, 4, 5 }; for (u32 i = 0; i < 6; i++) st32(g + par + 24 + i * 4, places[i]);
    const u32 first = rd(h); CHECK(!L(cellAdecStartSeq, first, par)); CHECK(!L(cellAdecEndSeq, first)); CHECK(L(cellAdecEndSeq, first) == 0xFFFFFFFF80610002ull); Sleep(50); st32(g + h, 0); CHECK(!L(cellAdecOpenEx, type, res, cb, h)); CHECK(rd(h) == first); CHECK(!L(cellAdecStartSeq, rd(h), par)); CHECK(!L(cellAdecClose, rd(h))); CHECK(L(cellAdecClose, first) == 0xFFFFFFFF80610003ull); library_memory.give(room);
}
// ---- what else the menus of such a game ask for: a microphone that is not there, the volume of a port, news of the connection, addresses as text, a message, a page of the settings
static void old_clock(Ppu& c) { u32 p = mem(16); st64(g + p, 0); st64(g + p + 8, 77); CHECK(!S(145, p, 0)); const u64 now = ld64(g + p); CHECK(now > 1700000000 && ld64(g + p + 8) == 77); CHECK(!S(145, 0, p + 8)); CHECK(ld64(g + p + 8) < 1000000000 && ld64(g + p) == now); }
static u32 told, told_with; static u64 on_page(Ppu& c, u8*) { told++; told_with = A(1); CHECK(A(0) == 0); return 0; }
static void old_rest(Ppu& c) {
    const u64 MIC = 0xFFFFFFFF80140100ull, CTL = 0xFFFFFFFF80130100ull; u32 p = mem(64); L(cellMicEnd); CHECK(L(cellMicOpen, 0, 8000) == MIC + 3 && L(cellMicRead, 0, p, 64) == MIC + 3 && L(cellMicIsAttached, 0) == 0); CHECK(!L(cellMicInit)); CHECK(L(cellMicInit) == MIC + 1); CHECK(L(cellMicIsAttached, 0) == 0 && L(cellMicIsOpen, 0) == 0); CHECK(L(cellMicOpen, 0, 8000) == MIC + 0xE); CHECK(!L(cellMicSetNotifyEventQueue, 1) && !L(cellMicRemoveNotifyEventQueue, 1));
    CHECK((s32)L(cellMicRead, 0, p, 64) < 0 && L(cellMicStart, 0) == MIC + 7 && L(cellMicStop, 0) == MIC + 7 && L(cellMicReset, 0) == MIC + 7 && L(cellMicClose, 0) == MIC + 7 && L(cellMicGetSignalState, 0, 0, p) == MIC + 7 && L(cellMicGetType, 0, p) == MIC + 0xE); CHECK(!L(cellMicEnd)); CHECK(L(cellMicEnd) == MIC + 3);
    CHECK(!strcmp(text(g, (u32)L(inet_ntoa, 0x7F000001)), "127.0.0.1")); CHECK(!strcmp(text(g, (u32)L(inet_ntoa, 0xFFFFFFFF)), "255.255.255.255"));
    L(cellNetCtlTerm); CHECK(L(cellNetCtlAddHandler, 1, 0, p) == CTL + 1); CHECK(!L(cellNetCtlInit)); for (u32 i = 0; i < 4; i++) { CHECK(!L(cellNetCtlAddHandler, 1, 0, p)); CHECK(rd(p) == i); } CHECK(L(cellNetCtlAddHandler, 1, 0, p) == CTL + 3); CHECK(!L(cellNetCtlDelHandler, 2)); CHECK(L(cellNetCtlDelHandler, 2) == CTL + 4 && L(cellNetCtlDelHandler, 9) == CTL + 4); CHECK(!L(cellNetCtlAddHandler, 1, 0, p)); CHECK(rd(p) == 2); CHECK(!L(cellNetCtlTerm)); CHECK(!L(cellNetCtlInit)); CHECK(!L(cellNetCtlAddHandler, 1, 0, p)); CHECK(rd(p) == 0); L(cellNetCtlTerm);
    static u32 f = native_descriptor(on_page); told = 0; CHECK(!L(cellSysconfOpen, 1, f, 77, 0, 0)); CHECK(!told); L(cellSysutilCheckCallback); CHECK(told == 1 && told_with == 77); CHECK(!L(cellSysconfAbort));
    // the volume: a block of ones is heard as loud as the port is
    L(cellAudioQuit); CHECK(!L(cellAudioInit)); st64(g + p, 2); st64(g + p + 8, 8); st64(g + p + 16, 0); CHECK(!L(cellAudioPortOpen, p, p + 32)); const u32 port = rd(p + 32); CHECK(!L(cellAudioGetPortConfig, port, p)); const u32 at = rd(p + 28); static std::atomic<float> heard; sound_tap = [](const float* x) { if (x[0]) heard = x[0]; }; CHECK(!L(cellAudioPortStart, port));
    for (float want : { 0.25f, 6.0f }) { c.f[1] = want; CHECK(!L(cellAudioSetPortLevel, port)); heard = 0; for (int i = 0; i < 200 && heard != want; i++) { for (u32 k = 0; k < 8 * 256 * 2; k++) stf(g + at + k * 4, 1); Sleep(5); } CHECK(heard == want); }
    sound_tap = nullptr; CHECK(!L(cellAudioPortStop, port)); CHECK(!L(cellAudioPortClose, port)); CHECK(L(cellAudioSetPortLevel, port) == 0xFFFFFFFF80310707ull); L(cellAudioQuit);
}
static Test t5("oldrest", old_rest), t6("oldclock", old_clock); static Test t1("oldpads", old_pads), t2("oldnp", old_np), t3("oldsaves", old_saves), t4("oldfilms", old_films);

// The console's controllers with pretended ones behind the input layer, keys, and the console's keyboard; and the music library's answers. Nothing here moves a real motor or listens to a real key. The input layer itself is tested in tests/input.
#include "test.h"
#include "pause_self.h"
#include "pads.h"
#include "game.h"
#include "input.h"
using namespace tmx;
static std::atomic<bool> front; static u32 info, data, act; static u32 value(u32 i) { return (u32)ld16(g + data + 4 + i * 2); }
template <class F> static bool soon(F f, int ms = 3000) { for (int i = 0; i < ms / 5; i++) { if (f()) return true; Sleep(5); } return f(); }
static u32 status(Ppu& c, u32 p) { CHECK(!L(cellPadGetInfo2, info)); return rd(info + 12 + p * 4); }
// Player 1 plays, or everybody is in a menu: what the game would answer (GameFunctions). Without a word from a test it is the menu
static std::atomic<bool> drives;
void player_drives(bool on) {
    game.where = [](u32 port) { return (u32)(drives && port == 0 ? input::IN_CAR : input::IN_MENU); }; game.scheme = [](u32) { return (u32)input::CLASSIC; }; game.first_port = [] { return drives ? 0 : -1; }; game.in_match = [](u32 port) { return drives && port == 0; }; game.players = [] { return drives ? 1u : 0u; }; drives = on;
}
static const bool in_menu = [] { player_drives(false); return true; }();
constexpr int SEEN = 200;      // a button counts after it was up once, and "up" says nothing in the first 0.1 s after the controller came (input_devices.cpp, take)
static std::vector<u32> made; static u32 plug(input::Kind k) { u32 id = input::pretend(k); CHECK(id); made.push_back(id); Sleep(SEEN); return id; } static void unplug(u32 id) { input::pretend_gone(id); std::erase(made, id); }
static void fresh(Ppu& c, bool keys = true) {  // as after the start of the game, with no controller
    if (!info) { info = mem(128); data = mem(136); act = mem(8); } pad_host.in_front = [] { return front.load(); }; while (!made.empty()) unplug(made[0]); CHECK(soon([] { for (auto& d : input::devices()) if (d.id) return false; return true; })); L(cellPadEnd); CHECK(!L(cellPadInit, 7)); input::release_keys(); CHECK(input::set("keyboard_player", "off")); CHECK(input::set("keyboard_player", keys ? "player 1" : "off")); CHECK(input::set("key_steering", "0")); CHECK(soon([&] { return input::connected() == (keys ? 1u : 0u); })); L(cellPadGetInfo2, info); L(cellPadGetInfo2, info);
}
static void pad_connect(Ppu& c) {
    fresh(c, false); front = false; CHECK(L(cellPadInit, 7) == 0xFFFFFFFF80121103ull); CHECK(status(c, 0) == 0); CHECK(rd(info) == 7 && rd(info + 4) == 0 && rd(info + 8) == 0); CHECK(L(cellPadGetData, 0, data) == 0xFFFFFFFF80121107ull);
    u32 a = plug(input::DUALSENSE); CHECK(soon([&] { return status(c, 0) != 0; })); CHECK(rd(info + 12) == 3 && rd(info + 4) == 1 && rd(info + 68) == 0x1F && rd(info + 96) == 0); CHECK(status(c, 0) == 1); CHECK(status(c, 0) == 1);   // told once; the game takes a pad only when the status is exactly 1
    u32 b = plug(input::XBOX_360); CHECK(soon([&] { return status(c, 1) != 0; })); CHECK(rd(info + 16) == 3 && rd(info + 12) == 1 && rd(info + 4) == 2);
    input::pretend_button(a, input::PAD_CODE, 255); input::pretend_button(b, input::PAD_CODE + 3, 255); CHECK(soon([&] { L(cellPadGetData, 0, data); return value(3) == 0x40; })); CHECK(soon([&] { L(cellPadGetData, 1, data); return value(3) == 0x10; }));
    unplug(a); CHECK(soon([&] { return !(status(c, 0) & 1); })); CHECK(L(cellPadGetData, 0, data) == 0xFFFFFFFF80121107ull); CHECK(status(c, 0) == 0); CHECK(rd(info + 4) == 1 && rd(info + 68) == 0); CHECK(status(c, 1) == 1); CHECK(!L(cellPadGetData, 1, data));   // the other one stays where it is
    a = plug(input::SWITCH_PRO); CHECK(soon([&] { return status(c, 0) == 1; }));
    CHECK(L(cellPadGetData, 200, data) == 0xFFFFFFFF80121102ull); CHECK(L(cellPadGetData, 1, 0) == 0xFFFFFFFF80121102ull); CHECK(L(cellPadGetInfo2, 0) == 0xFFFFFFFF80121102ull); CHECK(L(cellPadClearBuf, 5) == 0xFFFFFFFF80121107ull);
    CHECK(!L(cellPadEnd)); CHECK(L(cellPadEnd) == 0xFFFFFFFF80121104ull); CHECK(L(cellPadGetInfo2, info) == 0xFFFFFFFF80121104ull); CHECK(L(cellPadGetData, 0, data) == 0xFFFFFFFF80121104ull); CHECK(L(cellPadInit, 0) == 0xFFFFFFFF80121102ull); CHECK(L(cellPadInit, 128) == 0xFFFFFFFF80121102ull); CHECK(!L(cellPadInit, 7)); CHECK(status(c, 0) == 3); fresh(c);
}
static void pad_data(Ppu& c) {
    fresh(c, false); front = false; u32 p = plug(input::DUALSHOCK_4); CHECK(soon([&] { return status(c, 0) == 1; })); using namespace input;
    static const struct { int code; u32 first, second, pressure; } k[] = { { PAD_CODE + 4, 1, 0, 0 }, { PAD_CODE + 7, 2, 0, 0 }, { PAD_CODE + 8, 4, 0, 0 }, { PAD_CODE + 6, 8, 0, 0 }, { PAD_CODE + 11, 0x10, 0, 10 }, { PAD_CODE + 14, 0x20, 0, 8 }, { PAD_CODE + 12, 0x40, 0, 11 }, { PAD_CODE + 13, 0x80, 0, 9 },
        { input::PAD_L2, 0, 1, 18 }, { input::PAD_R2, 0, 2, 19 }, { PAD_CODE + 9, 0, 4, 16 }, { PAD_CODE + 10, 0, 8, 17 }, { PAD_CODE + 3, 0, 0x10, 12 }, { PAD_CODE + 1, 0, 0x20, 13 }, { PAD_CODE, 0, 0x40, 14 }, { PAD_CODE + 2, 0, 0x80, 15 } };
    auto get = [&](auto f) { bool r = soon([&] { L(cellPadClearBuf, 0); CHECK(!L(cellPadGetData, 0, data)); return f(); }); CHECK(r); };
    CHECK(!L(cellPadSetPortSetting, 0, 2)); status(c, 0); CHECK(rd(info + 40) == 2); for (auto& x : k) { pretend_button(p, x.code, 255); get([&] { return value(2) == x.first && value(3) == x.second; }); CHECK(rd(data) == 20 && value(1) == 0x7A); for (u32 i = 8; i < 20; i++) CHECK(value(i) == (i == x.pressure ? 255u : 0u)); CHECK(!L(cellPadGetData, 0, data)); CHECK(rd(data) == 0); pretend_button(p, x.code, 0); get([&] { return value(2) == 0 && value(3) == 0; }); }
    pretend_button(p, input::PAD_L2, 200); get([&] { return value(18) == 200 || value(18) == 199; }); CHECK(value(3) == 1 && value(19) == 0); pretend_button(p, input::PAD_L2, 0); for (int i = 0; i < 4; i++) { static const u32 kAt[4] = { 6, 7, 4, 5 }; pretend_stick(p, i, 32767); get([&] { return value(kAt[i]) == 255; }); pretend_stick(p, i, -32768); get([&] { return value(kAt[i]) == 0; }); pretend_stick(p, i, 0); get([&] { return value(kAt[i]) == 128; }); }
    // nothing new: length 0, and the rest is left alone; after cellPadClearBuf what is held is told again
    get([&] { return value(3) == 0; }); L(cellPadGetData, 0, data); CHECK(rd(data) == 0); st16(g + data + 6, 0x1234); CHECK(!L(cellPadGetData, 0, data)); CHECK(rd(data) == 0 && value(1) == 0x1234); pretend_button(p, PAD_CODE + 2, 255); CHECK(soon([&] { L(cellPadGetData, 0, data); return rd(data) == 20; })); L(cellPadGetData, 0, data); CHECK(rd(data) == 0); CHECK(!L(cellPadClearBuf, 0)); L(cellPadGetData, 0, data); CHECK(rd(data) == 20 && value(3) == 0x80);
    CHECK(!L(cellPadSetPortSetting, 0, 0)); L(cellPadClearBuf, 0); L(cellPadGetData, 0, data); CHECK(rd(data) == 8 && value(1) == 0x74 && value(3) == 0x80 && value(15) == 0);
    // with motion on, as the game asks: every 10 ms, also at rest
    CHECK(!L(cellPadSetPortSetting, 0, 0x1F)); pretend_motion(p, 0, 9.80665f, 0, 0, 0, 0); get([&] { return value(21) == 399; }); CHECK(rd(data) == 24 && value(1) == 0x7C && value(20) == 512 && value(22) == 512 && value(23) == 512); u64 t = micros(); u32 n = 0, asked = 0; while (micros() - t < 100000) { L(cellPadGetData, 0, data); n += rd(data) == 24; asked++; } CHECK(n >= 8 && n <= 10 && asked > n); fresh(c);
}
static void pad_keys(Ppu& c) {
    player_drives(true);     front = false; fresh(c); input::feed_key('C', true); CHECK(!L(cellPadGetData, 0, data)); CHECK(value(3) == 0 && rd(info + 8) == 0); input::release_keys();   // before the first window: keys belong to other programs
    front = true; CHECK(status(c, 0) == 1); CHECK(rd(info + 4) == 1 && rd(info + 8) == 0); CHECK(!L(cellPadSetPortSetting, 0, 2)); L(cellPadGetData, 0, data);
    input::feed_key('C', true); input::feed_key('A', true); L(cellPadGetData, 0, data); CHECK(rd(data) == 20 && value(3) == 0x20 && value(13) == 255 && value(6) == 0 && value(7) == 128); input::feed_key('D', true); L(cellPadGetData, 0, data); CHECK(value(6) == 128); input::feed_key('A', false); L(cellPadGetData, 0, data); CHECK(value(6) == 255); input::feed_key('D', false);
    // together with a controller, which is also pad 1
    u32 p = plug(input::XBOX_ONE); input::pretend_button(p, input::PAD_CODE, 255); input::pretend_stick(p, 0, 20000); CHECK(soon([&] { L(cellPadClearBuf, 0); L(cellPadGetData, 0, data); return value(3) == 0x60 && value(6) == 206; })); CHECK(status(c, 0) == 1 && status(c, 1) == 0); input::feed_key('A', true); L(cellPadGetData, 0, data); CHECK(value(6) == 0);
    // another program in front: the game gets nothing at all, afterwards everything again, unless the player wants controllers to work in the background
    front = false; CHECK(!L(cellPadGetInfo2, info)); CHECK(rd(info + 8) == 1 && rd(info + 12) == 1); L(cellPadGetData, 0, data); CHECK(rd(data) == 0); CHECK(input::set("background", "on")); status(c, 0); CHECK(rd(info + 8) == 0); L(cellPadGetData, 0, data); CHECK(value(3) == 0x40); CHECK(input::set("background", "off")); front = true; status(c, 0); CHECK(rd(info + 8) == 0); L(cellPadClearBuf, 0); L(cellPadGetData, 0, data); CHECK(rd(data) == 20 && (value(3) & 0x40)); L(cellPadGetData, 0, data); CHECK(rd(data) == 0); front = false; status(c, 0); front = true; status(c, 0); L(cellPadGetData, 0, data); CHECK(rd(data) == 20 && (value(3) & 0x40));
    // the console has the controllers: nothing, and afterwards nothing until everything has been let go
    pads_take(true); status(c, 0); CHECK(rd(info + 8) == 1); CHECK(pads_held() & 1u << PAD_CROSS); pads_take(false); status(c, 0); CHECK(rd(info + 8) == 1); input::release_keys(); input::pretend_button(p, input::PAD_CODE, 0); input::pretend_stick(p, 0, 0); CHECK(soon([&] { status(c, 0); return rd(info + 8) == 0; }, 1000)); unplug(p); CHECK(status(c, 0) == 1); player_drives(false);    // the keys keep pad 1 connected
}
static void pad_rumble(Ppu& c) {
    fresh(c); front = true; status(c, 0); st64(g + act, 0); g[act] = 1; CHECK(!L(cellPadSetActDirect, 0, act)); u32 a = plug(input::DUALSENSE); CHECK(soon([&] { return input::devices().size() == 2; })); u32 b = plug(input::DUALSHOCK_4); CHECK(soon([&] { return status(c, 1) == 1; })); auto motor = [&](u32 id) { auto f = input::pretend_feedback(id); return (u32)f.low << 16 | f.high; };   // only the keyboard: nothing to move, no error
    g[act] = 1; g[act + 1] = 100; for (int i = 0; i < 50; i++) { CHECK(!L(cellPadSetActDirect, 1, act)); Sleep(1); } CHECK(soon([&] { return motor(b) == (100u * 257 << 16 | 65535); })); CHECK(motor(a) == 0); CHECK(input::pretend_feedback(b).count == 1);   // sent once, not for every frame
    g[act] = 0; g[act + 1] = 255; L(cellPadSetActDirect, 1, act); CHECK(soon([&] { return motor(b) == 0xFFFF0000; })); front = false; L(cellPadGetInfo2, info); CHECK(soon([&] { return motor(b) == 0; })); L(cellPadSetActDirect, 1, act); Sleep(50); CHECK(motor(b) == 0); front = true; L(cellPadSetActDirect, 1, act); CHECK(soon([&] { return motor(b) == 0xFFFF0000; }));
    g[act + 5] = 1; CHECK(L(cellPadSetActDirect, 1, act) == 0xFFFFFFFF80121102ull); g[act + 5] = 0; CHECK(L(cellPadSetActDirect, 4, act) == 0xFFFFFFFF80121107ull); CHECK(L(cellPadSetActDirect, 1, 0) == 0xFFFFFFFF80121102ull);
    pads_quiet(false); CHECK(motor(b) == 0); g[act + 1] = 9; L(cellPadSetActDirect, 1, act); Sleep(700); CHECK(motor(b) == 0); input::pretend_quiet_never(); CHECK(soon([&] { return motor(b) == 9u * 257 << 16; })); CHECK(!L(cellPadEnd)); CHECK(soon([&] { return motor(b) == 0; })); fresh(c);
}
static void pad_send(Ppu& c) {  // a press that a click stands for; and buttons that are kept from the game for a question
    fresh(c, false); front = true; u32 p = plug(input::DUALSHOCK_4); CHECK(soon([&] { return status(c, 0) == 1; })); auto now = [&] { L(cellPadClearBuf, 0); CHECK(!L(cellPadGetData, 0, data)); return value(2) | value(3) << 16; }; CHECK(soon([&] { return now() == 0; }));
    pads_send(PAD_LEFT); CHECK(now() == 0x80); CHECK(now() == 0x80); Sleep(90); CHECK(now() == 0); CHECK(now() == 0); pads_send(PAD_CIRCLE); Sleep(300); CHECK(now() == 0x200000); Sleep(90); CHECK(now() == 0);      // once each, and also for a game that looks late
    auto hold = [&](int code, bool on) { input::pretend_button(p, input::PAD_CODE + code, on ? 255 : 0); Sleep(40); }; pads_guarded(); pads_guard(1u << PAD_START); hold(6, true); CHECK(now() == 0 && now() == 0); CHECK(pads_guarded() == 1u << PAD_START); now(); CHECK(!pads_guarded()); hold(0, true); CHECK(now() == 0x400000); hold(0, false); Sleep(320); CHECK(now() == 0);      // the wish is over, but the button is still down: it stays away
    hold(6, false); now(); hold(6, true); CHECK(now() == 8); hold(6, false); CHECK(now() == 0 && !pads_guarded());
    // the press that goes on after a lost controller: not for the game while its pause menu is open, for it would choose something there; without the pause it is a press like any other
    const PauseHost was = pause_host; for (bool paused : { true, false }) { pause_host = { [] { return false; }, paused ? [] { return true; } : [] { return false; }, [] {} }; input::host.lost(0, true); if (paused) CHECK(soon([] { return pause_holds(); })); hold(0, true); input::host.lost(0, false); CHECK(soon([] { return !pause_holds(); })); if (paused) CHECK(now() == 0 && now() == 0); else CHECK(now() == 0x400000); hold(0, false); now(); CHECK(now() == 0); hold(0, true); CHECK(now() == 0x400000); hold(0, false); now(); } pause_host = was; unplug(p); fresh(c);
}
static void console_keyboard(Ppu& c) {
    u32 i = mem(160), d = mem(160); CHECK(L(cellKbGetInfo, i) == 0xFFFFFFFF80121004ull); CHECK(L(cellKbEnd) == 0xFFFFFFFF80121004ull); CHECK(L(cellKbInit, 0) == 0xFFFFFFFF80121002ull); CHECK(!L(cellKbInit, 1)); CHECK(L(cellKbInit, 1) == 0xFFFFFFFF80121003ull); CHECK(!L(cellKbSetCodeType, 0, 0)); CHECK(L(cellKbSetCodeType, 0, 2) == 0xFFFFFFFF80121002ull);
    memset(g + i, 0xEE, 160); CHECK(!L(cellKbGetInfo, i)); CHECK(rd(i) == 1 && rd(i + 4) == 0 && rd(i + 8) == 0 && g[i + 12] == 0 && g[i + 138] == 0 && g[i + 139] == 0xEE); CHECK(L(cellKbRead, 0, d) == 0xFFFFFFFF80121007ull); CHECK(!L(cellKbEnd));
}
static std::vector<std::array<u32, 3>> heard; static u64 on_music(Ppu& c, u8*) { heard.push_back({ A(0), A(1), A(2) }); return 0; }
static void music(Ppu& c) {
    u32 f = native_descriptor(on_music), p = mem(16); auto hear = [&](u32 e, u32 r) { CHECK(heard.empty()); L(cellSysutilCheckCallback); CHECK(heard.size() == 1 && heard[0][0] == e && heard[0][1] == r && heard[0][2] == 77); heard.clear(); };
    CHECK(L(cellMusicSelectContents2) == 0xFFFFFFFF8002C1FFull); CHECK(L(cellMusicSetPlaybackCommand2, 0, 0) == 0xFFFFFFFF8002C1FFull); CHECK(L(cellMusicInitialize2, 0, 40, 0, 0) == 0xFFFFFFFF8002C102ull); CHECK(L(cellMusicInitialize2, 0, 5, f, 0) == 0xFFFFFFFF8002C102ull); CHECK(L(cellMusicInitialize2SystemWorkload, 0, f, 0, 0, p, 0) == 0xFFFFFFFF8002C102ull); L(cellSysutilCheckCallback); CHECK(heard.empty());
    for (int i = 0; i < 2; i++) { if (i) CHECK(!L(cellMusicInitialize2SystemWorkload, 0, f, 77, p, p, 0)); else CHECK(!L(cellMusicInitialize2, 0, 40, f, 77)); hear(1, 0); CHECK(!L(cellMusicSelectContents2)); hear(3, 1); CHECK(!L(cellMusicSetPlaybackCommand2, 1, 0)); hear(4, 0x8002C104); CHECK(!L(cellMusicSetPlaybackCommand2, 0, 0)); hear(4, 0); CHECK(L(cellMusicSetPlaybackCommand2, 7, 0) == 0xFFFFFFFF8002C102ull);
        c.f[1] = 0.25; CHECK(!L(cellMusicSetVolume2)); hear(5, 0); CHECK(!L(cellMusicGetVolume2, p)); CHECK(rd(p) == 0x3E800000); CHECK(!L(cellMusicFinalize2)); hear(2, 0); CHECK(!L(cellMusicFinalize2)); L(cellSysutilCheckCallback); CHECK(heard.empty()); }
}
static Test t1("padconnect", pad_connect), t2("paddata", pad_data), t3("padkeys", pad_keys), t4("padrumble", pad_rumble), t8("padsend", pad_send), t6("keyboard", console_keyboard), t7("music", music);

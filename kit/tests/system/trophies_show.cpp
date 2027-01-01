// What the player sees of the trophies: the list, names in the player's language, pictures, the message over the game (only its picture: no window opens), and a list that the port brings itself for a game that has none.
// With the player's own copy in game/ (only read). TMX_PLAYER_SHOTS=folder writes the message as a picture (BMP).
#include "test.h"
#include "dialogs.h"
#include "trophies.h"
#include "menu_texts.h"
#include "launcher_channel.h"
#include "window.h"
#include <filesystem>
#include <fstream>
namespace fs = std::filesystem; namespace tmx::rt { void player_start(bool window); } using gpu::window_hooks; using gpu::Cover;
static u64 on_step(Ppu&, u8*) { return 0; }
static Cover shot(const char* name, u32 w = 1280, u32 h = 720) {
    Cover v; if (!window_hooks.cover(w, h, v)) return {}; if (const char* f = getenv("TMX_PLAYER_SHOTS"); f && name) {
        std::vector<u32> o((size_t)w * h); for (u32 y = 0; y < h; y++) for (u32 x = 0; x < w; x++) { u32 back = 0x4A5058 + (x * 40 / w) * 0x010101, r = back; const s32 cx = (s32)x - v.x, cy = (s32)y - v.y + 1; if (cx >= 0 && cy >= 1 && cx < (s32)v.width && cy < (s32)v.height) { const u32 q = v.pixels[(size_t)cy * v.width + (u32)cx], a = 255 - (q >> 24); r = 0; for (int s = 0; s < 24; s += 8) r |= std::min(255u, (q >> s & 255) + ((back >> s & 255) * a + 127) / 255) << s; } o[(size_t)(h - 1 - y) * w + x] = r; }
        BITMAPFILEHEADER a{ 0x4D42, 54 + w * h * 4, 0, 0, 54 }; BITMAPINFOHEADER b{ 40, (LONG)w, (LONG)h, 1, 32, 0, 0, 0, 0, 0, 0 }; if (FILE* x = fopen((std::string(f) + "/" + name + ".bmp").c_str(), "wb")) { fwrite(&a, 1, 14, x); fwrite(&b, 1, 40, x); fwrite(o.data(), 4, o.size(), x); fclose(x); } }
    return v;
}
static std::vector<Notice> cards(size_t want) { std::vector<Notice> v; for (int i = 0; i < 600; i++) { v.clear(); for (auto& n : notices_now()) if (n.card) v.push_back(n); if (v.size() >= want) break; Sleep(5); } return v; }
static void trophies_show(Ppu& c) {
    const std::string before = paths.user, disc = paths.disc, update = paths.update; const char* o = getenv("TMX_TEST_OUT"); const fs::path dir = fs::path(o ? o : "build/tests/system") / ("trophies_" + std::to_string(GetCurrentProcessId())); fs::remove_all(dir); paths.user = dir.generic_string(); paths.disc = "game/disc"; paths.update = "game/update"; menus::speak(menus::ENGLISH);
    while (!notices_now().empty()) Sleep(50); trophies::All a; const bool alone = !trophies::all(a); if (alone) CHECK(!trophies::give(1) && !trophies::picture(1).width);      // the game has not opened them (when no other test has): nothing to see, nothing to earn
    const u32 id = mem(4), hd = mem(4), id_at = mem(12), sign = mem(160), back = native_descriptor(on_step), top = mem(4); memset(g + id_at, 0, 12); strcpy(text(g, id_at), "NPWR00295"); memset(g + sign, 0, 160); L(sceNpTrophyTerm); CHECK(!L(sceNpTrophyInit, 0, 0, ~0u, 0) && !L(sceNpTrophyCreateContext, id, id_at, sign, 0) && !L(sceNpTrophyCreateHandle, hd)); CHECK(!alone || !trophies::all(a)); CHECK(!L(sceNpTrophyRegisterContext, rd(id), rd(hd), back, 99, 0));
    const unsigned n0 = trophies::news(); CHECK(trophies::all(a) && a.list.size() == 40 && !a.earned && a.list[0].grade == 'P' && a.list[1].name == "TMA" && !a.list[1].when); int secret = 0; for (auto& t : a.list) secret += t.secret && t.name.empty() && t.detail.empty(); CHECK(secret == 1 && a.list[24].secret);
    const std::string english = a.list[12].detail; menus::speak(menus::FRENCH); trophies::all(a); const std::string french = a.list[12].detail; menus::speak(menus::SPANISH); trophies::all(a); CHECK(!french.empty() && french != english && a.list[12].detail != english && a.list[12].detail != french); menus::speak(menus::ENGLISH);
    Png p = trophies::picture(1), q = trophies::picture(2); CHECK(p.width == 240 && p.height == 240 && q.width == 240 && p.px != q.px); CHECK(!trophies::picture(77).width);
    // the message: comes in from the right, stands, goes; one for each trophy, none for one that is there already
    window_hooks = {}; player_start(true); if (alone) CHECK(!shot(nullptr).pixels); CHECK(!L(sceNpTrophyUnlockTrophy, rd(id), rd(hd), 12, top) && rd(top) == ~0u); auto v = cards(1); CHECK(v.size() == 1); if (v.empty()) return; CHECK(v[0].card->name == a.list[12].name || !v[0].card->name.empty()); CHECK(v[0].card->picture.width == 240 && v[0].card->head == "Bronze trophy" && v[0].card->detail == english); CHECK(trophies::news() != n0); trophies::all(a); CHECK(a.earned == 1 && a.list[12].when > 1700000000 && a.list[12].when < 4000000000ull);
    Cover first = shot(nullptr); const s32 x0 = first.x; const u64 number = first.number; Sleep(400); Cover stands = shot("card"); CHECK(stands.pixels && stands.x < x0 && stands.number == number && !stands.pixels[0]); CHECK(stands.x + (s32)stands.width <= 1280 && stands.x > 640 && stands.y < 40); size_t colours = 0; { std::map<u32, int> m; for (size_t i = stands.width; i < (size_t)stands.width * stands.height; i++) m[stands.pixels[i]]++; colours = m.size(); } CHECK(colours > 2000);      // its picture is in it
    CHECK(trophies::give(1) && !trophies::give(1) && !trophies::give(12) && !trophies::give(0) && !trophies::give(99)); v = cards(2); CHECK(v.size() == 2 && v[1].card->head == "Gold trophy"); shot("cards"); shot("cards_large", 2560, 1440); shot("cards_small", 640, 480);
    // the last one brings the platinum, behind it
    for (u32 i = 2; i < 40; i++) if (i != 12) CHECK(trophies::give(i)); v = cards(5); for (int i = 0; i < 400 && (v.empty() || v.back().card->head != "Platinum trophy"); i++) { Sleep(5); v = cards(1); } CHECK(!v.empty() && v.back().card->head == "Platinum trophy"); shot("platinum"); trophies::all(a); CHECK(a.earned == 40 && !a.list[24].secret && !a.list[24].name.empty());
    // the state is on the disk, with the time, and what was there is not told as new
    std::ifstream f(dir / "dev_hdd0/home/00000001/trophy/NPWR00295_00/TROPHIES.TXT"); int lines = 0; for (std::string s; std::getline(f, s);) lines++; CHECK(lines == 41); f.close(); CHECK(!L(sceNpTrophyTerm));
    // somebody needs the screen for himself: a message waits, and has its whole time afterwards; the others do not
    while (!notices_now().empty()) Sleep(50); static bool alone_now; alone_now = true; cards_wait = [] { return alone_now; }; notice_card(std::make_shared<trophies::Card>(trophies::Card{ "Gold trophy", "Later", "x", 0xF0C040, {} })); notice("plain"); CHECK(notices_now().size() == 1 && notices_now()[0].text == "plain"); Sleep(300); CHECK(notices_now().size() == 1); alone_now = false; v = cards(1); CHECK(v.size() == 1 && v[0].until > micros() + 7000000); cards_wait = nullptr;
    // a list of the port's own: names in our words, no picture, a state of its own
    trophies::All own; own.title = "Points"; own.list = { { 1, 'B', false, "First steps", "Do something.", 0, "first" }, { 2, 'S', true, "Hidden one", "Find it.", 0, "hidden" } }; trophies::own_list("OWN00001_00", own); CHECK(trophies::all(a) && a.list.size() == 2 && !a.earned && a.title == "Points" && a.list[0].name == "First steps" && a.list[1].secret); while (!notices_now().empty()) Sleep(50);
    CHECK(trophies::give(1) && !trophies::give(1)); v = cards(1); CHECK(v.size() == 1 && !v[0].card->picture.width && v[0].card->name == "First steps"); Sleep(350); CHECK(shot("own").pixels); trophies::own_list("OWN00001_00", own); trophies::all(a); CHECK(a.earned == 1 && a.list[0].when); CHECK(fs::exists(dir / "dev_hdd0/home/00000001/trophy/OWN00001_00/TROPHIES.TXT"));
    // the same without events, for a launcher whose page has the game as its own: other numbers, a sentence for the launcher; and with names that are not English no list, only what is earned
    own.list = { { 0, 'B', false, "First steps", "3 points", 0, "", 501, "Skill point, 3 points" }, { 1, 'S', true, "Hidden one", "Find it.", 0, "", 502 } }; for (const bool english_now : { true, false }) {
        const std::string pipe = "TmxOwnList-" + std::to_string(GetCurrentProcessId()) + (english_now ? "-a" : "-b"); HANDLE h = CreateNamedPipeA(("\\\\.\\pipe\\" + pipe).c_str(), PIPE_ACCESS_DUPLEX, PIPE_TYPE_BYTE | PIPE_NOWAIT, 1, 65536, 65536, 0, nullptr); CHECK(h != INVALID_HANDLE_VALUE); _putenv(("RL_SESSION=" + pipe).c_str());
        std::string got; auto until = [&](const char* what) { for (int i = 0; i < 400; i++) { ConnectNamedPipe(h, nullptr); char b[4096]; DWORD n = 0; if (ReadFile(h, b, sizeof b, &n, nullptr) && n) got.append(b, n); if (got.find(what) != got.npos) return true; Sleep(5); } return false; };
        own.public_list = english_now; trophies::own_list("OWN00002_00", own); if (english_now) { CHECK(until("\"id\":502") && until("\"Skill point, 3 points\"") && got.find("\"id\":501") != got.npos && got.find("Find it.") != got.npos && got.find("\"id\":0") == got.npos && got.find("\"3 points\"") == got.npos); CHECK(trophies::give(0)); CHECK(until("{\"t\":\"native\",\"id\":501,\"frame\"")); }
        else { CHECK(until("{\"t\":\"native\",\"id\":501,\"earlier\":true}")); CHECK(got.find("native_list") == got.npos && got.find("First steps") == got.npos); } CHECK(got.find("\"event\"") == got.npos); channel::stop(); _putenv("RL_SESSION="); CloseHandle(h); }
    player_decides = false; window_hooks = {}; paths.user = before; paths.disc = disc; paths.update = update; menus::speak(-1); std::error_code e; fs::remove_all(dir, e);
}
static Test t("trophies_show", trophies_show);

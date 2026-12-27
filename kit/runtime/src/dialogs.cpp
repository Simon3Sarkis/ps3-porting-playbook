// System dialogs and what the game reaches through them: messages, text input, errors of game data, the web browser, the picture's gamma.
#include "game_file.h"
#include "dialogs.h"
#include "trophies.h"
#include <algorithm>

namespace tmx::rt {
// ---- the dialogs that are open
static const u64 MOMENT = 500000, AT_ONCE = 10000000;                 // microseconds: until the answer; within this time a question counts as coming back
struct Open { Dialog d; Then then; u64 due; Answer answer = Answer::NONE; };
static SRWLOCK dialogs_lock = SRWLOCK_INIT; static std::map<u32, Open> dialogs; static u32 dialog_ids; static std::deque<std::function<void(Ppu&)>> calls;
std::atomic<bool> player_decides{ false }, dialogs_give_up{ false }; std::atomic<u32> dialog_changes{ 1 }; static std::deque<Notice> notices;

static void show(u32 id, const Dialog& d) {
    std::string t = d.text; for (auto& b : d.bars) t += " [" + b + "]"; if (d.typing) t += " <" + narrow16(d.typed) + ">"; std::replace(t.begin(), t.end(), '\n', ' ');
    log("DIALOG %u%s: %s%s", id, d.error ? " (error)" : "", t.c_str(), d.buttons == Buttons::YES_NO ? d.cursor_on_no ? " (yes / NO)" : " (YES / no)" : d.buttons == Buttons::OK ? " (OK)" : "");
}
// What the player answers. Without one: the button the cursor stands on. A question that was answered with yes and comes straight back gets a no,
// or "delete saved data and try again?" would go round for ever on a full disk. A no only turns into a yes with TMX_YES=1, for runs without a player ("Confirm movie skip?").
static Answer decide(const Open& o) {
    if (dialogs_give_up) return Answer::CANCEL; if (player_decides) return o.answer;
    static std::string last_yes; static u64 when; if (o.d.buttons == Buttons::NONE || micros() < o.due) return Answer::NONE; if (o.d.buttons == Buttons::OK) return Answer::YES; static const bool always_yes = getenv("TMX_YES") != nullptr; if (always_yes && o.d.cursor_on_no) return Answer::YES; if (o.d.cursor_on_no) return Answer::NO; if (o.d.repeats_ok) return Answer::YES;
    if (o.d.text == last_yes && o.due - MOMENT - when < AT_ONCE) { last_yes.clear(); return Answer::NO; } last_yes = o.d.text; when = micros(); return Answer::YES;
}
static const u64 STAYS = ~0ull;                                       // this one is always the first: the others come and go below it
void notice(const std::string& text, u32 colour) { log("NOTICE: %s", text.c_str()); Lock l(dialogs_lock); notices.push_back({ text, colour, micros() + 6000000 }); if (notices.size() > 5) notices.erase(notices.begin() + (notices.front().until == STAYS)); dialog_changes++; }
void notice_card(std::shared_ptr<const trophies::Card> card) { log("NOTICE: %s: %s", card->head.c_str(), card->name.c_str()); Lock l(dialogs_lock); notices.push_back({ card->name, card->colour, micros() + 8000000, std::move(card) }); if (notices.size() > 5) notices.erase(notices.begin() + (notices.front().until == STAYS)); dialog_changes++; }
void notice_stays(const std::string& text) { if (!text.empty()) log("NOTICE, until it is over: %s", text.c_str()); Lock l(dialogs_lock); std::erase_if(notices, [](const Notice& n) { return n.until == STAYS; }); if (!text.empty()) notices.push_front({ text, 0, STAYS }); dialog_changes++; }
bool (*cards_wait)() = nullptr;
std::vector<Notice> notices_now() {
    const bool later = cards_wait && cards_wait(); Lock l(dialogs_lock); u64 now = micros(); std::erase_if(notices, [now, later](const Notice& n) { return n.until <= now && !(later && n.card); }); if (later) { std::vector<Notice> v; for (auto& n : notices) if (n.card) n.until = now + 8000000; else v.push_back(n); return v; }
    return { notices.begin(), notices.end() }; }
u32 dialog_in_front(Dialog& d) { Lock l(dialogs_lock); u32 id = 0; for (auto& [k, o] : dialogs) if (o.answer == Answer::NONE) { id = k; if (o.d.buttons != Buttons::NONE) break; } if (id) d = dialogs[id].d; return id; }
void dialog_answer(u32 id, Answer a, const std::u16string& typed) {
    Lock l(dialogs_lock); auto i = dialogs.find(id); if (i == dialogs.end() || i->second.answer != Answer::NONE || a == Answer::NONE) return; const Dialog& d = i->second.d; if ((d.buttons == Buttons::NONE && a != Answer::CANCEL) || (a == Answer::NO && d.buttons != Buttons::YES_NO) || (a == Answer::CANCEL && !d.can_cancel)) return;
    i->second.answer = a; if (d.typing) i->second.d.typed = typed.substr(0, d.limit); dialog_changes++;
}

static Answer answered(u32 id, const Open& o) { Answer a = decide(o); if (a != Answer::NONE) log("DIALOG %u: %s", id, a == Answer::NO ? "no" : a == Answer::CANCEL ? "cancelled" : o.d.buttons == Buttons::OK ? "OK" : "yes"); return a; }
u32 dialog_open(const Dialog& d, Then then) { Lock l(dialogs_lock); u32 id = ++dialog_ids; Open& o = dialogs[id] = { d, std::move(then), micros() + MOMENT, Answer::NONE }; o.d.percent.resize(d.bars.size()); show(id, d); dialog_changes++; return id; }
bool dialog_is_open(u32 id) { Lock l(dialogs_lock); return dialogs.count(id) != 0; }
Answer dialog_wait(u32 id) {
    for (;;) { { Lock l(dialogs_lock); auto i = dialogs.find(id); if (i == dialogs.end()) return Answer::CANCEL; if (Answer a = answered(id, i->second); a != Answer::NONE) { dialogs.erase(i); dialog_changes++; return a; } } sleep_micros(10000); }
}
void dialog_progress(u32 id, u32 bar, u32 percent) { Lock l(dialogs_lock); auto i = dialogs.find(id); if (i == dialogs.end() || bar >= i->second.d.bars.size()) return; percent = std::min(percent, 100u); log("DIALOG %u: %s %u%%", id, i->second.d.bars[bar].c_str(), percent); i->second.d.percent[bar] = percent; dialog_changes++; }
void dialog_close(u32 id) { Lock l(dialogs_lock); if (dialogs.erase(id)) { log("DIALOG %u: closed", id); dialog_changes++; } }
void at_check_callback(std::function<void(Ppu&)> f) { Lock l(dialogs_lock); calls.push_back(std::move(f)); }
void run_system_calls(Ppu& c) {
    for (;;) {
        std::function<void(Ppu&)> f;
        {   Lock l(dialogs_lock); for (auto i = dialogs.begin(); i != dialogs.end(); ++i) if (i->second.then) if (Answer a = answered(i->first, i->second); a != Answer::NONE) { f = [then = i->second.then, typed = i->second.d.typed, a](Ppu& x) { then(x, a, typed); }; dialogs.erase(i); dialog_changes++; break; }
            if (!f) { if (calls.empty()) return; f = std::move(calls.front()); calls.pop_front(); } }
        f(c);
    }
}

std::u16string text16_at(u32 at, u32 max) { std::u16string s; while (at && s.size() < max) { u32 x = (u32)ld16(g + at + 2 * s.size()); if (!x) break; s += (char16_t)x; } return s; }
std::string narrow16(const std::u16string& s) { int n = WideCharToMultiByte(CP_UTF8, 0, (const wchar_t*)s.data(), (int)s.size(), nullptr, 0, nullptr, nullptr); std::string r(n, 0); WideCharToMultiByte(CP_UTF8, 0, (const wchar_t*)s.data(), (int)s.size(), r.data(), n, nullptr, nullptr); return r; }

// ---- cellMsgDialog. Type: 1 no error, 2 no sound, 4 no background, 0x10 yes and no, 0x20 OK, 0x80 cannot be cancelled, 0x100 cursor on no, 0x1000 and 0x2000 progress bars
static const u64 BUSY = 0xFFFFFFFF8002B101ull, MSG_PARAM = 0xFFFFFFFF8002B301ull, NOT_OPENED = 0xFFFFFFFF8002B302ull;
static SRWLOCK message_lock = SRWLOCK_INIT; static u32 message;       // one at a time
LIB(cellMsgDialogOpen2) {  // (type, text*, callback, the game's own, 0)
    u32 type = A(0), at = A(1), f = A(2), user = A(3), buttons = type >> 4 & 7, bars = type >> 12 & 3; bool no = type & 0x100; std::string s = at ? string_at(at, 513) : ""; if (!at || s.size() >= 512 || type & 0xFFFFCC08 || type & 0x200) return MSG_PARAM;
    if (buttons > 2 || (buttons != 1 && no) || (buttons && bars) || bars > 2) return MSG_PARAM; Dialog d; d.text = s; d.buttons = buttons == 1 ? Buttons::YES_NO : buttons == 2 ? Buttons::OK : Buttons::NONE; d.cursor_on_no = no; d.can_cancel = !(type & 0x80); d.error = !(type & 1); d.bars.resize(bars);
    Lock l(message_lock); if (message && dialog_is_open(message)) return BUSY; system_event(EVENT_DRAWING_BEGIN, 0);
    message = dialog_open(d, [f, user](Ppu& c, Answer a, const std::u16string&) { system_event(EVENT_DRAWING_END, 0); if (f) guest_call(c, f, { a == Answer::YES ? 1ull : a == Answer::NO ? 2ull : 3ull, user }); }); return OK;
}
LIB(cellMsgDialogOpen) { return lib_cellMsgDialogOpen2(c, m); }        // the older form: the same arguments, of the kinds only 0 (an error) and 1 (a message)
LIB(cellMsgDialogOpenErrorCode) {  // (number of the error, callback, the game's own, 0): the console words it itself, with one button
    char s[96]; sprintf_s(s, "An error has occurred. (%08X)", A(0)); log("the game shows error %08X", A(0)); const u32 at = library_memory.take((u32)strlen(s) + 1, 16), f = A(1), user = A(2); strcpy_s((char*)m + at, strlen(s) + 1, s);
    c.r[3] = 0x20; c.r[4] = at; c.r[5] = f; c.r[6] = user; c.r[7] = 0; const u64 r = lib_cellMsgDialogOpen2(c, m); library_memory.give(at); return r;
}
LIB(cellMsgDialogAbort) { Lock l(message_lock); if (message && dialog_is_open(message)) { dialog_close(message); system_event(EVENT_DRAWING_END, 0); } message = 0; return OK; }  // the game calls it at any time, nothing open is no error; the callback is not called

// ---- cellOskDialog: text input. The game waits for FINISHED, fetches the text by unloading, and waits for UNLOADED
enum : u32 { OSK_LOADED = 0x502, OSK_FINISHED = 0x503, OSK_UNLOADED = 0x504 }; enum : u32 { OSK_OK = 0, OSK_CANCELLED = 1, OSK_ABORTED = 2 };
static const u64 OSK_PARAM = 0xFFFFFFFF8002B504ull;
static SRWLOCK osk_lock = SRWLOCK_INIT; static bool osk_loaded; static u32 osk, osk_result; static std::u16string osk_text;
LIB(cellOskDialogLoadAsync) {  // (container, { panels, first panel, x, y, forbidden }, { title*, text at the start*, limit })
    u32 p = A(1), i = A(2); if (!p || !i || !ld32(m + i) || !ld32(m + i + 4) || ld32(m + i + 8) > 512) return OSK_PARAM; Lock l(osk_lock); if (osk_loaded) return BUSY;
    Dialog d; d.text = narrow16(text16_at((u32)ld32(m + i), 512)); d.buttons = Buttons::OK; d.can_cancel = d.typing = true; d.limit = (u32)ld32(m + i + 8); d.typed = text16_at((u32)ld32(m + i + 4), d.limit); osk_loaded = true; osk_result = OSK_ABORTED; osk_text.clear(); system_event(OSK_LOADED, 0);
    osk = dialog_open(d, [](Ppu&, Answer a, const std::u16string& typed) { Lock l(osk_lock); if (!osk) return; osk = 0; osk_result = a == Answer::CANCEL ? OSK_CANCELLED : OSK_OK; osk_text = typed; system_event(OSK_FINISHED, 0); }); return OK;
}
LIB(cellOskDialogAbort) { Lock l(osk_lock); if (!osk || !dialog_is_open(osk)) return NOT_OPENED; dialog_close(osk); osk = 0; system_event(OSK_FINISHED, 0); return OK; }
LIB(cellOskDialogUnloadAsync) {  // ({ result, room in characters without the 0 at the end, text* })
    u32 o = A(0); if (!o || (s32)ld32(m + o + 4) < 0) return OSK_PARAM; Lock l(osk_lock); if (!osk_loaded) return NOT_OPENED; if (osk) { dialog_close(osk); osk = 0; } osk_loaded = false; st32(m + o, osk_result);
    if (u32 to = (u32)ld32(m + o + 8); to && osk_result == OSK_OK) { u32 n = std::min((u32)osk_text.size(), (u32)ld32(m + o + 4)); for (u32 k = 0; k < n; k++) st16(m + to + 2 * k, osk_text[k]); st16(m + to + 2 * n, 0); } system_event(OSK_UNLOADED, 0); return OK;
}
// The look of the console's keyboard, which is not drawn: only checked
LIB(cellOskDialogAddSupportLanguage) { return OK; }
LIB(cellOskDialogSetKeyLayoutOption) { return A(0) && A(0) <= 3 ? OK : OSK_PARAM; }
LIB(cellOskDialogSetLayoutMode) { return OK; }
LIB(cellOskDialogGetSize) { stop("cellOskDialogGetSize: the size of the console's keyboard is not known"); }   // imported, but no code of the game calls it

// ---- errors of game data, and deleting it
static const u64 GAME_NOT_FOUND = 0xFFFFFFFF8002CB04ull, GAME_PARAM = 0xFFFFFFFF8002CB07ull, GAME_ACCESS = 0xFFFFFFFF8002CB09ull, GAME_NOT_SUPPORTED = 0xFFFFFFFF8002CB21ull;
LIB(cellGameContentErrorDialog) {  // (kind, missing KB, folder*): returns when the player has read it
    u32 kind = A(0); bool leave = kind >= 100; if (kind % 100 > 2 || kind > 102) return GAME_PARAM; std::string dir = A(2) ? string_at(A(2), 33) : ""; if (dir.size() > 31) return GAME_PARAM; Dialog d; d.buttons = Buttons::OK; d.error = true; s32 kb = (s32)A(1); char b[32]; snprintf(b, sizeof b, "%lld KB", kb < 0 ? -(long long)kb : (long long)kb);
    d.text = kind % 100 == 2 ? std::string("There is not enough free space on the disk. ") + b + " more are needed." : kind % 100 ? "The game is damaged." : "The game's data is damaged."; d.text += leave ? " The game will end." : " The game will continue."; if (!dir.empty()) d.text += " (" + dir + ")";
    dialog_ask(d); if (leave) system_event(EVENT_EXIT_GAME, 0); return OK;
}
static bool remove_folder(const std::wstring& dir) {
    WIN32_FIND_DATAW d; HANDLE h = FindFirstFileW((dir + L"/*").c_str(), &d); if (h == INVALID_HANDLE_VALUE) return false; bool ok = true;
    do { std::wstring n = d.cFileName; if (n == L"." || n == L"..") continue; std::wstring p = dir + L"/" + n; bool link = d.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT; ok &= d.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? link ? RemoveDirectoryW(p.c_str()) != 0 : remove_folder(p) : DeleteFileW(p.c_str()) != 0; } while (FindNextFileW(h, &d));
    FindClose(h); return RemoveDirectoryW(dir.c_str()) && ok;
}
LIB(cellGameDeleteGameData) {  // (folder*): only what the game has made itself in the user folder; the game's own folder is refused, the copies of disc and update are out of reach
    std::string dir = A(0) ? string_at(A(0), 33) : ""; if (dir.empty() || dir.size() > 31 || dir.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_") != std::string::npos) return GAME_PARAM; if (dir == game_file().title_id) return GAME_NOT_SUPPORTED;
    std::wstring w; if (u64 r = host_path("/dev_hdd0/game/" + dir, true, w)) return r; if (GetFileAttributesW(w.c_str()) == INVALID_FILE_ATTRIBUTES) return GAME_NOT_FOUND; log("the game deletes its data in %s", dir.c_str()); return remove_folder(w) ? OK : GAME_ACCESS;
}

// ---- cellWebBrowser: there is none on the PC, and no code of the game opens one (only cellWebBrowserDestroy2 is called, for one that was opened)
static u32 browser_callback; struct Browser { enum : u32 { VERSION = 0, HEAP = 4, FUNCTIONS = 16, TABS = 20, SIZE = 36 }; };
static void browser_event(u32 kind) { if (u32 f = browser_callback) at_check_callback([f, kind](Ppu& c) { guest_call(c, f, { kind, 0 }); }); }
LIB(cellWebBrowserInitialize) { browser_callback = A(0); browser_event(1); return OK; }
LIB(cellWebBrowserShutdown) { browser_event(4); browser_callback = 0; return OK; }
LIB(cellWebBrowserConfigWithVer) { memset(m + A(0), 0, Browser::SIZE); st32(m + A(0) + Browser::VERSION, A(1)); return OK; }
LIB(cellWebBrowserConfigSetHeapSize) { st32(m + A(0) + Browser::HEAP, A(1)); return OK; }
LIB(cellWebBrowserConfigSetFunction) { st32(m + A(0) + Browser::FUNCTIONS, A(1)); return OK; }
LIB(cellWebBrowserConfigSetDisableTabs) { st32(m + A(0) + Browser::TABS, 1); return OK; }
LIB(cellWebBrowserEstimate) { st32(m + A(1), 1 << 20); return OK; }
LIB(cellWebBrowserCreateWithConfig) { stop("the game wants to open a web page, which this port cannot show"); }
LIB(cellWebBrowserDestroy2) { return OK; }

// ---- cellSysconf: a page of the console's settings (Bluetooth headsets). There is none here: it counts as opened and closed again. (kind, function, the game's own, -, container)
LIB(cellSysconfOpen) { log("the game opens page %u of the console's settings: there is none, it is closed again", A(0)); if (u32 f = A(1), user = A(2); f) at_check_callback([f, user](Ppu& c) { guest_call(c, f, { 0, user }); }); return OK; }
LIB(cellSysconfAbort) { return OK; }

// ---- the picture's gamma: kept for the renderer
std::atomic<float> display_gamma{ 1.0f };
LIB(cellVideoOutSetGamma) { float x = (float)c.f[1]; if (!(x >= 0.8f && x <= 1.2f)) return 0xFFFFFFFF8002B223ull; if (A(0)) return 0xFFFFFFFF8002B225ull; if (display_gamma.exchange(x) != x) log("gamma %.2f", x); return OK; }
}

// Trophies (sceNpTrophy). What there is comes from the game's TROPHY.TRP; what the player has is a small text file in the user folder, one line per trophy.
// Nothing here needs a sign-in or a connection.
#include "game_file.h"
#include "dialogs.h"
#include <memory>

namespace tmx::rt {
bool write_file(const std::wstring& name, const void* data, size_t size); void make_folders(const std::wstring& dir);   // saves.cpp
#define NP(x) (0xFFFFFFFF80022900ull | (x))
static const u64 ALREADY_STARTED = NP(0x01), NOT_STARTED = NP(0x02), NOT_REGISTERED = NP(0x04), BAD_ARGUMENT = NP(0x06), UNKNOWN_CONTEXT = NP(0x0A), STOPPED_BY_GAME = NP(0x0F), ABORTED = NP(0x10), UNKNOWN_HANDLE = NP(0x11), HIDDEN = NP(0x13), ONLY_BY_ITSELF = NP(0x14), ALREADY_UNLOCKED = NP(0x15), NO_SUCH_SET = NP(0x18), NO_FILE = NP(0x1B), NO_SUCH_TROPHY = NP(0x20), NO_SPACE = NP(0x28);
struct Trophy { char grade = 'B'; bool hidden = false; s32 platinum = -1; std::string name, detail; u64 when = 0; };   // when: 0 = locked
struct Set { std::string id, title; std::map<u32, Trophy> trophies; u64 size = 0; bool registered = false; };
static SRWLOCK lock = SRWLOCK_INIT; static bool started; static u32 next_id; static std::map<u32, std::shared_ptr<Set>> contexts; static std::map<u32, bool> handles;   // handle -> aborted

// ---- the archive: a header of 64 bytes, then 64 bytes per file (name, place, size), all big-endian. The .SFM files in it are XML
static std::string part(const std::vector<u8>& d, const char* name) {
    if (d.size() < 64 || ld32(&d[0]) != 0xDCA24D00) return ""; u64 n = ld32(&d[16]), step = ld32(&d[20]); if (step < 64) return "";
    for (u64 i = 0, e = 64; i < n && e + 64 <= d.size(); i++, e += step) if (!strncmp((const char*)&d[e], name, 32)) { u64 at = ld64(&d[e + 32]), size = ld64(&d[e + 40]); return at <= d.size() && size <= d.size() - at ? std::string((const char*)d.data() + at, size) : ""; } return "";
}
static std::string plain(const std::string& s) {                      // &amp; and the like
    static const std::pair<const char*, const char*> k[] = { { "&lt;", "<" }, { "&gt;", ">" }, { "&quot;", "\"" }, { "&apos;", "'" }, { "&amp;", "&" } }; std::string o;
    for (size_t i = 0; i < s.size();) { bool found = false; for (auto& [a, b] : k) if (!s.compare(i, strlen(a), a)) { o += b; i += strlen(a); found = true; break; } if (!found) o += s[i++]; } return o;
}
static std::string inside(const std::string& s, const char* tag) { std::string a = std::string("<") + tag + ">", b = std::string("</") + tag + ">"; size_t i = s.find(a), j = s.find(b); return i == std::string::npos || j == std::string::npos || j < i ? "" : plain(s.substr(i + a.size(), j - i - a.size())); }
static std::string attribute(const std::string& s, const char* key) { std::string a = std::string(" ") + key + "=\""; size_t i = s.find(a); if (i == std::string::npos) return ""; i += a.size(); return s.substr(i, s.find('"', i) - i); }
template <class F> static void each_trophy(const std::string& xml, F f) { for (size_t i = xml.find("<trophy "), n; i != std::string::npos; i = n) { n = xml.find("<trophy ", i + 1); size_t tag = xml.find('>', i); f((u32)atoi(attribute(xml.substr(i, tag - i), "id").c_str()), xml.substr(i, tag - i), xml.substr(i, n - i)); } }
static u64 load(Set& s) {
    std::vector<u8> d; std::wstring w; bool have = false; for (const std::string& p : { folder_of_game() + "/TROPDIR/", std::string("/dev_bdvd/PS3_GAME/TROPDIR/") }) if (!have && !host_path(p + s.id + "/TROPHY.TRP", false, w)) have = read_file(w, d) == FileState::READ; if (!have) { log("trophies: no TROPHY.TRP for %s", s.id.c_str()); return NO_FILE; }   // the update's set replaces the disc's
    std::string conf = part(d, "TROPCONF.SFM"), words = part(d, "TROP.SFM"); s.size = d.size(); s.title = inside(words, "title-name");
    each_trophy(conf, [&](u32 id, const std::string& tag, const std::string&) { Trophy& t = s.trophies[id]; std::string g = attribute(tag, "ttype"), p = attribute(tag, "pid"); t.grade = g.empty() ? 'B' : g[0]; t.hidden = attribute(tag, "hidden") == "yes"; t.platinum = p.empty() ? -1 : atoi(p.c_str()); });
    each_trophy(words, [&](u32 id, const std::string&, const std::string& all) { if (auto i = s.trophies.find(id); i != s.trophies.end()) { i->second.name = inside(all, "name"); i->second.detail = inside(all, "detail"); } }); if (s.trophies.empty()) { log("trophies: %s cannot be read", s.id.c_str()); return NO_FILE; } return OK;
}

// ---- what the player has: "number time" per line
static std::wstring state_name(const Set& s) { std::wstring w; if (u64 r = host_path("/dev_hdd0/home/00000001/trophy/" + s.id + "/TROPHIES.TXT", true, w)) stop("the folder for trophies cannot be used: %llX", r); return w; }
static FileState load_state(Set& s) {
    std::vector<u8> d; if (FileState r = read_file(state_name(s), d); r != FileState::READ) return r; std::string x(d.begin(), d.end());
    for (size_t i = 0; i < x.size();) { size_t n = std::min(x.find('\n', i), x.size()); unsigned id; unsigned long long when; if (sscanf(x.substr(i, n - i).c_str(), "%u %llu", &id, &when) == 2 && s.trophies.count(id)) s.trophies[id].when = when; i = n + 1; } return FileState::READ;
}
static bool save_state(const Set& s) {                                // written beside the old file, then put in its place
    std::string x = game_file().title + " trophies: number, time, name\n"; for (auto& [id, t] : s.trophies) if (t.when) x += std::to_string(id) + " " + std::to_string(t.when) + " " + t.name + "\n"; std::wstring w = state_name(s); make_folders(w.substr(0, w.rfind(L'/')));
    if (write_file(w + L"~new", x.data(), x.size())) for (int i = 0; i < 50; i++) { if (MoveFileExW((w + L"~new").c_str(), w.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true; Sleep(20); }
    log("trophies: the state cannot be written (Windows error %lu)", GetLastError()); return false;
}
static u64 now() { FILETIME f; GetSystemTimeAsFileTime(&f); return ((u64)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10 + 50491123200000000ull; }   // microseconds since the year 1

static u64 find(u32 context, u32 handle, std::shared_ptr<Set>* s, bool registered) {   // the checks most calls begin with
    if (!started) return NOT_STARTED; if (!context || !handle) return BAD_ARGUMENT; auto i = contexts.find(context); if (i == contexts.end()) return UNKNOWN_CONTEXT; auto h = handles.find(handle); if (h == handles.end()) return UNKNOWN_HANDLE;
    if (h->second) return ABORTED; if (registered && !i->second->registered) return NOT_REGISTERED; *s = i->second; return OK;
}
LIB(sceNpTrophyInit) { Lock l(lock); if (started) return ALREADY_STARTED; started = true; return OK; }   // (pool, size, container, 0): the memory is not needed
LIB(sceNpTrophyTerm) { Lock l(lock); if (!started) return NOT_STARTED; started = false; contexts.clear(); handles.clear(); return OK; }
LIB(sceNpTrophyCreateContext) {  // (context*, { name[9], 0, number, 0 }, signature*, options)
    Lock l(lock); if (!started) return NOT_STARTED; if (!A(0) || !A(1) || !A(2) || A64(3) > 1) return BAD_ARGUMENT; std::string id = string_at(A(1), 9); if (id.size() != 9 || id.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789") != std::string::npos) return NO_SUCH_SET;
    char b[8]; snprintf(b, sizeof b, "_%02u", m[A(1) + 9] ? 0u : m[A(1) + 10] % 100u); auto s = std::make_shared<Set>(); s->id = id + b; if (u64 r = load(*s)) return r; contexts[++next_id] = s; st32(m + A(0), next_id); log("trophies: %s \"%s\", %zu of them", s->id.c_str(), s->title.c_str(), s->trophies.size()); return OK;
}
LIB(sceNpTrophyDestroyContext) { Lock l(lock); if (!started) return NOT_STARTED; if (!A(0)) return BAD_ARGUMENT; return contexts.erase(A(0)) ? OK : UNKNOWN_CONTEXT; }
LIB(sceNpTrophyCreateHandle) { Lock l(lock); if (!started) return NOT_STARTED; if (!A(0)) return BAD_ARGUMENT; handles[++next_id] = false; st32(m + A(0), next_id); return OK; }
LIB(sceNpTrophyDestroyHandle) { Lock l(lock); if (!started) return NOT_STARTED; if (!A(0)) return BAD_ARGUMENT; return handles.erase(A(0)) ? OK : UNKNOWN_HANDLE; }
LIB(sceNpTrophyAbortHandle) { Lock l(lock); if (!started) return NOT_STARTED; if (!A(0)) return BAD_ARGUMENT; auto h = handles.find(A(0)); if (h == handles.end()) return UNKNOWN_HANDLE; h->second = true; return OK; }   // every later call with it ends with ABORTED
LIB(sceNpTrophyGetRequiredDiskSpace) {  // (context, handle, bytes*, options): what registering still has to install
    Lock l(lock); std::shared_ptr<Set> s; if (u64 r = find(A(0), A(1), &s, false)) return r; if (!A(2) || A64(3)) return BAD_ARGUMENT; std::vector<u8> d; st64(m + A(2), read_file(state_name(*s), d) == FileState::NOT_THERE ? s->size : 0); return OK;
}
LIB(sceNpTrophyRegisterContext) {  // (context, handle, status callback, the game's own, options): the callback reports the steps; less than 0 stops
    u32 context = A(0), handle = A(1), f = A(2), user = A(3); std::shared_ptr<Set> s; bool had; { Lock l(lock); if (u64 r = find(context, handle, &s, false)) return r; if (!f || A64(4)) return BAD_ARGUMENT; FileState r = load_state(*s); if (r == FileState::HELD) return NO_SPACE; had = r == FileState::READ; }   // what cannot be read must not be replaced by an empty list
    enum : u32 { NOT_INSTALLED = 1, INSTALLED = 3, SETUP = 5, PROGRESS = 6, FINISH = 7, COMPLETE = 8 };
    auto tell = [&](u32 step, u32 done, u32 all) -> u64 { if ((s32)guest_call(c, f, { context, step, done, all, user }) < 0) return STOPPED_BY_GAME; Lock l(lock); std::shared_ptr<Set> same; return find(context, handle, &same, false); };
    if (u64 r = tell(had ? INSTALLED : NOT_INSTALLED, 0, 0)) return r;
    if (!had) { u32 n = (u32)s->trophies.size(); for (auto [step, all] : { std::pair<u32, u32>{ SETUP, 3 }, { PROGRESS, n }, { FINISH, 4 } }) for (u32 i = 0; i <= all; i++) if (u64 r = tell(step, i, all)) return r; Lock l(lock); if (!save_state(*s)) return NO_SPACE; }
    if (u64 r = tell(COMPLETE, 0, 0)) return r; Lock l(lock); s->registered = true; return OK;
}
LIB(sceNpTrophyUnlockTrophy) {  // (context, handle, number, platinum's number*): the platinum comes by itself with the last of its trophies
    Lock l(lock); std::shared_ptr<Set> s; if (u64 r = find(A(0), A(1), &s, true)) return r; if (!A(3)) return BAD_ARGUMENT; auto i = s->trophies.find(A(2)); if (i == s->trophies.end()) return NO_SUCH_TROPHY; Trophy& t = i->second; if (t.grade == 'P') return ONLY_BY_ITSELF; if (t.when) return ALREADY_UNLOCKED;
    t.when = now(); Trophy* top = nullptr; if (auto p = s->trophies.find((u32)t.platinum); t.platinum >= 0 && p != s->trophies.end() && !p->second.when) { top = &p->second; for (auto& [id, x] : s->trophies) if (x.platinum == t.platinum && !x.when) top = nullptr; } if (top) top->when = t.when;
    if (!save_state(*s)) { t.when = 0; if (top) top->when = 0; return NO_SPACE; } st32(m + A(3), top ? (u32)t.platinum : ~0u); for (const Trophy* x : { (const Trophy*)&t, (const Trophy*)top }) if (x) notice(std::string(x->grade == 'P' ? "Platinum" : x->grade == 'G' ? "Gold" : x->grade == 'S' ? "Silver" : "Bronze") + " trophy: " + x->name, x->grade == 'P' ? 0xB8D8F0 : x->grade == 'G' ? 0xF0C040 : x->grade == 'S' ? 0xC0C0C8 : 0xC07840); return OK;
}
LIB(sceNpTrophyGetTrophyInfo) {  // (context, handle, number, { number, grade, name[128], text[1024], hidden }*, { time, number, unlocked as one byte }*), one of the two may be 0
    Lock l(lock); std::shared_ptr<Set> s; if (u64 r = find(A(0), A(1), &s, true)) return r; if (!A(3) && !A(4)) return BAD_ARGUMENT; auto i = s->trophies.find(A(2)); if (i == s->trophies.end()) return NO_SUCH_TROPHY; const Trophy& t = i->second; if (t.hidden && !t.when) return HIDDEN;
    if (u8* p = m + A(3); A(3)) { memset(p, 0, 1164); st32(p, i->first); st32(p + 4, t.grade == 'P' ? 1 : t.grade == 'G' ? 2 : t.grade == 'S' ? 3 : 4); strncpy((char*)p + 8, t.name.c_str(), 127); strncpy((char*)p + 136, t.detail.c_str(), 1023); p[1160] = t.hidden; }
    if (u8* p = m + A(4); A(4)) { st64(p, t.when); st32(p + 8, i->first); st32(p + 12, 0); p[12] = t.when != 0; } return OK;
}
}

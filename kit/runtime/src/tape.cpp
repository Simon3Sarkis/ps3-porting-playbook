// The tape: what the game got from its players, to do the same again (tools/replay.py; PLAYBOOK, "Do it again").
// Beside the log (TMX_LOG): tape.txt, before that tape_part.txt (the piece before, a tape of more than 4 MB is cut) and tape_before.txt (the start before). TMX_TAPE_KEEP=0: none.
//   tape 1 CLOCK            the console's clock at the start, microseconds
//   MS PORT BUTTONS STICKS TRIGGERS      hexadecimal; only when something has changed. Without the motion sensors: they never rest
//   MS mPORT RIGHT DOWN     the mouse
//   MS = NAME               a file of the game was opened: levels, films. The same line with ! in a tape for playing: wait here until the game opens it, however long this PC needs
// TMX_TAPE=FILE plays one: the game gets what stands in it instead of the players' hands, and the clock of that day. Not exact to the picture: threads and picture times differ from start to start.
// Nothing else is in it: no text that somebody types, no names, no device.
#include "rt.h"
#include "tape.h"
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
namespace tmx::rt {
static SRWLOCK lock_ = SRWLOCK_INIT; struct Hold { Hold() { AcquireSRWLockExclusive(&lock_); } ~Hold() { ReleaseSRWLockExclusive(&lock_); } };
// ---- keeping
struct Kept { u16 b[24]{}; double at = -1; bool any = false; }; static Kept kept[8]; static FILE* out; static bool tried; static long written; static double flushed; static std::string dir; static u64 clock_at_start;
static u64 pc_clock() { FILETIME f; GetSystemTimePreciseAsFileTime(&f); return ((u64)f.dwHighDateTime << 32 | f.dwLowDateTime) / 10 + 504911232000000000ull / 10; }      // microseconds since the year 1, as cellRtc counts
static std::string beside(const char* n) { return dir + n; }
static void begin_file() { if (!clock_at_start) clock_at_start = pc_clock(); out = fopen(beside("tape.txt").c_str(), "wb"); written = 0; if (out) written += fprintf(out, "tape 1 %llu\n", (unsigned long long)clock_at_start); }
static bool keeping() {
    if (tried) return out != nullptr; tried = true; const char *l = getenv("TMX_LOG"), *k = getenv("TMX_TAPE_KEEP"); if (!l || !*l || (k && !strcmp(k, "0"))) return false;
    dir = l; const size_t s = dir.find_last_of("/\\"); dir = s == dir.npos ? "" : dir.substr(0, s + 1); remove(beside("tape_before.txt").c_str()); rename(beside("tape.txt").c_str(), beside("tape_before.txt").c_str()); remove(beside("tape_part.txt").c_str()); begin_file(); return out != nullptr;
}
static void wrote(int n, double now) { if (n > 0) written += n; if (now - flushed > 1) { flushed = now; fflush(out); } }
static void cut() { if (written < 4 << 20) return; fclose(out); remove(beside("tape_part.txt").c_str()); rename(beside("tape.txt").c_str(), beside("tape_part.txt").c_str()); begin_file(); for (auto& k : kept) k.any = false; }
// ---- playing
struct Event { double at; char kind; u32 port; u16 b[6]; float right, down; std::string name; };
static std::vector<Event> tape; static size_t next_; static double base; static bool playing, ended; static s64 shift; static struct { bool any; u16 b[24]; float right, down; } now_[8]; static u64 waits_said;
static void load() {
    static bool once; if (once) return; once = true; const char* n = getenv("TMX_TAPE"); FILE* f = n && *n ? fopen(n, "rb") : nullptr; if (n && *n && !f) log("tape: %s is not there", n); if (!f) return;
    char l[400]; unsigned long long clock = 0; if (!fgets(l, sizeof l, f) || sscanf(l, "tape 1 %llu", &clock) != 1) { log("tape: %s is no tape", n); fclose(f); return; }
    u32 bad = 0; while (fgets(l, sizeof l, f)) {
        Event e{}; double ms; u32 p, x, s, t; char name[256]; e.port = 0;
        if (sscanf(l, "%lf m%u %f %f", &ms, &p, &e.right, &e.down) == 4 && p < 8) e.kind = 'm', e.port = p;
        else if (sscanf(l, "%lf ! %255s", &ms, name) == 2) e.kind = '!', e.name = name; else if (sscanf(l, "%lf = %255s", &ms, name) == 2) continue;
        else if (sscanf(l, "%lf %u %x %x %x", &ms, &p, &x, &s, &t) == 5 && p < 8) { e.kind = 'b'; e.port = p; e.b[0] = (u16)(x >> 8); e.b[1] = (u16)(x & 255); e.b[2] = (u16)(s >> 16); e.b[3] = (u16)(s & 0xFFFF); e.b[4] = (u16)(t >> 8); e.b[5] = (u16)(t & 255); }
        else { bad++; continue; }
        e.at = ms / 1000; tape.push_back(std::move(e)); }
    fclose(f); playing = !tape.empty(); if (!clock_at_start) clock_at_start = pc_clock(); if (clock) shift = (s64)clock - (s64)clock_at_start; log("tape: %zu lines, %.1f s, %u lines not understood", tape.size(), playing ? tape.back().at : 0., bad);
}
static void take(const Event& e) {
    auto& n = now_[e.port]; if (e.kind == 'm') { n.right += e.right; n.down += e.down; return; } if (e.kind != 'b') return; n.any = true; u16* b = n.b; b[2] = e.b[0]; b[3] = e.b[1]; b[4] = e.b[2] >> 8; b[5] = e.b[2] & 255; b[6] = e.b[3] >> 8; b[7] = e.b[3] & 255;
    // pressures in the console's order: right, left, up, down, triangle, circle, cross, square, L1, R1, L2, R2
    static const struct { u8 word, bit; } kOf[10] = { { 2, 5 }, { 2, 7 }, { 2, 4 }, { 2, 6 }, { 3, 4 }, { 3, 5 }, { 3, 6 }, { 3, 7 }, { 3, 2 }, { 3, 3 } }; for (u32 i = 0; i < 10; i++) b[8 + i] = b[kOf[i].word] >> kOf[i].bit & 1 ? 255 : 0; b[18] = e.b[4]; b[19] = e.b[5];
}
static void let_go() { for (auto& n : now_) if (n.any) { memset(n.b, 0, sizeof n.b); for (u32 i = 4; i < 8; i++) n.b[i] = 128; } }
static void go_on(double now) {
    if (!playing || ended) return;
    while (next_ < tape.size()) { const Event& e = tape[next_]; if (e.kind == '!') { if (now < base + e.at) return; if (!waits_said) { waits_said = 1; let_go(); log("tape: at %.1f s it waits for %s", e.at, e.name.c_str()); } if (now > base + e.at + 90) { log("tape: LOST: %s did not come within 90 s", e.name.c_str()); ended = true; let_go(); } return; } if (now < base + e.at) return; take(e); next_++; }
    ended = true; let_go(); log("tape: played to its end");
}
void tape_file(const char* path) {                                     // a file of the game was opened
    const char* n = strrchr(path, '/'); n = n ? n + 1 : path; char name[96]; size_t k = 0; for (; *n && k < sizeof name - 1; n++) name[k++] = isalnum((unsigned char)*n) || strchr("._-", *n) ? *n : '_'; name[k] = 0; if (!k) return; const double now = seconds(); Hold h; load();
    if (playing && !ended) for (size_t i = next_; i < tape.size(); i++) if (tape[i].kind == '!') { if (tape[i].name == name) { for (; next_ < i; next_++) take(tape[next_]); base = now - tape[i].at; next_ = i + 1; waits_said = 0; log("tape: %s is there, it goes on at %.1f s", name, tape[i].at); } break; }
    if (keeping()) { wrote(fprintf(out, "%.0f = %s\n", now * 1000, name), now); cut(); }
}
void tape_port(u32 port, u16* b) {                                     // what the game is about to get
    if (port >= 8) return; const double now = seconds(); Hold h; load(); go_on(now); if (playing && now_[port].any && !ended) memcpy(b + 2, now_[port].b + 2, 18 * sizeof(u16)); if (!keeping()) return;
    Kept& k = kept[port]; const bool buttons = !k.any || b[2] != k.b[2] || b[3] != k.b[3], rest = memcmp(b + 4, k.b + 4, 8) || b[18] != k.b[18] || b[19] != k.b[19]; if (!buttons && !(rest && now - k.at >= .008)) return;
    if (!k.any && !b[2] && !b[3] && !b[18] && !b[19] && std::abs(b[4] - 128) + std::abs(b[5] - 128) + std::abs(b[6] - 128) + std::abs(b[7] - 128) < 8) return;      // a port that nobody has touched yet
    memcpy(k.b, b, sizeof k.b); k.at = now; k.any = true; wrote(fprintf(out, "%.0f %u %02X%02X %02X%02X%02X%02X %02X%02X\n", now * 1000, port, b[2] & 255, b[3] & 255, b[4] & 255, b[5] & 255, b[6] & 255, b[7] & 255, b[18] & 255, b[19] & 255), now);
}
void tape_mouse(u32 port, float& right, float& down) {
    if (port >= 8) return; const double now = seconds(); Hold h; load(); go_on(now); if (playing && !ended) { right = now_[port].right; down = now_[port].down; now_[port].right = now_[port].down = 0; }
    if ((right || down) && keeping()) wrote(fprintf(out, "%.0f m%u %.2f %.2f\n", now * 1000, port, right, down), now);
}
u64 tape_clock() { static const bool plays = [] { Hold h; load(); return shift != 0; }(); return pc_clock() + (plays ? (u64)shift : 0); }
}

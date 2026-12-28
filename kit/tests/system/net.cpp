// Sockets and connection state of a console without a cable, voice without a microphone, and the two text conversions.
#include "test.h"
#include <set>
namespace tmx::rt { void net_callbacks(Ppu& c); void system_event(u64, u64); }
static u32 err(Ppu& c) { u32 a = (u32)L(_sys_net_errno_loc); u32 e = rd(a); st32(g + a, 0); return e; }
#define FAILS(x, e) do { CHECK((x) == ~0ull); u32 e_ = err(c); if (e_ != (e)) printf("  errno %u, not %u\n", e_, (u32)(e)); CHECK(e_ == (e)); } while (0)
static u32 addr(u32 ip, u32 port) { u32 a = mem(16); memset(g + a, 0, 16); g[a] = 16; g[a + 1] = 2; st16(g + a + 2, port); st32(g + a + 4, ip); return a; }
static u32 word(u32 v) { u32 a = mem(4); st32(g + a, v); return a; }
static u32 times(u64 s, u64 us) { u32 a = mem(16); st64(g + a, s); st64(g + a + 8, us); return a; }
static bool took(u64 since, u64 us) { u64 t = micros() - since; if (t < us || t >= us + 60000) printf("  took %llu, not %llu\n", t, us); return t >= us && t < us + 60000; }
static constexpr u32 HOME = 0x7F000001, OUTSIDE = 0x08080808;

static void sockets(Ppu& c) {
    u32 buf = mem(256), len = word(16), who = mem(16); CHECK(!L(sys_net_initialize_network_ex, times(0, 0)));
    // the game's own three kinds; numbers fit a set of 1024
    u32 udp = (u32)L(socket, 2, 2, 0), tcp = (u32)L(socket, 2, 1, 0), raw = (u32)L(socket, 2, 3, 1); CHECK(udp && tcp && raw && udp < 1024 && tcp < 1024 && raw < 1024 && udp != tcp && tcp != raw);
    FAILS(L(socket, 1, 1, 0), 47); FAILS(L(socket, 2, 4, 0), 43); FAILS(L(socket, 2, 1, 17), 41); FAILS(L(socket, 2, 2, 6), 41); FAILS(L(socket, 2, 2, 99), 43);
    // binding to any port and reading back which one
    CHECK(!L(bind, udp, addr(0, 0), 16)); memset(g + who, 0xEE, 16); CHECK(!L(getsockname, udp, who, len)); u32 port = (u32)ld16(g + who + 2); CHECK(port >= 49152 && rd(len) == 16 && g[who] == 16 && g[who + 1] == 2 && !rd(who + 4));
    FAILS(L(bind, udp, addr(0, 0), 16), 22); u32 other = (u32)L(socket, 2, 2, 0); FAILS(L(bind, other, addr(0, port), 16), 48); FAILS(L(bind, other, addr(OUTSIDE, 5), 16), 49); FAILS(L(bind, other, addr(0, 5), 8), 22); FAILS(L(bind, other, 0, 16), 14); u32 bad_family = addr(0, 5); g[bad_family + 1] = 24; FAILS(L(bind, other, bad_family, 16), 47);
    CHECK(!L(bind, tcp, addr(0, port), 16));                          // another protocol, other ports
    st32(g + len, 4); memset(g + who, 0xEE, 16); CHECK(!L(getsockname, udp, who, len)); CHECK(g[who + 4] == 0xEE && rd(len) == 16);
    // whatever would leave the console
    FAILS(L(sendto, udp, buf, 10, 0, addr(OUTSIDE, 53), 16), 51); FAILS(L(sendto, raw, buf, 10, 0, addr(OUTSIDE, 0), 16), 51); FAILS(L(connect, tcp, addr(OUTSIDE, 80), 16), 51); FAILS(L(connect, udp, addr(OUTSIDE, 80), 16), 51); FAILS(L(sendto, udp, buf, 10, 0, addr(~0u, 53), 16), 13);
    CHECK(!L(setsockopt, udp, 0xFFFF, 0x20, word(1), 4)); FAILS(L(sendto, udp, buf, 10, 0, addr(~0u, 53), 16), 51); FAILS(L(send, tcp, buf, 1, 0), 57); FAILS(L(recv, tcp, buf, 1, 0), 57); FAILS(L(send, udp, buf, 1, 0), 39); FAILS(L(sendto, udp, buf, 70000, 0, addr(HOME, 5), 16), 40);
    // options: kept, sized, typed
    CHECK(!L(setsockopt, tcp, 6, 1, word(1), 4)); u32 v = mem(16), n = word(4); st32(g + v, 9); CHECK(!L(getsockopt, tcp, 6, 1, v, n)); CHECK(rd(v) == 1); CHECK(!L(getsockopt, udp, 0xFFFF, 0x1008, v, n)); CHECK(rd(v) == 2); CHECK(!L(getsockopt, tcp, 0xFFFF, 4, v, n)); CHECK(!rd(v));
    FAILS(L(setsockopt, tcp, 0xFFFF, 0x7777, word(1), 4), 42); FAILS(L(setsockopt, tcp, 0xFFFF, 0x1007, word(1), 4), 42); FAILS(L(setsockopt, tcp, 6, 1, word(1), 2), 22); FAILS(L(setsockopt, tcp, 6, 1, 0, 4), 14); st32(g + n, 2); FAILS(L(getsockopt, tcp, 6, 1, v, n), 22); FAILS(L(setsockopt, udp, 0xFFFF, 0x1006, times(0, 1000000), 16), 22);
    // closed and unknown ones
    for (u32 s : { udp, tcp, raw, other }) CHECK(!L(socketclose, s)); for (u32 s : { udp, 5u, 5000u }) { FAILS(L(socketclose, s), 9); FAILS(L(bind, s, addr(0, 0), 16), 9); FAILS(L(send, s, buf, 1, 0), 9); FAILS(L(recv, s, buf, 1, 0), 9); FAILS(L(listen, s, 1), 9); FAILS(L(accept, s, 0, 0), 9); FAILS(L(shutdown, s, 2), 9); FAILS(L(getsockname, s, who, len), 9); }
    u32 last = 0, count = 0; for (;; count++) { u64 s = L(socket, 2, 2, 0); if (s == ~0ull) break; last = (u32)s; } CHECK(err(c) == 24 && count == 1000 && last == 1023); CHECK(!L(sys_net_finalize_network)); FAILS(L(socketclose, last), 9);
    // every thread has an error number of its own
    std::atomic<int> in{ 0 }; go(c, 6, [&](Ppu& c, int me) { u32 a = (u32)L(_sys_net_errno_loc); CHECK(!rd(a)); st32(g + a, 100 + me); in++; while (in < 6) Sleep(0); CHECK(L(_sys_net_errno_loc) == a && rd(a) == 100u + me); });
}
static Test t1("sockets", sockets);

static u32 set_of(std::initializer_list<u32> s) { u32 a = mem(128); memset(g + a, 0, 128); for (u32 i : s) st32(g + a + i / 32 * 4, rd(a + i / 32 * 4) | 1u << (i & 31)); return a; }
static bool in_set(u32 a, u32 s) { return rd(a + s / 32 * 4) >> (s & 31) & 1; }
static u32 poll_of(u32 s, u32 want) { u32 a = mem(8); st32(g + a, s); st16(g + a + 4, want); st16(g + a + 6, 0xFFFF); return a; }
static void waits(Ppu& c) {
    u32 buf = mem(256), s = (u32)L(socket, 2, 2, 0); CHECK(!L(bind, s, addr(0, 0), 16)); u64 t = micros();
    CHECK(L(socketselect, s + 1, set_of({ s }), 0, 0, times(0, 0)) == 0); CHECK(took(t, 0)); t = micros(); u32 r = set_of({ s }), w = set_of({}); CHECK(L(socketselect, s + 1, r, w, 0, times(0, 80000)) == 0); CHECK(took(t, 80000)); CHECK(!in_set(r, s));
    r = set_of({ s }); w = set_of({ s }); t = micros(); CHECK(L(socketselect, s + 1, r, w, 0, times(5, 0)) == 1); CHECK(took(t, 0)); CHECK(!in_set(r, s) && in_set(w, s));   // room to send at once
    t = micros(); CHECK(L(socketselect, 0, 0, 0, 0, times(0, 50000)) == 0); CHECK(took(t, 50000)); FAILS(L(socketselect, 700, set_of({ 600 }), 0, 0, times(0, 0)), 9); FAILS(L(socketselect, 1025, 0, 0, 0, times(0, 0)), 22); FAILS(L(socketselect, 0, 0, 0, 0, times(0, 1000000)), 22);
    t = micros(); u32 p = poll_of(s, 1); CHECK(L(socketpoll, p, 1, 70) == 0); CHECK(took(t, 70000)); CHECK(!ld16(g + p + 6)); p = poll_of(s, 5); CHECK(L(socketpoll, p, 1, ~0u) == 1); CHECK(ld16(g + p + 6) == 4); p = poll_of(900, 1); CHECK(L(socketpoll, p, 1, ~0u) == 1); CHECK(ld16(g + p + 6) == 0x20); p = poll_of(~0u, 1); CHECK(L(socketpoll, p, 1, 0) == 0);
    // receiving: not at all, for a time, until something comes, until the socket is closed
    FAILS(L(recvfrom, s, buf, 256, 0x80, 0, 0), 35); CHECK(!L(setsockopt, s, 0xFFFF, 0x1006, times(0, 90000), 16)); t = micros(); FAILS(L(recvfrom, s, buf, 256, 0, 0, 0), 35); CHECK(took(t, 90000)); CHECK(!L(setsockopt, s, 0xFFFF, 0x1100, word(1), 4)); t = micros(); FAILS(L(recvfrom, s, buf, 256, 0, 0, 0), 35); CHECK(took(t, 0));
    CHECK(!L(setsockopt, s, 0xFFFF, 0x1100, word(0), 4)); CHECK(!L(setsockopt, s, 0xFFFF, 0x1006, times(0, 0), 16)); t = micros(); go(c, 2, [&](Ppu& c, int me) { if (me) { Sleep(60); CHECK(!L(socketclose, s)); } else FAILS(L(recvfrom, s, buf, 256, 0, 0, 0), 9); }); CHECK(took(t, 60000));
    s = (u32)L(socket, 2, 1, 0); FAILS(L(accept, s, 0, 0), 22); CHECK(!L(listen, s, 2)); CHECK(!L(setsockopt, s, 0xFFFF, 0x1006, times(0, 40000), 16)); t = micros(); FAILS(L(accept, s, 0, 0), 35); CHECK(took(t, 40000)); r = set_of({ s }); go(c, 2, [&](Ppu& c, int me) { if (me) { Sleep(50); CHECK(!L(socketclose, s)); } else FAILS(L(socketselect, s + 1, r, 0, 0, 0), 9); });
}
static Test t2("netwaits", waits);

static void home(Ppu& c) {  // 127.0.0.1 works, in memory
    u32 buf = mem(256), who = mem(16), len = word(16), a = (u32)L(socket, 2, 2, 0), b = (u32)L(socket, 2, 2, 0); CHECK(!L(bind, a, addr(HOME, 4000), 16)); CHECK(!L(bind, b, addr(0, 4001), 16));
    strcpy(text(g, buf), "first"); CHECK(L(sendto, a, buf, 5, 0, addr(HOME, 4001), 16) == 5); strcpy(text(g, buf), "second"); CHECK(L(sendto, a, buf, 6, 0, addr(HOME, 4001), 16) == 6); u32 r = set_of({ b }); CHECK(L(socketselect, b + 1, r, 0, 0, 0) == 1 && in_set(r, b));
    memset(g + buf, 0, 16); CHECK(L(recvfrom, b, buf, 3, 2, who, len) == 3 && !strcmp(text(g, buf), "fir")); CHECK(L(recvfrom, b, buf, 256, 0, who, len) == 5 && !strncmp(text(g, buf), "first", 5)); CHECK(ld16(g + who + 2) == 4000 && rd(who + 4) == HOME); CHECK(L(recvfrom, b, buf, 3, 0, 0, 0) == 3 && !strncmp(text(g, buf), "sec", 3)); FAILS(L(recv, b, buf, 256, 0x80), 35);
    {   // the same with headers: two pieces out, three pieces in, and nothing there
        while ((s32)L(recv, b, buf, 256, 0x80) > 0) {} const u32 h = mem(48), v = mem(48), d = mem(64), from = mem(16); memset(g + h, 0, 48); memset(g + v, 0, 48); memcpy(g + d, "onetwo..", 8);
        st32(g + h + 4, addr(HOME, 4001)); st32(g + h + 8, 16); st32(g + h + 0x14, v); st32(g + h + 0x18, 2); st32(g + v + 4, d); st32(g + v + 12, 3); st32(g + v + 20, d + 3); st32(g + v + 28, 3); CHECK(L(sendmsg, a, h, 0) == 6);
        memset(g + d + 16, 0xEE, 48); st32(g + h + 4, from); st32(g + h + 8, 16); st32(g + h + 0x28, 9); st32(g + h + 0x18, 3); st32(g + v + 4, d + 16); st32(g + v + 12, 1); st32(g + v + 20, d + 24); st32(g + v + 28, 2); st32(g + v + 36, d + 32); st32(g + v + 44, 10); CHECK(L(recvmsg, b, h, 0) == 6);
        CHECK(g[d + 16] == 'o' && g[d + 17] == 0xEE && !memcmp(g + d + 24, "ne\xEE", 3) && !memcmp(g + d + 32, "two\xEE", 4)); CHECK(ld16(g + from + 2) == 4000 && rd(from + 4) == HOME && rd(h + 8) == 16 && !rd(h + 0x28));
        CHECK(L(recvmsg, b, h, 0x80) == 0xFFFFFFFF80010223ull && err(c) == 35); st32(g + h + 0x18, 1); st32(g + v + 4, 0); CHECK(L(recvmsg, b, h, 0x80) == 0xFFFFFFFF8001020Eull && err(c) == 14); st32(g + v + 4, d + 16); st32(g + v + 12, 64); st32(g + h + 4, addr(HOME, 4001)); st32(g + h + 8, 16); CHECK(L(sendmsg, a, h, 0) == 64); CHECK(L(recv, b, buf, 256, 0) == 64);
    }
    CHECK(L(sendto, a, buf, 5, 0, addr(HOME, 4999), 16) == 5);        // nobody there: only a connected socket hears of it
    CHECK(!L(connect, a, addr(HOME, 4999), 16)); CHECK(L(send, a, buf, 5, 0) == 5); FAILS(L(recv, a, buf, 5, 0), 61); FAILS(L(sendto, a, buf, 5, 0, addr(HOME, 4001), 16), 56);
    u32 host = (u32)L(socket, 2, 1, 0), s = (u32)L(socket, 2, 1, 0); FAILS(L(connect, s, addr(HOME, 4100), 16), 61); CHECK(!L(bind, host, addr(0, 4100), 16)); CHECK(!L(listen, host, 1)); CHECK(!L(connect, s, addr(HOME, 4100), 16)); FAILS(L(connect, s, addr(HOME, 4100), 16), 56); u32 late = (u32)L(socket, 2, 1, 0); FAILS(L(connect, late, addr(HOME, 4100), 16), 61); u32 n = (u32)L(accept, host, who, len); CHECK(n < 1024 && rd(who + 4) == HOME);
    static constexpr u32 SIZE = 300000; u32 from = mem(SIZE), to = mem(SIZE); for (u32 i = 0; i < SIZE; i++) g[from + i] = (u8)(i * 7 + i / 251);   // more than fits at once
    go(c, 2, [&](Ppu& c, int me) { if (me) CHECK(L(send, s, from, SIZE, 0) == SIZE); else for (u32 at = 0; at < SIZE;) { u64 k = L(recv, n, to + at, std::min(SIZE - at, 7001u), 0); if (!k || k == ~0ull) { CHECK(false); break; } at += (u32)k; } }); CHECK(!memcmp(g + from, g + to, SIZE));
    CHECK(!L(shutdown, s, 1)); FAILS(L(send, s, buf, 1, 0), 32); CHECK(L(recv, n, buf, 9, 0) == 0); CHECK(L(send, n, buf, 5, 0) == 5); CHECK(!L(socketclose, n)); CHECK(L(recv, s, buf, 9, 0) == 5); CHECK(L(recv, s, buf, 9, 0) == 0); FAILS(L(shutdown, host, 2), 57); FAILS(L(shutdown, s, 3), 22); CHECK(!L(sys_net_finalize_network));
}
static Test t3("nethome", home);

static void addresses(Ppu& c) {
    u32 o = mem(16), b = mem(32); struct { const char* s; u64 ok; u32 ip; } k[] = { { "1.2.3.4", 1, 0x01020304 }, { "255.255.255.255", 1, ~0u }, { "0.0.0.0", 1, 0 }, { "10.1", 1, 0x0A000001 }, { "10.1.258", 1, 0x0A010102 }, { "0x7f.0.0.010", 1, 0x7F000008 }, { "16909060", 1, 0x01020304 }, { "1.2.3.4 x", 1, 0x01020304 },
        { "", 0, 0 }, { "1.2.3.256", 0, 0 }, { "256.1.1.1", 0, 0 }, { "1.2.3.4.5", 0, 0 }, { "1.2.3.", 0, 0 }, { "1.2.3.4x", 0, 0 }, { "a.b", 0, 0 }, { "09.1.1.1", 0, 0 }, { "0x", 0, 0 }, { "4294967296", 0, 0 }, { "1.16777216", 0, 0 }, { "play.example.com", 0, 0 }, { "-1", 0, 0 } };
    for (auto& x : k) { u32 s = str(x.s); st32(g + o, 0xDEADBEEF); bool ok = L(inet_aton, s, o) == x.ok && rd(o) == (x.ok ? x.ip : 0xDEADBEEF) && L(inet_addr, s) == (x.ok ? x.ip : 0xFFFFFFFFull); if (!ok) printf("  '%s'\n", x.s); CHECK(ok); }
    CHECK(L(inet_aton, str("1.2.3.4"), 0) == 1); CHECK(L(inet_ntop, 2, addr(0xC0A800FE, 0) + 4, b, 16) == b && !strcmp(text(g, b), "192.168.0.254")); CHECK(L(inet_ntop, 2, addr(~0u, 0) + 4, b, 16) == b && !strcmp(text(g, b), "255.255.255.255")); CHECK(!L(inet_ntop, 2, addr(~0u, 0) + 4, b, 15)); CHECK(err(c) == 28); CHECK(!L(inet_ntop, 24, b, b, 64)); CHECK(err(c) == 47);
    CHECK(!L(gethostbyname, str("play.example.com"))); CHECK(err(c) == 51); u32 h = (u32)L(gethostbyname, str("1.2.3.4")); CHECK(h && !strcmp(text(g, rd(h)), "1.2.3.4") && rd(h + 8) == 2 && rd(h + 12) == 4 && rd(rd(rd(h + 16))) == 0x01020304 && !rd(rd(h + 16) + 4) && !rd(rd(h + 4)));
}
static Test t4("addresses", addresses);

struct Heard { u64 a, b, user, at; u32 thread; }; static std::vector<Heard> heard;
static u64 hear(Ppu& c, u8*) { heard.push_back({ c.r[3], c.r[4], c.r[5], micros(), self(c).id }); return 0; }
static void listen_for(Ppu& c, u64 us) { for (u64 end = micros() + us; micros() < end; Sleep(1)) { L(cellSysutilCheckCallback); } }
static constexpr u64 CTL = 0xFFFFFFFF80130100ull, UPD = 0xFFFFFFFF8002CC00ull;
static void state(Ppu& c) {
    u32 p = mem(64); CHECK(L(cellNetCtlGetState, p) == CTL + 1); CHECK(L(cellNetCtlGetInfo, 4, p) == CTL + 1); CHECK(L(cellNetCtlGetNatInfo, p) == CTL + 1);
    for (int i = 0; i < 3; i++) { CHECK(!L(cellNetCtlInit)); CHECK(L(cellNetCtlInit) == CTL + 2); st32(g + p, 7); CHECK(!L(cellNetCtlGetState, p)); CHECK(!rd(p)); CHECK(!L(cellNetCtlTerm)); }   // the game's thread goes round like this for ever
    CHECK(!L(cellNetCtlInit)); st32(g + p, 7); CHECK(!L(cellNetCtlGetInfo, 4, p)); CHECK(!rd(p)); CHECK(!L(cellNetCtlGetInfo, 2, p)); CHECK(g[p] == 2); CHECK(L(cellNetCtlGetInfo, 4, 0) == CTL + 7); CHECK(L(cellNetCtlGetState, 0) == CTL + 7); for (u32 i : { 13, 16, 17, 18, 19, 20, 24 }) CHECK(L(cellNetCtlGetInfo, i, p) == CTL + 8); CHECK(L(cellNetCtlGetInfo, 6, p) == CTL + 9); for (u32 i : { 0, 25 }) CHECK(L(cellNetCtlGetInfo, i, p) == CTL + 6);
    st32(g + p, 20); CHECK(L(cellNetCtlGetNatInfo, p) == CTL + 8); st32(g + p, 12); CHECK(L(cellNetCtlGetNatInfo, p) == CTL + 0xB);
    // the start dialog, as the game's log-in goes through it (293CF0): load, 0x801, 0x802, unload with the result, 0x803
    u32 d = native_descriptor(hear); heard.clear(); CHECK(!L(cellSysutilRegisterCallback, 1, d, 0x55)); st32(g + p, 12); st32(g + p + 4, 1); st32(g + p + 8, 0); u32 r = mem(8); st32(g + r, 8); st32(g + r + 4, 0);
    CHECK(L(cellNetCtlNetStartDialogUnloadAsync, r) == 0xFFFFFFFF8002B106ull); CHECK(!L(cellNetCtlNetStartDialogLoadAsync, p)); CHECK(L(cellNetCtlNetStartDialogLoadAsync, p) == 0xFFFFFFFF8002B105ull); CHECK(heard.empty()); u64 t = micros(); listen_for(c, 700000); CHECK(heard.size() == 2 && heard[0].a == 0x801 && heard[1].a == 0x802 && heard[1].user == 0x55 && heard[1].at - t >= 500000 && heard[1].thread == self(c).id);
    CHECK(!L(cellNetCtlNetStartDialogUnloadAsync, r)); CHECK(rd(r + 4) == 0x80130182); listen_for(c, 30000); CHECK(heard.size() == 3 && heard[2].a == 0x803); CHECK(L(cellNetCtlNetStartDialogUnloadAsync, r) == 0xFFFFFFFF8002B106ull);
    st32(g + p, 11); CHECK(L(cellNetCtlNetStartDialogLoadAsync, p) == CTL + 0xB); st32(g + p, 12); st32(g + p + 4, 2); CHECK(L(cellNetCtlNetStartDialogLoadAsync, p) == CTL + 0xA); CHECK(L(cellNetCtlNetStartDialogLoadAsync, 0) == CTL + 7); st32(g + r, 4); CHECK(L(cellNetCtlNetStartDialogUnloadAsync, r) == CTL + 0xB); CHECK(!L(cellSysutilUnregisterCallback, 1)); CHECK(!L(cellNetCtlTerm)); CHECK(L(cellNetCtlNetStartDialogLoadAsync, p) == CTL + 1);
    CHECK(!L(cellSysutilRegisterCallback, 1, d, 0)); st32(g + p, 12); st32(g + p + 4, 1); heard.clear(); CHECK(!L(cellNetCtlInit) && !L(cellNetCtlNetStartDialogLoadAsync, p) && !L(cellNetCtlTerm)); listen_for(c, 560000); CHECK(heard.empty()); CHECK(!L(cellNetCtlInit) && !L(cellNetCtlNetStartDialogLoadAsync, p) && !L(cellNetCtlTerm) && !L(cellSysutilUnregisterCallback, 1));   // ended while the dialog is open: it is gone
    // is there a newer version (the same function, states 0xB to 0x13)
    heard.clear(); CHECK(L(cellGameUpdateTerm) == UPD + 1); CHECK(L(cellGameUpdateCheckStartWithoutDialogAsync, d, 1) == UPD + 1); CHECK(!L(cellGameUpdateInit)); CHECK(L(cellGameUpdateInit) == UPD + 2); CHECK(L(cellGameUpdateCheckStartWithoutDialogAsync, 0, 1) == UPD + 3); CHECK(L(cellGameUpdateCheckFinishAsync, d, 1) == UPD + 8);
    CHECK(!L(cellGameUpdateCheckStartWithoutDialogAsync, d, 0x66)); CHECK(L(cellGameUpdateCheckStartWithoutDialogAsync, d, 0x66) == UPD + 7); CHECK(heard.empty()); listen_for(c, 260000); CHECK(heard.size() == 1 && heard[0].a == 3 && heard[0].b == 0xFFFFFFFF80130182ull && heard[0].user == 0x66);
    st32(g + p, 8); st32(g + p + 4, ~0u); CHECK(!L(cellGameUpdateCheckStartAsync, p, d, 0x77)); CHECK(L(cellGameUpdateCheckFinishAsync, d, 0x78) == UPD + 7); listen_for(c, 560000); CHECK(heard.size() == 2 && heard[1].a == 3 && heard[1].user == 0x77); CHECK(L(cellGameUpdateCheckStartAsync, p, d, 0x77) == UPD + 7); CHECK(!L(cellGameUpdateCheckFinishAsync, d, 0x78)); listen_for(c, 150000); CHECK(heard.size() == 3 && heard[2].a == 5 && !heard[2].b && heard[2].user == 0x78);
    st32(g + p, 4); CHECK(L(cellGameUpdateCheckStartAsync, p, d, 0) == UPD + 4); CHECK(!L(cellGameUpdateCheckStartWithoutDialogAsync, d, 0x66)); CHECK(!L(cellGameUpdateTerm)); listen_for(c, 260000); CHECK(heard.size() == 3);   // ended meanwhile: nothing comes any more
    // the newer calls hand over a block instead of two numbers
    auto told = [&](u32 status, u32 error) { return heard.size() == 1 && rd((u32)heard[0].a) == status && rd((u32)heard[0].a + 4) == error && heard[0].b == 0x66; }; heard.clear(); CHECK(L(cellGameUpdateCheckStartWithoutDialogAsyncEx, d, 0x66) == UPD + 1); CHECK(!L(cellGameUpdateInit)); CHECK(!L(cellGameUpdateCheckStartWithoutDialogAsyncEx, d, 0x66)); CHECK(L(cellGameUpdateCheckStartWithoutDialogAsyncEx, d, 0x66) == UPD + 7); listen_for(c, 260000); CHECK(told(3, 0x80130182)); heard.clear();
    st32(g + p, 8); CHECK(!L(cellGameUpdateCheckStartAsyncEx, p, d, 0x66)); listen_for(c, 560000); CHECK(told(3, 0x80130182)); heard.clear(); CHECK(!L(cellGameUpdateCheckFinishAsyncEx, d, 0x66)); listen_for(c, 150000); CHECK(told(5, 0)); CHECK(!L(cellGameUpdateTerm));
}
static Test t5("netstate", state);
static void aborts(Ppu& c) { u32 s = (u32)L(socket, 2, 2, 0); CHECK((s32)s > 0); CHECK(!L(sys_net_abort_socket, s, 0)); CHECK(!L(sys_net_abort_resolver, 1, 0)); CHECK(rd((u32)L(_sys_net_h_errno_loc)) == 1); CHECK(!L(socketclose, s)); CHECK((s64)L(sys_net_abort_socket, s, 0) < 0); }
static Test t5b("netabort", aborts);

static void shop(Ppu& c) {
    constexpr u64 H = 0xFFFFFFFF80710000ull, X = 0xFFFFFFFF80740000ull; u32 b = mem(64), n = word(0); CHECK(L(cellSslEnd) == X + 1); CHECK(!L(cellSslInit, b, 64)); CHECK(L(cellSslInit, b, 64) == X + 2); CHECK(!L(cellHttpInit, b, 64)); CHECK(L(cellHttpInit, b, 64) == H + 1); CHECK(L(cellHttpInit, 0, 64) == H + 4); CHECK(!L(cellHttpInitCookie, b, 64)); CHECK(L(cellHttpInitCookie, b, 64) == H + 1); CHECK(L(cellHttpInitCookie, b, 0) == H + 4);
    CHECK(!L(cellSslCertificateLoader, 0x20, 0, 0, n)); CHECK(rd(n) == 1); st32(g + b, ~0u); CHECK(!L(cellSslCertificateLoader, 0x20, b, 64, 0)); CHECK(!g[b] && g[b + 1] == 0xFF); CHECK(L(cellSslCertificateLoader, 0x20, 0, 0, 0) == X + 4); CHECK(!L(cellHttpsInit, 1, b)); CHECK(L(cellHttpsInit, 1, b) == H + 1);
    CHECK(!L(cellHttpsEnd)); CHECK(!L(cellHttpEndCookie)); CHECK(!L(cellHttpEnd)); CHECK(!L(cellSslEnd)); CHECK(L(cellHttpsEnd) == H + 2); CHECK(L(cellHttpEndCookie) == H + 2); CHECK(L(cellHttpEnd) == H + 2); CHECK(L(cellSslInit, 0, 64) == X + 4);
}
static Test t6("shop", shop);

static u32 voice_port(Ppu& c, u32 kind, u32 extra) { u32 p = mem(32), id = word(0); memset(g + p, 0, 32); st32(g + p, kind); st16(g + p + 4, 100); st32(g + p + 8, 0x3F800000); st32(g + p + 12, extra); CHECK(!L(cellVoiceCreatePort, id, p)); CHECK(rd(id)); return rd(id); }
static void voice(Ppu& c) {  // the game's order (244F00, 24482C, 2452B4)
    constexpr u64 V = 0xFFFFFFFF80310800ull; u32 id = mem(4), key = mem(8), ev = mem(32), info = mem(32), size = word(0), data = mem(2048), edges = mem(16); CHECK(L(cellVoiceStart) == V + 1); CHECK(L(cellVoiceEnd) == V + 1); CHECK(L(cellVoiceGetPortInfo, 1, info) == V + 1);
    for (int round = 0; round < 3; round++) {
        CHECK(L(cellVoiceInit, 0) == V + 5); CHECK(!L(cellVoiceInit, info)); CHECK(L(cellVoiceInit, info) == V + 2); CHECK(!L(cellVoiceCreateNotifyEventQueue, id, key)); u64 k = ld64(g + key); u32 q = rd(id); CHECK(event_queue_by_key(k) == q); CHECK(L(cellVoiceSetNotifyEventQueue, 1234, 1) == V + 0xF); CHECK(!L(cellVoiceSetNotifyEventQueue, k, 1));
        u32 mic = voice_port(c, 0, 0), headset = voice_port(c, 5, 0), net = voice_port(c, 4, 7300), in = voice_port(c, 2, 7300); CHECK(std::set<u32>({ mic, headset, net, in }).size() == 4); u32 p = mem(32); memset(g + p, 0, 32); st32(g + p, 6); CHECK(L(cellVoiceCreatePort, info, p) == V + 5); st32(g + p, 4); st32(g + p + 12, 7000); CHECK(L(cellVoiceCreatePort, info, p) == V + 5);
        CHECK(!L(cellVoiceConnectIPortToOPort, mic, net)); CHECK(!L(cellVoiceConnectIPortToOPort, in, headset)); CHECK(!L(cellVoiceConnectIPortToOPort, mic, headset)); CHECK(L(cellVoiceConnectIPortToOPort, net, mic) == V + 7); CHECK(L(cellVoiceConnectIPortToOPort, 0, net) == V + 7); CHECK(L(cellVoiceGetPortInfo, net, info) == V + 0xB); CHECK(L(cellVoiceReadFromOPort, net, data, size) == V + 0xB);
        CHECK(!L(cellVoiceStart)); CHECK(!L(cellVoiceStart)); CHECK(!S(130, q, ev, 32000)); CHECK(c.r[4] == 1 && c.r[5] == 8 && !c.r[6]); CHECK(S(130, q, ev, 32000) == ETIMEDOUT_);   // told once, then quiet
        st32(g + info + 12, edges); CHECK(!L(cellVoiceGetPortInfo, headset, info)); CHECK(rd(info) == 5 && rd(info + 4) == 3 && ld16(g + info + 8) == 2 && rd(edges) == in && rd(edges + 4) == mic && !rd(info + 16)); st32(g + info + 12, 0); CHECK(!L(cellVoiceGetPortInfo, net, info)); CHECK(!rd(info + 16));
        st32(g + size, 60); CHECK(!L(cellVoiceReadFromOPort, net, data, size)); CHECK(!rd(size)); CHECK(L(cellVoiceReadFromOPort, in, data, size) == V + 7);
        CHECK(!L(cellVoiceGetPortInfo, in, info)); CHECK(rd(info + 16) >= 60); st32(g + size, 60); CHECK(!L(cellVoiceWriteToIPort, in, data, size)); CHECK(rd(size) == 60); st32(g + size, 5000); CHECK(!L(cellVoiceWriteToIPort, in, data, size)); CHECK(rd(size) == rd(info + 16)); CHECK(L(cellVoiceWriteToIPort, mic, data, size) == V + 7); CHECK(L(cellVoiceWriteToIPort, net, data, size) == V + 7); CHECK(L(cellVoiceWriteToIPort, in, 0, size) == V + 5);
        CHECK(!L(cellVoiceResetPort, net)); CHECK(L(cellVoiceResetPort, 0) == V + 7); CHECK(!L(cellVoiceStop)); CHECK(!S(130, q, ev, 32000)); CHECK(c.r[5] == 16); CHECK(!L(cellVoiceDisconnectIPortFromOPort, mic, net)); CHECK(L(cellVoiceDisconnectIPortFromOPort, mic, net) == V + 7);
        CHECK(!L(cellVoiceDeletePort, mic)); CHECK(L(cellVoiceDeletePort, mic) == V + 7); CHECK(!L(cellVoiceStart)); CHECK(!L(cellVoiceGetPortInfo, headset, info)); CHECK(ld16(g + info + 8) == 1);
        CHECK(!L(cellVoiceRemoveNotifyEventQueue, k)); CHECK(L(cellVoiceRemoveNotifyEventQueue, k) == V + 0xF); CHECK(!S(129, q, 1)); CHECK(!L(cellVoiceEnd));
    }
    // ten queues at most, 128 ports at most
    CHECK(!L(cellVoiceInit, info)); u32 q[10]; for (u32& x : q) { CHECK(!L(cellVoiceCreateNotifyEventQueue, id, key)); x = rd(id); } CHECK(L(cellVoiceCreateNotifyEventQueue, id, key) == V + 0xF); for (u32 x : q) CHECK(!S(129, x, 1));
    std::set<u32> all; for (int i = 0; i < 128; i++) all.insert(voice_port(c, 5, 0)); CHECK(all.size() == 128); memset(g + info, 0, 32); CHECK(L(cellVoiceCreatePort, id, info) == V + 8); CHECK(!L(cellVoiceEnd)); CHECK(!L(cellVoiceInit, info)); voice_port(c, 0, 0); CHECK(!L(cellVoiceEnd));
}
static Test t7("voice", voice);

static u32 ucs(std::initializer_list<u32> x) { u32 a = mem((u32)x.size() * 2 + 2), i = 0; for (u32 v : x) st16(g + a + 2 * i++, v); return a; }
static void l10n(Ppu& c) {
    u32 sl = mem(4), dl = mem(4), out = mem(0x40000);
    // every character that 16 bits hold goes there and back
    u32 all = mem(0x20000), n = 0, back = mem(0x20000); for (u32 x = 0; x < 0x10000; x++) if ((x & 0xF800) != 0xD800) st16(g + all + 2 * n++, x);
    st32(g + sl, n); st32(g + dl, 0); CHECK(!L(UCS2stoUTF8s, all, sl, 0, dl)); u32 bytes = rd(dl); CHECK(bytes == 0x80 + 0x780 * 2 + (0xF800 - 0x800) * 3); st32(g + dl, bytes); CHECK(!L(UCS2stoUTF8s, all, sl, out, dl)); CHECK(rd(sl) == n && rd(dl) == bytes);
    st32(g + sl, bytes); st32(g + dl, 1); CHECK(!L(UTF8stoUCS2s, out, sl, 0, dl)); CHECK(rd(dl) == n); CHECK(!L(UTF8stoUCS2s, out, sl, back, dl)); CHECK(rd(dl) == n && rd(sl) == bytes && !memcmp(g + all, g + back, 2 * n));
    // zeros are characters, nothing is added behind the end, no length means nothing to do
    u32 t = mem(16); memcpy(g + t, "a\0\xC3\xA4\xE2\x82\xAC", 7); memset(g + out, 0xEE, 32); st32(g + sl, 7); st32(g + dl, 16); CHECK(!L(UTF8stoUCS2s, t, sl, out, dl)); CHECK(rd(dl) == 4 && ld16(g + out) == 'a' && !ld16(g + out + 2) && ld16(g + out + 4) == 0xE4 && ld16(g + out + 6) == 0x20AC && ld16(g + out + 8) == 0xEEEE); st32(g + sl, 0); st32(g + dl, 5); CHECK(!L(UTF8stoUCS2s, t, sl, out, dl)); CHECK(!rd(dl)); st32(g + dl, 5); CHECK(!L(UCS2stoUTF8s, t, sl, out, dl)); CHECK(!rd(dl));
    // no room: what is written and what is left
    st32(g + sl, 7); st32(g + dl, 3); CHECK(L(UTF8stoUCS2s, t, sl, out, dl) == 2); CHECK(rd(dl) == 3 && rd(sl) == 3); u32 w = ucs({ 'a', 0xE4, 0x20AC, 'b' }); memset(g + out, 0xEE, 32); st32(g + sl, 4); st32(g + dl, 5); CHECK(L(UCS2stoUTF8s, w, sl, out, dl) == 2); CHECK(rd(dl) == 3 && rd(sl) == 2 && !memcmp(g + out, "a\xC3\xA4\xEE", 4)); st32(g + sl, 4); st32(g + dl, 7); CHECK(!L(UCS2stoUTF8s, w, sl, out, dl)); CHECK(rd(dl) == 7);
    // what is not text: one good character, then this
    for (const char* x : { "\x80", "\xBF", "\xC0\x80", "\xC1\xBF", "\xC3", "\xC3" "a", "\xE0\x9F\xBF", "\xE2\x82", "\xE2\x82" "a", "\xE2" "a\x80", "\xED\xA0\x80", "\xED\xBF\xBF", "\xF0\x9F\x98\x80", "\xF8\x80\x80\x80", "\xFE", "\xFF" }) {
        u32 s = str((std::string("z") + x).c_str()), len = (u32)strlen(x); st32(g + sl, len + 1); st32(g + dl, 16); bool ok = L(UTF8stoUCS2s, s, sl, out, dl) == 1 && rd(sl) == len && rd(dl) == 1; if (!ok) printf("  %02X %02X\n", (u8)x[0], (u8)x[1]); CHECK(ok); st32(g + sl, len + 1); CHECK(L(UTF8stoUCS2s, s, sl, 0, dl) == 1); }
    memcpy(g + t, "\xE2\x82\xAC", 3); st32(g + sl, 2); st32(g + dl, 16); CHECK(L(UTF8stoUCS2s, t, sl, out, dl) == 1); CHECK(rd(sl) == 2 && !rd(dl));   // cut off, though the rest stands behind the end
    for (u32 x : { 0xD800u, 0xDBFFu, 0xDC00u, 0xDFFFu }) { u32 s = ucs({ 'z', x, 'y' }); st32(g + sl, 3); st32(g + dl, 16); CHECK(L(UCS2stoUTF8s, s, sl, out, dl) == 1); CHECK(rd(sl) == 2 && rd(dl) == 1); }
}
static Test t8("l10n", l10n);

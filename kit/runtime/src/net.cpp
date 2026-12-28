// The network of a console whose cable is not plugged in: sys_net's sockets, cellNetCtl with cellGameUpdate, cellHttp and cellSsl.
// No socket of the PC is ever opened. What would leave the console fails at once with ENETUNREACH, because without a cable there is no address and no route;
// 127.x.x.x is the console itself and works, all in memory. The game uses sockets only through its online library, which it starts
// when cellNetCtl says that there is an address (28AF50), so in local play none is made.
#include "rt.h"
#include <algorithm>
namespace tmx::rt {
// ---- sys_net: error numbers as in BSD (the game's own table at 73EF98 agrees), one per thread in the part of its storage that belongs to the system
enum NetError : u32 {
    N_BADF = 9, N_ACCES = 13, N_FAULT = 14, N_INVAL = 22, N_MFILE = 24, N_NOSPC = 28, N_PIPE = 32, N_AGAIN = 35, N_DESTADDRREQ = 39, N_MSGSIZE = 40, N_PROTOTYPE = 41, N_NOPROTOOPT = 42, N_PROTONOSUPPORT = 43,
    N_OPNOTSUPP = 45, N_AFNOSUPPORT = 47, N_ADDRINUSE = 48, N_ADDRNOTAVAIL = 49, N_NETUNREACH = 51, N_CONNRESET = 54, N_ISCONN = 56, N_NOTCONN = 57, N_CONNREFUSED = 61 };
enum : u32 { STREAM = 1, DGRAM = 2, RAW = 3, DGRAM_P2P = 6, STREAM_P2P = 10, SOCKET_LEVEL = 0xFFFF, PEEK = 2, WAITALL = 0x40, DONTWAIT = 0x80, REUSEADDR = 4, BROADCAST = 0x20, REUSEPORT = 0x200, SNDTIMEO = 0x1005, RCVTIMEO = 0x1006, LAST_ERROR = 0x1007, KIND = 0x1008, NONBLOCKING = 0x1100, FULL = 65536 };
static u32 errno_at(Ppu& c) { return (u32)c.r[13] - 0x7030 + 0x2C; }
static u64 fail(Ppu& c, u32 error) { st32(g + errno_at(c), error); return ~0ull; }
LIB(_sys_net_errno_loc) { return errno_at(c); }

namespace {   // names of this file only
struct Packet { u32 ip, port; std::string data; };
struct Socket {
    u32 kind, ip = 0, port = 0, to_ip = 0, to_port = 0, error = 0; bool connected = false, listening = false, ended = false, no_read = false, no_write = false, closed = false; size_t backlog = 0;
    std::deque<Packet> in; std::string bytes; std::deque<std::shared_ptr<Socket>> pending; std::shared_ptr<Socket> peer; std::map<u32, std::string> options;   // `ended`: nothing more will come from the other side
    bool stream() const { return kind == STREAM || kind == STREAM_P2P; }
    u32 option(u32 name) const { auto i = options.find(name); return i == options.end() ? 0 : (u32)ld32((const u8*)i->second.data()); }
    u64 patience(u32 name) const { auto i = options.find(name); if (i == options.end()) return 0; const u8* p = (const u8*)i->second.data(); return ld64(p) * 1000000 + ld64(p + 8); }   // microseconds, 0 = for ever
    bool readable() const { return !in.empty() || !bytes.empty() || !pending.empty() || ended || no_read || error; }
    bool writable() const { return !stream() || no_write || error || (connected && (ended || (peer && peer->bytes.size() < FULL))); }
};
using Sock = std::shared_ptr<Socket>;
struct Net { Net(); ~Net(); };
struct Later { u64 due; std::function<void(Ppu&)> f; };
}
static SRWLOCK net_lock = SRWLOCK_INIT; static CONDITION_VARIABLE changed = CONDITION_VARIABLE_INIT; static std::map<u32, Sock> sockets; static u32 next_port = 49152;
Net::Net() { AcquireSRWLockExclusive(&net_lock); } Net::~Net() { ReleaseSRWLockExclusive(&net_lock); }
#define SOCKET(s) Net hold; Sock s = find(A(0)); if (!s) return fail(c, N_BADF)
static Sock find(u32 fd) { auto i = sockets.find(fd); return i == sockets.end() ? nullptr : i->second; }
static u32 add(Sock s) { u32 fd = 24; while (sockets.count(fd)) fd++; if (fd >= 1024) return 0; sockets[fd] = std::move(s); return fd; }   // below 1024: the game keeps them in bit fields of that size
template <class F> static void wait_until(Ppu& c, u32 fd, u64 end, F ready) { Thread& t = self(c); t.on = fd; t.doing = "socket"; while (!ready() && !(end && micros() >= end)) SleepConditionVariableSRW(&changed, &net_lock, millis_until(end), 0); t.doing = nullptr; }
static bool own(u32 ip) { return ip >> 24 == 127; }
static bool taken(const Socket& s, u32 ip, u32 port) {
    for (auto& [_, o] : sockets) { if (o->port != port || o->stream() != s.stream() || o->peer || (o->ip && ip && o->ip != ip) || (o->option(REUSEPORT) && s.option(REUSEPORT)) || (s.option(REUSEADDR) && o->ip != ip)) continue; return true; } return false;
}
static void name(Socket& s) { while (!s.port) { u32 p = next_port++; if (next_port > 65535) next_port = 49152; if (!taken(s, s.ip, p)) s.port = p; } }
static u32 address(u8* m, u32 at, u32 size, u32& ip, u32& port) { if (!at) return N_FAULT; if (size < 16) return N_INVAL; if (m[at + 1] != 2) return N_AFNOSUPPORT; ip = (u32)ld32(m + at + 4); port = (u32)ld16(m + at + 2); return 0; }   // { length(8), family(8), port, address, 8 bytes }
static void put_address(u8* m, u32 at, u32 size_at, u32 ip, u32 port) { if (!at || !size_at) return; u8 b[16]{ 16, 2 }; st16(b + 2, port); st32(b + 4, ip); memcpy(m + at, b, std::min<u32>((u32)ld32(m + size_at), 16)); st32(m + size_at, 16); }
static u32 unreachable(const Socket& s, u32 ip, u32 port) {
    static bool told; if (!told) { told = true; log("sockets: %u.%u.%u.%u port %u cannot be reached, there is no network", ip >> 24, ip >> 16 & 255, ip >> 8 & 255, ip & 255, port); }
    if (own(ip)) stop("a socket of kind %u speaks to the console itself, which is not written", s.kind); return N_NETUNREACH;
}
static void close_socket(const Sock& s) {
    s->closed = true; if (s->peer) { s->peer->ended = true; s->peer->peer = nullptr; s->peer = nullptr; } for (auto& p : s->pending) if (p->peer) { p->peer->ended = true; p->peer->error = N_CONNRESET; p->peer->peer = nullptr; p->peer = nullptr; } s->pending.clear(); WakeAllConditionVariable(&changed);
}

LIB(sys_net_initialize_network_ex) { log("network library starts with %X bytes, no cable", (u32)ld32(m + A(0) + 4)); return OK; }   // { memory*, size, flags }
LIB(sys_net_finalize_network) { Net hold; for (auto& [_, s] : sockets) close_socket(s); sockets.clear(); return OK; }
LIB(sys_net_free_thread_context) { return OK; }                         // (thread, flags): what the network library keeps for one thread; here that is nothing
LIB(sys_net_show_ifconfig) { log("GAME: lo0 127.0.0.1; eth0 no carrier"); return OK; }
LIB(socket) {
    u32 kind = A(1), protocol = A(2); if (A(0) != 2) return fail(c, N_AFNOSUPPORT); if (kind != STREAM && kind != DGRAM && kind != RAW && kind != DGRAM_P2P && kind != STREAM_P2P) return fail(c, N_PROTONOSUPPORT);
    if ((kind == STREAM && protocol && protocol != 6) || (kind == DGRAM && protocol && protocol != 17)) return fail(c, protocol == 6 || protocol == 17 ? N_PROTOTYPE : N_PROTONOSUPPORT);
    Net hold; auto s = std::make_shared<Socket>(); s->kind = kind; u32 fd = add(s); return fd ? fd : fail(c, N_MFILE);
}
LIB(socketclose) { SOCKET(s); sockets.erase(A(0)); close_socket(s); return OK; }
LIB(sys_net_abort_socket) { SOCKET(s); close_socket(s); return OK; }     // (socket, flags): whoever waits at it goes on with an error; the socket itself is still there until it is closed
LIB(sys_net_abort_resolver) { return OK; }                              // nobody ever waits for a name: each question is answered at once
LIB(_sys_net_h_errno_loc) { static u32 at = library_memory.take(16, 16); st32(m + at, 1); return at; }      // why a name was not found: 1, there is no such computer. One word for all threads, it never changes
LIB(bind) { u32 ip, port; SOCKET(s); if (u32 e = address(m, A(1), A(2), ip, port)) return fail(c, e); if (s->port) return fail(c, N_INVAL); if (ip && !own(ip)) return fail(c, N_ADDRNOTAVAIL); if (port && taken(*s, ip, port)) return fail(c, N_ADDRINUSE); s->ip = ip; s->port = port; name(*s); return OK; }
LIB(getsockname) { SOCKET(s); if (!A(1) || !A(2)) return fail(c, N_FAULT); put_address(m, A(1), A(2), s->ip, s->port); return OK; }
LIB(listen) { SOCKET(s); if (!s->stream()) return fail(c, N_OPNOTSUPP); if (s->connected) return fail(c, N_INVAL); name(*s); s->listening = true; s->backlog = std::clamp<s32>((s32)A(1), 1, 128); return OK; }
LIB(connect) {
    u32 ip, port; SOCKET(s); if (u32 e = address(m, A(1), A(2), ip, port)) return fail(c, e); if (s->listening) return fail(c, N_OPNOTSUPP); if (s->stream() && s->connected) return fail(c, N_ISCONN);
    if (!own(ip) || (s->kind != STREAM && s->kind != DGRAM)) return fail(c, unreachable(*s, ip, port)); if (!port) return fail(c, N_ADDRNOTAVAIL);
    if (s->kind == STREAM) {
        Sock host; for (auto& [_, o] : sockets) if (o->kind == STREAM && o->listening && o->port == port && (!o->ip || o->ip == ip)) host = o; if (!host || host->pending.size() >= host->backlog) return fail(c, N_CONNREFUSED);
        name(*s); if (!s->ip) s->ip = 0x7F000001; auto n = std::make_shared<Socket>(); n->kind = STREAM; n->ip = ip; n->port = port; n->to_ip = s->ip; n->to_port = s->port; n->connected = true; n->options = host->options; n->peer = s; s->peer = n; s->bytes.clear(); s->ended = false; host->pending.push_back(n); WakeAllConditionVariable(&changed);
    } else name(*s);
    s->to_ip = ip; s->to_port = port; s->connected = true; return OK;
}
LIB(accept) {
    SOCKET(s); if (!s->listening) return fail(c, s->stream() ? N_INVAL : N_OPNOTSUPP); auto there = [&] { return !s->pending.empty() || s->closed; };
    if (!there()) { if (s->option(NONBLOCKING)) return fail(c, N_AGAIN); wait_until(c, A(0), deadline(s->patience(RCVTIMEO)), there); } if (s->closed) return fail(c, N_BADF); if (s->pending.empty()) return fail(c, N_AGAIN);
    Sock n = s->pending.front(); u32 fd = add(n); if (!fd) return fail(c, N_MFILE); s->pending.pop_front(); put_address(m, A(1), A(2), n->to_ip, n->to_port); return fd;
}
LIB(shutdown) {
    SOCKET(s); if (A(1) > 2) return fail(c, N_INVAL); if (!s->connected) return fail(c, N_NOTCONN); if (A(1) != 1) { s->no_read = true; s->bytes.clear(); s->in.clear(); } if (A(1) != 0) { s->no_write = true; if (s->peer) s->peer->ended = true; } WakeAllConditionVariable(&changed); return OK;
}

static u64 receive(Ppu& c, u8* m, u32 from, u32 from_size) {          // (socket, to*, size, flags)
    SOCKET(s); u32 size = A(2), flags = A(3); bool stream = s->stream(); if (stream && !s->connected) return fail(c, N_NOTCONN); if (size && !A(1)) return fail(c, N_FAULT); size_t want = std::min<size_t>(size, flags & WAITALL ? FULL : 1);
    auto there = [&] { return s->closed || s->error || s->no_read || (stream ? s->bytes.size() >= want || s->ended : !s->in.empty()); };
    if (!there() && !(flags & DONTWAIT) && !s->option(NONBLOCKING)) wait_until(c, A(0), deadline(s->patience(RCVTIMEO)), there);
    if (s->closed) return fail(c, N_BADF); if (s->error) { u32 e = s->error; s->error = 0; return fail(c, e); }
    if (stream) {
        if (s->bytes.empty()) return s->ended || s->no_read || !size ? 0 : fail(c, N_AGAIN); u32 n = (u32)std::min<size_t>(size, s->bytes.size()); memcpy(m + A(1), s->bytes.data(), n); put_address(m, from, from_size, s->to_ip, s->to_port); if (!(flags & PEEK)) { s->bytes.erase(0, n); WakeAllConditionVariable(&changed); } return n;
    }
    if (s->in.empty()) return s->no_read ? 0 : fail(c, N_AGAIN); Packet& p = s->in.front(); u32 n = (u32)std::min<size_t>(size, p.data.size()); memcpy(m + A(1), p.data.data(), n); put_address(m, from, from_size, p.ip, p.port); if (!(flags & PEEK)) s->in.pop_front(); return n;
}
LIB(recv) { return receive(c, m, 0, 0); }
LIB(recvfrom) { return receive(c, m, A(4), A(5)); }
static u64 transmit(Ppu& c, u8* m, u32 to, u32 to_size) {             // (socket, from*, size, flags)
    u32 ip = 0, port = 0; SOCKET(s); u32 size = A(2), done = 0; bool wait = !(A(3) & DONTWAIT) && !s->option(NONBLOCKING); if (size && !A(1)) return fail(c, N_FAULT); if (s->no_write) return fail(c, N_PIPE); if (s->error) { u32 e = s->error; s->error = 0; return fail(c, e); }
    if (s->stream()) {
        if (!s->connected) return fail(c, N_NOTCONN); auto there = [&] { return s->closed || s->no_write || !s->peer || s->peer->bytes.size() < FULL; }; u64 end = deadline(s->patience(SNDTIMEO));
        while (done < size) { if (!there() && wait) wait_until(c, A(0), end, there); if (s->closed) return fail(c, N_BADF); if (s->no_write || !s->peer) return done ? done : fail(c, N_PIPE); if (!there()) return done ? done : fail(c, N_AGAIN);
            u32 n = (u32)std::min<size_t>(size - done, FULL - s->peer->bytes.size()); if (!s->peer->no_read) s->peer->bytes.append(text(m, A(1) + done), n); done += n; WakeAllConditionVariable(&changed); } return done;
    }
    if (to) { if (u32 e = address(m, to, to_size, ip, port)) return fail(c, e); if (s->connected) return fail(c, N_ISCONN); } else { if (!s->connected) return fail(c, N_DESTADDRREQ); ip = s->to_ip; port = s->to_port; }
    if (size > 65507) return fail(c, N_MSGSIZE); if (ip == ~0u && !s->option(BROADCAST)) return fail(c, N_ACCES); if (!own(ip) || s->kind != DGRAM) return fail(c, unreachable(*s, ip, port)); if (!port) return fail(c, N_ADDRNOTAVAIL); name(*s); u32 me = s->ip ? s->ip : 0x7F000001;
    Sock o; for (auto& [_, x] : sockets) if (x->kind == DGRAM && x->port == port && (!x->ip || x->ip == ip) && (!x->connected || (x->to_ip == me && x->to_port == s->port))) o = x; if (!o) { if (s->connected) s->error = N_CONNREFUSED; return size; }   // nobody there: only a connected socket hears of it
    size_t held = 0; for (auto& p : o->in) held += p.data.size(); if (held + size <= FULL && !o->no_read) o->in.push_back({ me, s->port, std::string(text(m, A(1)), size) }); WakeAllConditionVariable(&changed); return size;   // no room: lost, as on a real network
}
LIB(send) { return transmit(c, m, 0, 0); }
LIB(sendto) { return transmit(c, m, A(4), A(5)); }
// The same with a header (socket, header*, flags): { -, address*, its length, -, -, pieces*, how many, -, -, control*, its length, flags }, 48 bytes, and pieces of 16: { -, place, -, length }. Read out of a game's program. Control data does not exist here: its length is set to 0.
// These two answer the error itself, 80010200 + its number, not -1 like the others: the game's program compares with 80010223 (nothing there yet) and takes everything else for a broken line, 2,000 times a second
static u64 message(Ppu& c, u8* m, bool out) {
    const u32 h = A(1); if (!h) return fail(c, N_FAULT); const u32 who = (u32)ld32(m + h + 4), list = (u32)ld32(m + h + 0x14), n = (u32)ld32(m + h + 0x18); if (n > 1024) return fail(c, N_MSGSIZE); if (n && !list) return fail(c, N_FAULT);
    u64 all = 0; for (u32 i = 0; i < n; i++) { const u32 k = (u32)ld32(m + list + 16 * i + 12); if (k && !ld32(m + list + 16 * i + 4)) return fail(c, N_FAULT); all += k; } if (all > 1 << 20) return fail(c, N_MSGSIZE);
    const bool one = n == 1; const u32 room = one || !all ? 0 : library_memory.take((u32)all, 16); if (!one && all && !room) return fail(c, N_MSGSIZE); const u32 at = one ? (u32)ld32(m + list + 4) : room;
    auto pieces = [&](u32 size) { for (u32 i = 0, o = 0; i < n && o < size; i++) { const u32 p = (u32)ld32(m + list + 16 * i + 4), k = std::min((u32)ld32(m + list + 16 * i + 12), size - o); if (out) memcpy(m + room + o, m + p, k); else memcpy(m + p, m + room + o, k); o += k; } };
    if (out && room) pieces((u32)all); const u64 r3 = c.r[3], r4 = c.r[4], r5 = c.r[5], r6 = c.r[6]; c.r[6] = A(2); c.r[4] = at; c.r[5] = all; const u64 r = out ? transmit(c, m, who, who ? (u32)ld32(m + h + 8) : 0) : receive(c, m, who, who ? h + 8 : 0); c.r[3] = r3; c.r[4] = r4; c.r[5] = r5; c.r[6] = r6;
    if (!out && (s64)r >= 0) { if (room) pieces((u32)r); st32(m + h + 0x28, 0); st32(m + h + 0x2C, 0); } if (room) library_memory.give(room); return r;
}
static u64 told(Ppu& c, u64 r) { return (s64)r < 0 ? (u64)(s64)(s32)(0x80010200u | (u32)ld32(g + errno_at(c))) : r; }
LIB(sendmsg) { return told(c, message(c, m, true)); }
LIB(recvmsg) { return told(c, message(c, m, false)); }

// ---- options are kept and given back; those with a meaning here are the time limits, address reuse, broadcast and "do not wait"
static u32 option_size(u32 level, u32 name) {                         // 0 = no such option
    if (level == SOCKET_LEVEL) switch (name) { case SNDTIMEO: case RCVTIMEO: return 16; case 0x80: return 8; case REUSEADDR: case 8: case BROADCAST: case 0x100: case REUSEPORT: case 0x800: case 0x1000: case 0x2000: case 0x1001: case 0x1002: case 0x1003: case 0x1004: case LAST_ERROR: case KIND: case NONBLOCKING: case 0x1101: return 4; default: return 0; }
    if (level == 6) return name >= 1 && name <= 3 ? 4 : 0; if (level) return 0; switch (name) { case 12: case 13: return 8; case 2: case 3: case 4: case 9: case 10: case 11: case 23: case 24: case 26: return 4; default: return 0; }
}
static u32 key(u32 level, u32 name) { return level == SOCKET_LEVEL ? name : (level + 1) << 16 | name; }
LIB(setsockopt) {
    SOCKET(s); u32 n = option_size(A(1), A(2)), k = key(A(1), A(2)); if (!n || k == LAST_ERROR || k == KIND) return fail(c, N_NOPROTOOPT); if (!A(3)) return fail(c, N_FAULT); if (A(4) < n) return fail(c, N_INVAL);
    if (n == 16 && ((s64)ld64(m + A(3)) < 0 || ld64(m + A(3) + 8) >= 1000000)) return fail(c, N_INVAL); s->options[k] = std::string(text(m, A(3)), n); return OK;
}
LIB(getsockopt) {
    SOCKET(s); u32 n = option_size(A(1), A(2)), k = key(A(1), A(2)); if (!n) return fail(c, N_NOPROTOOPT); if (!A(3) || !A(4)) return fail(c, N_FAULT); if (ld32(m + A(4)) < n) return fail(c, N_INVAL); st32(m + A(4), n); memset(m + A(3), 0, n);
    if (k == LAST_ERROR) { st32(m + A(3), s->error); s->error = 0; } else if (k == KIND) st32(m + A(3), s->kind); else if (auto i = s->options.find(k); i != s->options.end()) memcpy(m + A(3), i->second.data(), n); else if (k == 0x1001 || k == 0x1002) st32(m + A(3), FULL); return OK;
}

// ---- waiting for several sockets
LIB(socketpoll) {  // ({ socket, wanted(16), found(16) }*, number, milliseconds or negative)
    u32 at = A(0), n = A(1); s32 ms = (s32)A(2); if (n > 1024) return fail(c, N_INVAL); if (n && !at) return fail(c, N_FAULT); Net hold; u32 count;
    auto look = [&] { count = 0; for (u32 i = 0; i < n; i++) {
        u8* p = m + at + i * 8; u32 want = (u32)ld16(p + 4), got = 0; Sock s; if ((s32)ld32(p) >= 0) { s = find((u32)ld32(p)); if (!s) got = 0x20; else { if (s->readable()) got |= want & 0x41; if (s->writable()) got |= want & 4; if (s->error) got |= 8; if (s->ended) got |= 0x10; } } st16(p + 6, got); count += got != 0; } return count != 0; };
    if (!look() && ms) wait_until(c, n ? (u32)ld32(m + at) : 0, ms < 0 ? 0 : deadline((u64)ms * 1000), look); return count;
}
LIB(socketselect) {  // (highest + 1, to read*, to write*, exceptions*, { seconds(64), microseconds(64) }* or 0 = for ever); a socket is one bit, 32 to a word, lowest first
    s32 n = (s32)A(0); u32 set[3] = { A(1), A(2), A(3) }, t = A(4), count = 0; if (n < 0 || n > 1024) return fail(c, N_INVAL); u64 us = 0; if (t) { if ((s64)ld64(m + t) < 0 || ld64(m + t + 8) >= 1000000) return fail(c, N_INVAL); us = ld64(m + t) * 1000000 + ld64(m + t + 8); }
    Net hold; std::map<u32, u32> want; for (u32 k = 0; k < 3; k++) if (set[k]) for (u32 i = 0; i < (u32)n; i++) if (ld32(m + set[k] + i / 32 * 4) >> (i & 31) & 1) { if (!find(i)) return fail(c, N_BADF); want[i] |= 1u << k; }
    std::map<u32, u32> got; auto look = [&] { got.clear(); count = 0; for (auto [i, w] : want) { Sock s = find(i); u32 x = s ? (s->readable() ? w & 1 : 0) | (s->writable() ? w & 2 : 0) : 8; if (x) got[i] = x; count += (x & 1) + (x >> 1 & 1); } return !got.empty(); };
    if (!look() && (us || !t)) wait_until(c, want.empty() ? 0 : want.begin()->first, t ? deadline(us) : 0, look); for (auto [i, x] : got) if (x == 8) return fail(c, N_BADF);   // closed meanwhile
    for (u32 k = 0; k < 3; k++) if (set[k]) for (u32 i = 0; i < (u32)n; i += 32) { u32 w = 0; for (u32 b = 0; b < 32; b++) if (auto x = got.find(i + b); x != got.end() && x->second >> k & 1) w |= 1u << b; st32(m + set[k] + i / 32 * 4, w); } return count;
}

// ---- addresses as text: one to four numbers, decimal, octal or hexadecimal; the last one fills what is left
static bool parse(const char* p, u32& ip) {
    u64 v[4]; int n = 0;
    for (;;) {
        if (n == 4 || !isdigit((u8)*p)) return false; int base = 10; if (*p == '0') { p++; base = 8; if (*p == 'x' || *p == 'X') { p++; base = 16; if (!isxdigit((u8)*p)) return false; } }
        u64 x = 0; for (; isxdigit((u8)*p); p++) { int k = *p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10; if (k >= base) return false; x = x * base + k; if (x >> 32) return false; } v[n++] = x; if (*p != '.') break; p++;
    }
    if (*p && !isspace((u8)*p)) return false; ip = 0; for (int i = 0; i < n - 1; i++) { if (v[i] > 255) return false; ip |= (u32)v[i] << (24 - 8 * i); } if (n > 1 && v[n - 1] >> (40 - 8 * n)) return false; ip |= (u32)v[n - 1]; return true;
}
LIB(inet_aton) { u32 ip; if (!A(0) || !parse(text(m, A(0)), ip)) return 0; if (A(1)) st32(m + A(1), ip); return 1; }
LIB(inet_addr) { u32 ip; return A(0) && parse(text(m, A(0)), ip) ? ip : 0xFFFFFFFFull; }
LIB(inet_ntoa) { static const u32 room = library_memory.take(16, 16); const u32 x = A(0); snprintf(text(m, room), 16, "%u.%u.%u.%u", x >> 24, x >> 16 & 255, x >> 8 & 255, x & 255); return room; }      // the address itself, not a pointer; one place for all answers, as everywhere
LIB(inet_ntop) {  // (family, address*, to*, size)
    if (A(0) != 2) { fail(c, N_AFNOSUPPORT); return 0; } u8* p = m + A(1); char b[16]; int n = snprintf(b, sizeof b, "%u.%u.%u.%u", p[0], p[1], p[2], p[3]); if (A(3) <= (u32)n) { fail(c, N_NOSPC); return 0; } memcpy(m + A(2), b, n + 1); return A(2);
}
LIB(gethostbyname) {  // { name*, other names**, family, address size, addresses** }. A name server cannot be asked; an address as text needs none
    u32 ip; std::string n = string_at(A(0), 255); if (!parse(n.c_str(), ip)) { log("the address of %s cannot be asked for, there is no network", n.c_str()); fail(c, N_NETUNREACH); return 0; }
    static u32 at = library_memory.take(0x130, 16); u8* p = m + at; st32(p, at + 0x30); st32(p + 4, at + 0x14); st32(p + 8, 2); st32(p + 12, 4); st32(p + 16, at + 0x18); st32(p + 0x14, 0); st32(p + 0x18, at + 0x20); st32(p + 0x1C, 0); st32(p + 0x20, ip); strcpy(text(m, at + 0x30), n.c_str()); return at;
}

// ---- cellNetCtl: what the game's network thread asks. It looks at the cable, then every 0.5 to 5 seconds whether there is an address, for ever.
constexpr u64 CTL_NOT_INIT = 0xFFFFFFFF80130101ull, CTL_INIT = 0xFFFFFFFF80130102ull, CTL_FULL = 0xFFFFFFFF80130103ull, CTL_NO_HANDLER = 0xFFFFFFFF80130104ull, CTL_CODE = 0xFFFFFFFF80130106ull, CTL_ADDRESS = 0xFFFFFFFF80130107ull, CTL_NOT_CONNECTED = 0xFFFFFFFF80130108ull, CTL_NOT_AVAILABLE = 0xFFFFFFFF80130109ull, CTL_TYPE = 0xFFFFFFFF8013010Aull, CTL_SIZE = 0xFFFFFFFF8013010Bull, CTL_NO_NETWORK = 0xFFFFFFFF80130182ull,
    SYSUTIL_BUSY = 0xFFFFFFFF8002B105ull, SYSUTIL_STATE = 0xFFFFFFFF8002B106ull, UPDATE_NOT_INIT = 0xFFFFFFFF8002CC01ull, UPDATE_INIT = 0xFFFFFFFF8002CC02ull, UPDATE_ADDRESS = 0xFFFFFFFF8002CC03ull, UPDATE_SIZE = 0xFFFFFFFF8002CC04ull, UPDATE_BUSY = 0xFFFFFFFF8002CC07ull, UPDATE_NOT_STARTED = 0xFFFFFFFF8002CC08ull;
void system_event(u64 status, u64 param);                             // services.cpp
// What the console tells later, inside cellSysutilCheckCallback, which calls this. Not at once: the game notes that it is waiting only after the call that started it.
static SRWLOCK later_lock = SRWLOCK_INIT; static std::deque<Later> later_list;
static void later(u64 us, std::function<void(Ppu&)> f) { AcquireSRWLockExclusive(&later_lock); later_list.push_back({ micros() + us, std::move(f) }); ReleaseSRWLockExclusive(&later_lock); }
void net_callbacks(Ppu& c) {
    for (;;) { AcquireSRWLockExclusive(&later_lock); u64 now = micros(); auto i = std::find_if(later_list.begin(), later_list.end(), [&](auto& l) { return l.due <= now; }); if (i == later_list.end()) { ReleaseSRWLockExclusive(&later_lock); return; } auto f = std::move(i->f); later_list.erase(i); ReleaseSRWLockExclusive(&later_lock); f(c); }
}
static std::atomic<bool> ctl; enum : u32 { NO_DIALOG, OPENING, CLOSED }; static std::atomic<u32> dialog, dialog_round;
LIB(cellNetCtlInit) { return ctl.exchange(true) ? CTL_INIT : OK; }
// A function that is told when the connection changes, which it never does. (function, the game's own, number*)
static std::atomic<u32> net_handlers;
LIB(cellNetCtlAddHandler) { if (!ctl) return CTL_NOT_INIT; if (!A(0) || !A(2)) return CTL_ADDRESS; for (u32 i = 0; i < 4; i++) if (!(net_handlers.fetch_or(1u << i) >> i & 1)) { st32(m + A(2), i); return OK; } return CTL_FULL; }
LIB(cellNetCtlDelHandler) { if (!ctl) return CTL_NOT_INIT; return A(0) < 4 && net_handlers.fetch_and(~(1u << A(0))) >> A(0) & 1 ? (u64)OK : CTL_NO_HANDLER; }
LIB(cellNetCtlTerm) { ctl = false; net_handlers = 0; dialog_round++; dialog = NO_DIALOG; return OK; }   // what the dialog still had to tell is forgotten
static void dialog_later(u64 us, u32 event, bool closes) { u32 round = dialog_round; later(us, [=](Ppu&) { if (dialog_round != round) return; if (closes) dialog = CLOSED; system_event(event, 0); }); }
LIB(cellNetCtlGetState) { if (!ctl) return CTL_NOT_INIT; if (!A(0)) return CTL_ADDRESS; st32(m + A(0), 0); return OK; }   // disconnected; an error here would make the thread spin without a pause
LIB(cellNetCtlGetInfo) {
    if (!ctl) return CTL_NOT_INIT; if (!A(1)) return CTL_ADDRESS; u8* p = m + A(1);
    switch (A(0)) {
    case 1: case 4: case 5: st32(p, 0); return OK;                    // wired; no cable (the menus read this one, 28AD90 and 2A8250); speed not negotiated
    case 2: { static const u8 mac[8] = { 2, 0, 0, 0, 0, 1, 0, 0 }; memcpy(p, mac, 8); return OK; }   // not the PC's: a number kept free for such uses
    case 3: st32(p, 1500); return OK;
    case 6: case 7: case 8: case 9: case 10: case 11: case 12: return CTL_NOT_AVAILABLE;   // of a wireless network
    default: return A(0) - 13 < 12 ? CTL_NOT_CONNECTED : CTL_CODE;    // 13 to 24: what comes with an address
    }
}
LIB(cellNetCtlGetNatInfo) { if (!ctl) return CTL_NOT_INIT; if (!A(0)) return CTL_ADDRESS; u32 n = (u32)ld32(m + A(0)); return n != 16 && n != 20 ? CTL_SIZE : CTL_NOT_CONNECTED; }
LIB(cellNetCtlNetStartDialogLoadAsync) {  // { size, kind, container }: "loaded", then the player reads that there is no network and closes it, "finished"
    if (!ctl) return CTL_NOT_INIT; u32 p = A(0); if (!p) return CTL_ADDRESS; if (ld32(m + p + 4) > 1) return CTL_TYPE; if (ld32(m + p) != 12) return CTL_SIZE; u32 none = NO_DIALOG; if (!dialog.compare_exchange_strong(none, OPENING)) return SYSUTIL_BUSY;
    dialog_later(200000, 0x801, false); dialog_later(500000, 0x802, true); return OK;
}
LIB(cellNetCtlNetStartDialogUnloadAsync) {  // { size, result }. The game has a message of its own for this result (2954E8)
    if (!ctl) return CTL_NOT_INIT; if (!A(0)) return CTL_ADDRESS; if (ld32(m + A(0)) != 8) return CTL_SIZE; u32 closed = CLOSED; if (!dialog.compare_exchange_strong(closed, NO_DIALOG)) return SYSUTIL_STATE; st32(m + A(0) + 4, (u32)CTL_NO_NETWORK); dialog_later(0, 0x803, false); return OK;
}

// ---- cellGameUpdate: is there a newer version? The answer is the error status with "not connected". callback(status, error, the game's own)
static SRWLOCK update_lock = SRWLOCK_INIT; enum : u32 { U_OFF, U_IDLE, U_ASKING, U_ANSWERED, U_ENDING }; static u32 update_state, update_round;
static u64 update_step(u64 us, u32 callback, u32 user, u32 during, u32 after, u32 status, u64 error, bool block = false) {   // lock held
    update_state = during; u32 round = update_round; later(us, [=](Ppu& c) { AcquireSRWLockExclusive(&update_lock); bool ok = update_round == round; if (ok) update_state = after; ReleaseSRWLockExclusive(&update_lock); if (!ok || !callback) return; if (!block) { guest_call(c, callback, { status, error, user }); return; }
        static u32 told; if (!told) told = library_memory.take(80, 16); memset(g + told, 0, 80); st32(g + told, status); st32(g + told + 4, (u32)error); guest_call(c, callback, { told, user }); }); return OK;      // the newer calls (Ex) hand over a block: { status, error, the version there is[8], 0 .. }
}
#define UPDATE struct Hold { Hold() { AcquireSRWLockExclusive(&update_lock); } ~Hold() { ReleaseSRWLockExclusive(&update_lock); } } hold
LIB(cellGameUpdateInit) { UPDATE; if (update_state) return UPDATE_INIT; update_state = U_IDLE; return OK; }
LIB(cellGameUpdateTerm) { UPDATE; if (!update_state) return UPDATE_NOT_INIT; update_state = U_OFF; update_round++; return OK; }   // what is still to be told is forgotten
LIB(cellGameUpdateCheckStartWithoutDialogAsync) { UPDATE; if (!update_state) return UPDATE_NOT_INIT; if (!A(0)) return UPDATE_ADDRESS; if (update_state != U_IDLE) return UPDATE_BUSY; return update_step(200000, A(0), A(1), U_ASKING, U_IDLE, 3, CTL_NO_NETWORK); }
LIB(cellGameUpdateCheckStartAsync) {  // ({ size, container }, callback, the game's own); its dialog stays open until it is finished with the next one
    UPDATE; if (!update_state) return UPDATE_NOT_INIT; if (!A(0) || !A(1)) return UPDATE_ADDRESS; if (ld32(m + A(0)) != 8) return UPDATE_SIZE; if (update_state != U_IDLE) return UPDATE_BUSY; return update_step(500000, A(1), A(2), U_ASKING, U_ANSWERED, 3, CTL_NO_NETWORK);
}
LIB(cellGameUpdateCheckStartWithoutDialogAsyncEx) { UPDATE; if (!update_state) return UPDATE_NOT_INIT; if (!A(0)) return UPDATE_ADDRESS; if (update_state != U_IDLE) return UPDATE_BUSY; return update_step(200000, A(0), A(1), U_ASKING, U_IDLE, 3, CTL_NO_NETWORK, true); }
LIB(cellGameUpdateCheckStartAsyncEx) {
    UPDATE; if (!update_state) return UPDATE_NOT_INIT; if (!A(0) || !A(1)) return UPDATE_ADDRESS; if (ld32(m + A(0)) != 8) return UPDATE_SIZE; if (update_state != U_IDLE) return UPDATE_BUSY; return update_step(500000, A(1), A(2), U_ASKING, U_ANSWERED, 3, CTL_NO_NETWORK, true);
}
LIB(cellGameUpdateCheckFinishAsyncEx) { UPDATE; if (!update_state) return UPDATE_NOT_INIT; if (!A(0)) return UPDATE_ADDRESS; if (update_state != U_ANSWERED) return update_state == U_IDLE ? UPDATE_NOT_STARTED : UPDATE_BUSY; return update_step(100000, A(0), A(1), U_ENDING, U_IDLE, 5, OK, true); }
LIB(cellGameUpdateCheckFinishAsync) { UPDATE; if (!update_state) return UPDATE_NOT_INIT; if (!A(0)) return UPDATE_ADDRESS; if (update_state != U_ANSWERED) return update_state == U_IDLE ? UPDATE_NOT_STARTED : UPDATE_BUSY; return update_step(100000, A(0), A(1), U_ENDING, U_IDLE, 5, OK); }

// ---- cellSsl and cellHttp: the shop's preparations. They only have to start and stop; the shop itself (sceNpCommerce2) finds no network.
static std::atomic<bool> ssl, http, https, cookies; constexpr u64 SSL_NOT_INIT = 0xFFFFFFFF80740001ull, SSL_INIT = 0xFFFFFFFF80740002ull, SSL_NO_BUFFER = 0xFFFFFFFF80740004ull, HTTP_INIT = 0xFFFFFFFF80710001ull, HTTP_NOT_INIT = 0xFFFFFFFF80710002ull, HTTP_NO_BUFFER = 0xFFFFFFFF80710004ull;
LIB(cellSslInit) { if (!A(0) || !A(1)) return SSL_NO_BUFFER; return ssl.exchange(true) ? SSL_INIT : OK; }
LIB(cellSslEnd) { return ssl.exchange(false) ? OK : SSL_NOT_INIT; }
LIB(cellSslCertificateLoader) { if (!A(1) && !A(3)) return SSL_NO_BUFFER; log("certificates %llX: none, nothing can be reached", A64(0)); if (A(3)) st32(m + A(3), 1); if (A(1) && A(2)) m[A(1)] = 0; return OK; }   // (which(64), text*, size, size needed* or 0)
LIB(cellHttpInit) { if (!A(0) || !A(1)) return HTTP_NO_BUFFER; return http.exchange(true) ? HTTP_INIT : OK; }
LIB(cellHttpEnd) { return http.exchange(false) ? OK : HTTP_NOT_INIT; }
LIB(cellHttpInitCookie) { if (!A(0) || !A(1)) return HTTP_NO_BUFFER; return cookies.exchange(true) ? HTTP_INIT : OK; }
LIB(cellHttpEndCookie) { return cookies.exchange(false) ? OK : HTTP_NOT_INIT; }
// Clients and transactions can be made and set up as on a console; a request then finds no connection. The numbers of the errors are from memory
static SRWLOCK web_lock = SRWLOCK_INIT; static std::map<u32, u32> web; static u32 web_next = 0x100;      // number -> 0: a client, else the client of this transaction
constexpr u64 HTTP_NO_STRING = 0xFFFFFFFF80710005ull, HTTP_INSUFFICIENT = 0xFFFFFFFF80710006ull, HTTP_BAD_URI = 0xFFFFFFFF80710007ull, HTTP_BAD_CLIENT = 0xFFFFFFFF80710010ull, HTTP_BAD_TRANS = 0xFFFFFFFF80710011ull, HTTP_NO_CONNECTION = 0xFFFFFFFF80710012ull, HTTP_NOT_SENT = 0xFFFFFFFF80710013ull;
#define WEB struct WebHold { WebHold() { AcquireSRWLockExclusive(&web_lock); } ~WebHold() { ReleaseSRWLockExclusive(&web_lock); } } web_hold; if (!http) return HTTP_NOT_INIT
static bool is_client(u32 n) { auto i = web.find(n); return i != web.end() && !i->second; } static bool is_trans(u32 n) { auto i = web.find(n); return i != web.end() && i->second; }
static u64 web_client(u32 n) { WEB; return is_client(n) ? OK : HTTP_BAD_CLIENT; } static u64 web_trans(u32 n, u64 then) { WEB; return is_trans(n) ? then : HTTP_BAD_TRANS; }
LIB(cellHttpCreateClient) { WEB; if (!A(0)) return HTTP_NO_BUFFER; web[++web_next] = 0; st32(m + A(0), web_next); return OK; }
LIB(cellHttpDestroyClient) { WEB; if (!is_client(A(0))) return HTTP_BAD_CLIENT; const u32 n = A(0); std::erase_if(web, [n](auto& x) { return x.first == n || x.second == n; }); return OK; }
LIB(cellHttpCreateTransaction) { WEB; if (!A(0)) return HTTP_NO_BUFFER; if (!is_client(A(1))) return HTTP_BAD_CLIENT; if (!A(2) || !A(3)) return HTTP_NO_STRING; web[++web_next] = A(1); st32(m + A(0), web_next); return OK; }      // (number*, client, method*, address*)
LIB(cellHttpDestroyTransaction) { WEB; if (!is_trans(A(0))) return HTTP_BAD_TRANS; web.erase(A(0)); return OK; }
LIB(cellHttpClientSetVersion) { return web_client(A(0)); }
LIB(cellHttpClientSetPipeline) { return web_client(A(0)); }
LIB(cellHttpClientSetKeepAlive) { return web_client(A(0)); }
LIB(cellHttpClientSetAutoRedirect) { return web_client(A(0)); }
LIB(cellHttpClientSetCookieStatus) { return web_client(A(0)); }
LIB(cellHttpClientSetConnTimeout) { return web_client(A(0)); }
LIB(cellHttpClientSetSendTimeout) { return web_client(A(0)); }
LIB(cellHttpClientSetRecvTimeout) { return web_client(A(0)); }
LIB(cellHttpClientSetResponseBufferMax) { return web_client(A(0)); }
LIB(cellHttpClientSetUserAgent) { return web_client(A(0)); }
LIB(cellHttpClientSetProxy) { return web_client(A(0)); }
LIB(cellHttpClientSetAutoAuthentication) { return web_client(A(0)); }
LIB(cellHttpClientSetHeader) { return web_client(A(0)); }
LIB(cellHttpClientSetSslCallback) { return web_client(A(0)); }
LIB(cellHttpClientCloseAllConnections) { return web_client(A(0)); }
LIB(cellHttpClientPollConnections) { return web_trans(~0u, 0) == HTTP_NOT_INIT ? HTTP_NOT_INIT : web_client(A(0)) ? HTTP_BAD_CLIENT : HTTP_NO_CONNECTION; }      // (client, transaction*, time to wait): which of its connections has something; there is none
LIB(cellHttpRequestSetContentLength) { return web_trans(A(0), OK); }
LIB(cellHttpSendRequest) { static bool told; if (!told) log("a request to a web server: there is no connection"); told = true; if (A(3)) st32(m + A(3), 0); return web_trans(A(0), HTTP_NO_CONNECTION); }      // (transaction, data*, size, sent*)
LIB(cellHttpRecvResponse) { if (A(3)) st32(m + A(3), 0); return web_trans(A(0), HTTP_NOT_SENT); }
LIB(cellHttpResponseGetStatusCode) { return web_trans(A(0), HTTP_NOT_SENT); }
LIB(cellHttpResponseGetContentLength) { return web_trans(A(0), HTTP_NOT_SENT); }
LIB(cellHttpUtilEscapeUri) {  // (to*, room, from*, its length, length needed*): everything but letters, digits and - _ . ~ becomes %XX; both lengths with the 0 at the end
    if (!A(2)) return HTTP_NO_STRING; std::string s; char x[4]; for (u32 i = 0, n = A(3); i < n && m[A(2) + i]; i++) { const u8 k = m[A(2) + i]; if (isalnum(k) || strchr("-_.~", k)) s += (char)k; else { snprintf(x, sizeof x, "%%%02X", k); s += x; } }
    if (A(4)) st32(m + A(4), (u32)s.size() + 1); if (!A(0)) return OK; if (s.size() >= A(1)) return HTTP_INSUFFICIENT; memcpy(m + A(0), s.c_str(), s.size() + 1); return OK;
}
LIB(cellHttpUtilParseUri) {  // ({ scheme*, host*, user*, password*, path*, port, 0 }*, text*, pool*, its size, size needed*): the parts are texts in the pool; the port is 0 if the text names none
    if (!A(1)) return HTTP_NO_STRING; const std::string s = string_at(A(1), 4096); size_t k = s.find("://"); if (k == std::string::npos || !k) return HTTP_BAD_URI; const std::string scheme = s.substr(0, k); k += 3; const size_t slash = std::min(s.find('/', k), s.size()); std::string host = s.substr(k, slash - k), user, pass, path = s.substr(slash); u32 port = 0;
    if (size_t at = host.rfind('@'); at != std::string::npos) { user = host.substr(0, at); host = host.substr(at + 1); if (size_t c2 = user.find(':'); c2 != std::string::npos) { pass = user.substr(c2 + 1); user = user.substr(0, c2); } } if (size_t c2 = host.rfind(':'); c2 != std::string::npos) { port = (u32)atoi(host.c_str() + c2 + 1); host = host.substr(0, c2); } if (host.empty()) return HTTP_BAD_URI;
    const std::string* part[5] = { &scheme, &host, &user, &pass, &path }; u32 need = 0; for (auto* p : part) need += (u32)p->size() + 1; if (A(4)) st32(m + A(4), need); if (!A(2)) return A(4) ? OK : HTTP_NO_BUFFER; if (A(3) < need) return HTTP_INSUFFICIENT; if (!A(0)) return HTTP_NO_BUFFER;
    u32 to = A(2); for (u32 i = 0; i < 5; i++) { st32(m + A(0) + 4 * i, to); memcpy(m + to, part[i]->c_str(), part[i]->size() + 1); to += (u32)part[i]->size() + 1; } st32(m + A(0) + 20, port); st32(m + A(0) + 24, 0); return OK;
}
LIB(cellHttpsInit) { if (A(0) && !A(1)) return HTTP_NO_BUFFER; return https.exchange(true) ? HTTP_INIT : OK; }
LIB(cellHttpsEnd) { return https.exchange(false) ? OK : HTTP_NOT_INIT; }
}

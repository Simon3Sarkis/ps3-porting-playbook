// cellAdec: decodes the movies' AC-3 sound on a thread of its own, which tells the game with callbacks: AUDONE (the input may be reused), PCMOUT (an
// item is ready, the game takes it inside this call), ERROR, SEQDONE.
#include "ac3.h"
#include "rt.h"
#include <algorithm>

namespace tmx::rt {
enum : u64 { FATAL = 0xFFFFFFFF80610001ull, SEQUENCE = 0xFFFFFFFF80610002ull, ARGUMENT = 0xFFFFFFFF80610003ull, BUSY = 0xFFFFFFFF80610004ull, EMPTY = 0xFFFFFFFF80610005ull, AC3_PARAM = 0xFFFFFFFF80612502ull, AC3_FRAME = 0xFFFFFFFF80612503ull };
enum : u32 { AUDONE, PCMOUT, ERROR_, SEQDONE, TYPE_AC3 = 2, SLOTS = 4, NO_TIME = 0xFFFFFFFF, FRAME = 2880, ITEM = 0, INPUT = 64, STREAM = 128, HEAD = 256, SLOT = HEAD + Ac3::SAMPLES * 4 * Ac3::CHANNELS, MEMORY = SLOTS * SLOT + 128 };   // FRAME: 1,536 samples in 1/90,000 s
struct Decoder {                                                      // an input occupies a slot from DecodeAu until the game has taken its samples
    struct Format { u32 channels, place[Ac3::CHANNELS]; float cut, boost, scale; }; struct Command { u32 what, slot; Format format; };   // what: 0 = start, 1 = decode, 2 = end
    SRWLOCK lock = SRWLOCK_INIT; CONDITION_VARIABLE news = CONDITION_VARIABLE_INIT; u32 memory = 0, callback = 0, user = 0, handle = 0; bool started = false, closing = false, ended = false, used[SLOTS]{}, told[SLOTS]{}; std::deque<Command> commands; std::deque<u32> items; Thread* thread = nullptr;
    Ac3 ac3; u32 upper = NO_TIME, lower = NO_TIME, calls = 0;
    u32 slot(u32 i) const { return memory + i * SLOT; }
    void run(Thread& t);
    u64 decode(const Format& f, u32 at);
    void tell(Thread& t, u32 what, u64 data) { guest_call(t.cpu, callback, { handle, what, data, user }); }
};
static SRWLOCK all_lock = SRWLOCK_INIT; static std::map<u32, std::shared_ptr<Decoder>> all;
struct Open { std::shared_ptr<Decoder> d; explicit Open(u32 handle) { AcquireSRWLockShared(&all_lock); auto i = all.find(handle); if (i != all.end()) d = i->second; ReleaseSRWLockShared(&all_lock); if (d) AcquireSRWLockExclusive(&d->lock); } ~Open() { if (d) ReleaseSRWLockExclusive(&d->lock); } Open(const Open&) = delete; };   // found and locked

// Fills a slot: the item, what the library says about the stream, and the samples
u64 Decoder::decode(const Format& f, u32 at) {
    u32 item = at + ITEM, input = at + INPUT, stream = at + STREAM, from = (u32)ld32(g + input), size = (u32)ld32(g + input + 4); bool good = ac3.decode(g + from, size) == Ac3::GOOD; const auto& i = ac3.info; u32 bytes = good ? Ac3::SAMPLES * 4 * f.channels : 0; float gain = f.scale;
    if (good && size != i.bytes) { static bool said; if (!said) log("cellAdec: %u bytes given for a frame of %u, the rest is ignored", size, i.bytes); said = true; }
    if (good) {
        u8* to = g + at + HEAD; auto put = [&](u32 place, const float* x) { for (u32 n = 0; n < Ac3::SAMPLES; n++) stf(to + (n * f.channels + place) * 4, x[n] * gain); };
        if (f.channels == 2) { float left[Ac3::SAMPLES], right[Ac3::SAMPLES]; ac3.stereo(left, right); put(f.place[Ac3::LEFT], left); put(f.place[Ac3::RIGHT], right); } else for (u32 c = 0; c < Ac3::CHANNELS; c++) put(f.place[c], ac3.pcm[c]);
    }
    memset(g + stream, 0, 68); u8* s = g + stream; calls++;           // CellAdecBsiAc3; the game reads only the size and takes 0 for "write silence"
    st32(s, TYPE_AC3); st32(s + 12, calls); st32(s + 16, i.kbits * 1000); st32(s + 20, bytes); st32(s + 24, i.bytes * 8); st32(s + 28, good ? 0 : (u32)AC3_FRAME); s[33] = good; s[34] = (u8)f.channels; s[35] = i.fscod; s[36] = 1; s[37] = (u8)f.channels; if (size >= 13) memcpy(s + 40, g + from + 5, 8);
    st16(s + 48, i.frmsizecod); s[50] = i.acmod; s[51] = i.lfe; s[53] = i.cmixlev; s[54] = i.surmixlev; s[55] = i.dsurmod; s[56] = i.copyright; s[57] = i.original; s[58] = i.bsmod; s[59] = i.bsid; s[66] = !good; s[67] = f.channels == 2;
    // an input without a time follows the one before it; without any time so far it stays without one
    u32 up = (u32)ld32(g + input + 8), low = (u32)ld32(g + input + 12); if (up == NO_TIME && !(upper == NO_TIME && lower == NO_TIME)) { low = lower + FRAME; up = low < lower ? (upper + 1) & 1 : upper; } upper = up; lower = low;
    st32(g + item, at); st32(g + item + 4, 0); st32(g + item + 8, at + HEAD); st32(g + item + 12, bytes); st32(g + item + 16, stream); st32(g + item + 20, 0); memcpy(g + item + 24, g + input, 24); st32(g + item + 32, up); st32(g + item + 36, low); return good ? (u64)OK : AC3_FRAME;
}
void Decoder::run(Thread& t) {
    Format format{};
    for (;;) {
        AcquireSRWLockExclusive(&lock); t.on = handle; t.doing = "sound to decode"; while (!closing && commands.empty()) SleepConditionVariableSRW(&news, &lock, INFINITE, 0); t.doing = nullptr;
        if (closing) { ended = true; WakeAllConditionVariable(&news); ReleaseSRWLockExclusive(&lock); return; } Command k = commands.front(); commands.pop_front(); ReleaseSRWLockExclusive(&lock);
        auto stopping = [&] { AcquireSRWLockShared(&lock); bool x = closing; ReleaseSRWLockShared(&lock); return x; };
        if (k.what == 0) { format = k.format; ac3.reset(); upper = lower = NO_TIME; ac3.cut = format.cut; ac3.boost = format.boost; continue; } if (k.what == 2) { tell(t, SEQDONE, OK); continue; }
        u64 r = decode(format, slot(k.slot)); if (r) tell(t, ERROR_, r); tell(t, AUDONE, slot(k.slot) + INPUT); if (stopping()) continue;   // the game may wait inside PCMOUT for room that nobody makes any more
        AcquireSRWLockExclusive(&lock); items.push_back(k.slot); told[k.slot] = false; ReleaseSRWLockExclusive(&lock); tell(t, PCMOUT, r);
    }
}

LIB(cellAdecQueryAttr) {  // ({ kind }, { memory, version, version of the decoder })
    if (!A(0) || !A(1)) return ARGUMENT; u32 kind = (u32)ld32(m + A(0)); if (kind != TYPE_AC3) stop("cellAdecQueryAttr: sound of kind %u; the game's movies have AC-3 only (kind 2)", kind); st32(m + A(1), MEMORY); st32(m + A(1) + 4, 0x491000); st32(m + A(1) + 8, 0); return OK;
}
static u64 close_decoder(Ppu& c, u32 handle);
static u64 open_decoder(Ppu& c, u8* m, u32 stack_at) {                 // stack_at: where the size of the stack stands in the second argument
    if (!A(0) || !A(1) || !A(2) || !A(3)) return ARGUMENT; u32 kind = (u32)ld32(m + A(0)), size = (u32)ld32(m + A(1)), at = (u32)ld32(m + A(1) + 4), f = (u32)ld32(m + A(2)); if (kind != TYPE_AC3) stop("cellAdecOpenEx: sound of kind %u is not known", kind); if (!at || size < MEMORY || !f) return ARGUMENT;
    // On the console a decoder is nothing but this memory. A game that ends a sequence twice gets an error the second time, does not close its decoder for that, and later makes a new one in the same place
    { const u32 handle = (at + 127) & ~127u; bool there, busy; { Open old(handle); there = old.d != nullptr; busy = there && (old.d->started || !old.d->commands.empty()); } if (busy) stop("cellAdecOpen: the memory at %X belongs to a decoder that is at work", at); if (there) { log("sound decoder %X was never closed: its memory gets a new one", handle); close_decoder(c, handle); } }
    auto d = std::make_shared<Decoder>(); d->memory = (at + 127) & ~127u; d->callback = f; d->user = (u32)ld32(m + A(2) + 4); d->handle = d->memory; Thread* t = thread_create("cellAdec", 0, 0, (s32)ld32(m + A(1) + 8), std::max<u32>((u32)ld32(m + A(1) + stack_at), 0x10000), false, [d](Thread& t) { d->run(t); }); if (!t) return FATAL;
    d->thread = t; AcquireSRWLockExclusive(&all_lock); bool fresh = all.emplace(d->handle, d).second; ReleaseSRWLockExclusive(&all_lock); if (!fresh) stop("cellAdecOpenEx: the memory at %X belongs to another decoder", at); st32(m + A(3), d->handle); log("sound decoder %X opened", d->handle); thread_start(t); return OK;
}
LIB(cellAdecOpenEx) { return open_decoder(c, m, 12); }                  // ({ kind }, { size, memory, PPU priority, stack, SPURS, priorities[8], contention }, { callback, its argument }, handle*)
LIB(cellAdecOpen) { return open_decoder(c, m, 16); }                    // the older form: { size, memory, PPU priority, SPU priority, stack }
LIB(cellAdecStartSeq) {  // (handle, { word size, output mode, LFE, cut, boost, compression, channels, stereo mode, -, -, scale, places[6] }); the thread takes it up in its turn
    if (!A(1)) return ARGUMENT; Open o(A(0)); if (!o.d) return ARGUMENT; const u8* p = m + A(1); Decoder::Command k{}; auto& f = k.format; f.channels = p[1] == 7 && p[2] ? 6 : 2; f.cut = (float)ldf(p + 4); f.boost = (float)ldf(p + 8); f.scale = (float)ldf(p + 20); for (u32 i = 0; i < Ac3::CHANNELS; i++) f.place[i] = (u32)ld32(p + 24 + i * 4);
    bool known = (p[1] == 7 && p[2] == 1) || (p[1] == 2 && p[2] == 0); if (p[0] != 1 || !known || p[12] != 2) stop("cellAdecStartSeq: word size %u, output mode %u, LFE %u, compression %u; known are float samples as 5.1 or stereo with line-out compression", p[0], p[1], p[2], p[12]);
    u32 seen = 0; for (u32 i = 0; i < Ac3::CHANNELS; i++) if (f.channels == 6 || i == Ac3::LEFT || i == Ac3::RIGHT) { if (f.place[i] >= f.channels) return AC3_PARAM; seen |= 1u << f.place[i]; } if (seen != (1u << f.channels) - 1) return AC3_PARAM;
    o.d->started = true; o.d->commands.push_back(k); WakeAllConditionVariable(&o.d->news); return OK;
}
LIB(cellAdecDecodeAu) {  // (handle, { data, size, time(8), user data(8) })
    if (!A(1)) return ARGUMENT; Open o(A(0)); if (!o.d) return ARGUMENT; Decoder& d = *o.d; if (!d.started) return SEQUENCE; if (!ld32(m + A(1)) || !ld32(m + A(1) + 4)) return ARGUMENT;
    for (u32 i = 0; i < SLOTS; i++) if (!d.used[i]) { d.used[i] = true; memcpy(g + d.slot(i) + INPUT, m + A(1), 24); d.commands.push_back({ 1, i, {} }); WakeAllConditionVariable(&d.news); return OK; } return BUSY;
}
LIB(cellAdecEndSeq) { Open o(A(0)); if (!o.d) return ARGUMENT; if (!o.d->started) return SEQUENCE; o.d->started = false; o.d->commands.push_back({ 2, 0, {} }); WakeAllConditionVariable(&o.d->news); return OK; }   // what is queued is still decoded, then comes SEQDONE
LIB(cellAdecGetPcmItem) {  // each item is described once, whether its samples have been fetched or not: a player that closes asks until there is no more, and only then drops the samples
    if (!A(1)) return ARGUMENT; Open o(A(0)); if (!o.d) return ARGUMENT; for (u32 i : o.d->items) if (!std::exchange(o.d->told[i], true)) { st32(m + A(1), o.d->slot(i) + ITEM); return OK; } return EMPTY;
}
LIB(cellAdecGetPcm) {  // (handle, buffer or null): hands the oldest item over and frees its slot
    Open o(A(0)); if (!o.d) return ARGUMENT; Decoder& d = *o.d; if (d.items.empty()) return EMPTY; u32 i = d.items.front(), item = d.slot(i) + ITEM; d.items.pop_front(); if (A(1)) memcpy(m + A(1), g + (u32)ld32(g + item + 8), (u32)ld32(g + item + 12)); d.used[i] = false; return OK;
}
static u64 close_decoder(Ppu& c, u32 handle) {                        // ends the thread behind the callback it is in; what is still queued is dropped
    { Open o(handle); if (!o.d) return ARGUMENT; Decoder& d = *o.d; if (d.thread == &self(c)) stop("cellAdecClose inside the decoder's own callback"); d.closing = true; WakeAllConditionVariable(&d.news); Thread& t = self(c); t.on = d.handle; t.doing = "end of a sound decoder"; while (!d.ended) SleepConditionVariableSRW(&d.news, &d.lock, INFINITE, 0); t.doing = nullptr; }
    AcquireSRWLockExclusive(&all_lock); all.erase(handle); ReleaseSRWLockExclusive(&all_lock); return OK;
}
LIB(cellAdecClose) { return close_decoder(c, A(0)); }
}

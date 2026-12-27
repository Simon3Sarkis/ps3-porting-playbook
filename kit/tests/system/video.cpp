// The movie decoder driven as the game drives it, with access units cut out of the game's own movies (game/disc), against a second decoder that is used directly and in another way.
#include "test.h"
#include <psapi.h>
#include <initguid.h>
#include <mfapi.h>
#include <mferror.h>
#include <mftransform.h>
#include <wmcodecdsp.h>
#include <wrl/client.h>
#pragma comment(lib, "mfplat.lib")
#pragma comment(lib, "ole32.lib")
using Microsoft::WRL::ComPtr; using Bytes = std::vector<u8>;
static std::vector<Bytes> units(const char* movie, size_t from, size_t count) {  // the video chunks of an AVI file
    std::vector<Bytes> r; FILE* f = fopen((std::string("game/disc/PS3_GAME/USRDIR/movies/") + movie).c_str(), "rb"); if (!f) stop("%s is missing", movie); u8 h[12]; fread(h, 1, 12, f); size_t n = 0;
    while (r.size() < count && fread(h, 1, 8, f) == 8) { u32 size; memcpy(&size, h + 4, 4); if (!memcmp(h, "LIST", 4) || !memcmp(h, "RIFF", 4)) { fread(h, 1, 4, f); if (memcmp(h, "movi", 4)) _fseeki64(f, (size - 4 + 1) & ~1u, SEEK_CUR); continue; }
        if (memcmp(h, "00dc", 4) || n++ < from) { _fseeki64(f, (size + 1) & ~1u, SEEK_CUR); continue; } Bytes b(size); fread(b.data(), 1, size, f); if (size & 1) fgetc(f); r.push_back(std::move(b)); }
    fclose(f); return r;
}
static std::vector<std::pair<LONGLONG, Bytes>> reference(const std::vector<Bytes>& in) {  // planar output, no low latency, real times
    std::vector<std::pair<LONGLONG, Bytes>> r; CoInitializeEx(nullptr, COINIT_MULTITHREADED); MFStartup(MF_VERSION); { ComPtr<IMFTransform> t; CHECK(SUCCEEDED(CoCreateInstance(__uuidof(CMSH264DecoderMFT), nullptr, CLSCTX_ALL, IID_PPV_ARGS(&t)))); if (!t) return r;
    ComPtr<IMFMediaType> i; MFCreateMediaType(&i); i->SetGUID(MF_MT_MAJOR_TYPE, MFMediaType_Video); i->SetGUID(MF_MT_SUBTYPE, MFVideoFormat_H264); MFSetAttributeSize(i.Get(), MF_MT_FRAME_SIZE, 1280, 720); MFSetAttributeRatio(i.Get(), MF_MT_FRAME_RATE, 24, 1); CHECK(SUCCEEDED(t->SetInputType(0, i.Get(), 0)));
    auto output = [&] { for (DWORD k = 0;; k++) { ComPtr<IMFMediaType> o; if (FAILED(t->GetOutputAvailableType(0, k, &o))) { CHECK(!"no planar output"); return; } GUID s; o->GetGUID(MF_MT_SUBTYPE, &s); if (s == MFVideoFormat_IYUV || s == MFVideoFormat_I420) { CHECK(SUCCEEDED(t->SetOutputType(0, o.Get(), 0))); return; } } }; output();
    auto collect = [&] { for (;;) { MFT_OUTPUT_STREAM_INFO n; t->GetOutputStreamInfo(0, &n); ComPtr<IMFMediaBuffer> b; MFCreateMemoryBuffer(n.cbSize, &b); ComPtr<IMFSample> s; MFCreateSample(&s); s->AddBuffer(b.Get()); MFT_OUTPUT_DATA_BUFFER o{ 0, s.Get(), 0, nullptr }; DWORD x; HRESULT h = t->ProcessOutput(0, 1, &o, &x);
        if (h == MF_E_TRANSFORM_STREAM_CHANGE) { output(); continue; } if (FAILED(h)) return; LONGLONG time = -1; s->GetSampleTime(&time); BYTE* d; DWORD l; b->Lock(&d, nullptr, &l); r.push_back({ time, Bytes(d, d + l) }); b->Unlock(); } };
    LONGLONG at = 0; for (auto& u : in) { ComPtr<IMFMediaBuffer> b; MFCreateMemoryBuffer((DWORD)u.size(), &b); BYTE* d; b->Lock(&d, nullptr, nullptr); memcpy(d, u.data(), u.size()); b->Unlock(); b->SetCurrentLength((DWORD)u.size()); ComPtr<IMFSample> s; MFCreateSample(&s); s->AddBuffer(b.Get()); s->SetSampleTime(at * 10000000 / 24); s->SetSampleDuration(10000000 / 24); at++; while (t->ProcessInput(0, s.Get(), 0) == MF_E_NOTACCEPTING) collect(); collect(); }
    t->ProcessMessage(MFT_MESSAGE_COMMAND_DRAIN, 0); collect(); } CoUninitialize(); return r;
}
// ---- the game's side: what its callback at 7ACEC0 does, with a note of everything
namespace {
struct Got { u32 pts, dts, user, error; Bytes picture; u32 width, height, type, idr; };
struct Player { u32 handle = 0, out = 0, format = 3, matrix = 1; std::string order; std::vector<Got> got; std::atomic<u32> done{ 0 }, ended{ 0 }, sent{ 0 }, most{ 0 }; HANDLE event = CreateEventW(nullptr, FALSE, FALSE, nullptr), gate = nullptr, gate_done = nullptr; bool keep = true, fetch = true, again = false; DWORD thread = 0; };
}
static Player* players[4]; static const u32 PICTURE = 1280 * 720 * 4;
static u64 on_message(Ppu& c, u8* m) {
    u32 handle = A(0), what = A(1), data = A(2); Player& p = *players[A(3)]; CHECK(handle == p.handle); if (!p.thread) p.thread = GetCurrentThreadId(); CHECK(p.thread == GetCurrentThreadId()); p.order += "AP.E"[what == 2 ? 3 : what]; if (what == 0) { CHECK(!data || data == 0x80610105); p.done++; SetEvent(p.event); if (p.gate_done) WaitForSingleObject(p.gate_done, INFINITE); return 0; } if (what == 2) { if (p.again) { p.again = false; CHECK(!L(cellVdecStartSeq, handle)); } p.ended++; SetEvent(p.event); return 0; } CHECK(what == 1);
    if (p.gate) WaitForSingleObject(p.gate, INFINITE); if (!p.fetch) return 0; u32 box = mem(32); CHECK(!L(cellVdecGetPicItem, handle, box)); u32 i = rd(box); CHECK(rd(i) == 1 && m[i + 12] == 1 && rd(i + 68) == 0 && rd(i + 64) == 0 && rd(i + 24) == ~0u); st32(m + box, p.format); st32(m + box + 4, p.matrix); m[box + 8] = 0x5A; u32 a = rd(i + 72);
    Got n{ rd(i + 20), rd(i + 36), rd(i + 52), 0, {}, ld16(m + a), ld16(m + a + 2), m[a + 4], m[a + 6] }; n.error = (u32)L(cellVdecGetPicture, handle, box, p.out); if (p.keep) n.picture.assign(m + p.out, m + p.out + (p.format == 3 ? 1280 * 720 * 3 / 2 : p.format == 2 ? 1280 * 720 * 2 : PICTURE)); p.got.push_back(std::move(n)); library_memory.give(box); return 0;
}
static u32 record(std::initializer_list<u32> w) { u32 a = mem((u32)w.size() * 4), i = 0; for (u32 x : w) st32(g + a + 4 * i++, x); return a; }
static void open(Ppu& c, Player& p, u32 k) {  // as at 7AD6C4
    static u32 f = native_descriptor(on_message); players[k] = &p; if (!p.out) p.out = library_memory.take(PICTURE, 0x1000); u32 type = record({ 1, 42, 0 }), at = mem(16), box = mem(4); CHECK(!L(cellVdecQueryAttrEx, type, at)); u32 size = rd(at); CHECK(size >= 0x1000 && g[at + 4] == 4); u32 room = library_memory.take(size, 128);
    CHECK(!L(cellVdecOpenEx, type, record({ room, size, 1000, 0x4000, 250, 4, 0 }), record({ f, k }), box)); p.handle = rd(box); CHECK(p.handle != 0); CHECK(!L(cellVdecStartSeq, p.handle));
}
static u32 unit(const Bytes& b, u32 n) { u32 at = library_memory.take((u32)b.size(), 128); memcpy(g + at, b.data(), b.size()); return record({ at, (u32)b.size(), 0, n * 1000 + 7, 0, n * 1000 + 3, 0, n, 0, 0 }); }
static void send(Ppu& c, Player& p, const Bytes& b, u32 n) {  // as at 7AD048: on BUSY the game sleeps until the next AUDONE
    u32 u = unit(b, n); for (;;) { u64 r = L(cellVdecDecodeAu, p.handle, 0, u); if (!r) break; CHECK(r == 0xFFFFFFFF80610103ull); if (r != 0xFFFFFFFF80610103ull) return; if (WaitForSingleObject(p.event, 5000)) { CHECK(!"no AUDONE after BUSY"); return; } }
    memset(g + rd(u), 0xEE, b.size()); library_memory.give(rd(u)); library_memory.give(u); p.sent++; u32 fly = p.sent - p.done; if ((s32)fly > (s32)p.most) p.most = fly;   // the game's buffer is free again
}
static void finish_sequence(Ppu& c, Player& p) { u32 n = p.ended; CHECK(!L(cellVdecEndSeq, p.handle)); for (int i = 0; i < 2000 && p.ended == n; i++) Sleep(5); CHECK(p.ended == n + 1); }

static void movies(Ppu& c) {
    static const struct { const char* name; size_t from, count; } parts[] = { { "c1.avi", 0, 100 }, { "credits.avi", 600, 60 }, { "st_end.avi", 1199, 60 } };   // from a key picture on
    for (auto& x : parts) { auto in = units(x.name, x.from, x.count); CHECK(in.size() == x.count); auto want = reference(in); CHECK(want.size() == x.count); Player p; open(c, p, 0); u64 t = micros(); for (u32 i = 0; i < in.size(); i++) send(c, p, in[i], i); finish_sequence(c, p); t = micros() - t;
        CHECK(p.got.size() == in.size()); CHECK(p.done == in.size()); CHECK(p.most <= 4 && p.most >= 2); CHECK(p.order.back() == 'E' && std::count(p.order.begin(), p.order.end(), 'E') == 1 && p.order.substr(0, 4) == "APAP"); u32 wrong = 0;
        for (u32 i = 0; i < p.got.size() && i < want.size(); i++) { Got& q = p.got[i]; CHECK(!q.error && q.pts == i * 1000 + 7 && q.dts == i * 1000 + 3 && q.user == i); CHECK(q.width == 1280 && q.height == 720 && q.type == (q.idr ? 0u : 1u)); CHECK(want[i].first == (LONGLONG)i * 10000000 / 24); if (want[i].second.size() != q.picture.size() || memcmp(want[i].second.data(), q.picture.data(), q.picture.size())) wrong++; } CHECK(!wrong); CHECK(p.got[0].idr && !p.got[1].idr);
        printf("  %s: %zu pictures, %u differ, %.1f ms each\n", x.name, p.got.size(), wrong, t / 1000.0 / x.count); if (const char* d = getenv("TMX_DUMP")) { FILE* f = fopen((std::string(d) + "/" + x.name + ".yuv").c_str(), "wb"); for (auto& q : p.got) fwrite(q.picture.data(), 1, q.picture.size(), f); fclose(f); f = fopen((std::string(d) + "/" + x.name + ".h264").c_str(), "wb"); for (auto& u : in) fwrite(u.data(), 1, u.size(), f); fclose(f); }
        CHECK(!L(cellVdecClose, p.handle)); CHECK(L(cellVdecClose, p.handle) == 0xFFFFFFFF80610101ull); library_memory.give(p.out); }
}
static void colours(Ppu& c) {  // every format against the formula with fractions
    auto in = units("credits.avi", 600, 4); Player y; open(c, y, 0); for (u32 i = 0; i < 4; i++) send(c, y, in[i], i); finish_sequence(c, y); CHECK(y.got.size() == 4); Bytes keep = y.got[3].picture; const u8* s = keep.data(); const int W = 1280, H = 720; u64 spread = 0; for (int i = 1; i < W * H; i++) spread += s[i] != s[i - 1]; CHECK(spread > 100000);
    for (u32 f = 0; f < 3; f++) for (u32 mt = 0; mt < 2; mt++) { y.format = f; y.matrix = mt; y.got.clear(); CHECK(!L(cellVdecStartSeq, y.handle)); u64 t = micros(); for (u32 i = 0; i < 4; i++) send(c, y, in[i], i); finish_sequence(c, y); t = micros() - t; CHECK(y.got.size() == 4); const u8* q = y.got[3].picture.data(); u32 off = 0; int worst = 0;
        double kr = mt ? .2126 : .299, kb = mt ? .0722 : .114, kg = 1 - kr - kb; for (int v = 0; v < H; v++) for (int h = 0; h < W; h++) { int Y = s[v * W + h], U = s[W * H + v / 2 * (W / 2) + h / 2], V = s[W * H * 5 / 4 + v / 2 * (W / 2) + h / 2]; if (f == 2) { const u8* e = q + (v * W + h) * 2; off += e[0] != (h & 1 ? V : U) || e[1] != Y; continue; }
            double l = (Y - 16) / 219., b = (U - 128) / 224. * 2 * (1 - kb), r = (V - 128) / 224. * 2 * (1 - kr), k[3] = { l + r, l - (kb * b + kr * r) / kg, l + b }; const u8* e = q + (v * W + h) * 4; off += e[f == 0 ? 0 : 3] != 0x5A; for (int i = 0; i < 3; i++) { double w = std::clamp(k[i] * 255, 0., 255.); int have = e[(f == 0) + i]; worst = std::max(worst, (int)(std::abs(have - w) * 100)); } }
        CHECK(!off); CHECK(worst <= 60); printf("  format %u, matrix %u: at most %.2f from exact, %.1f ms a picture\n", f, mt, worst / 100., t / 4000.); }
    CHECK(!L(cellVdecClose, y.handle));
}
static void states(Ppu& c) {
    const u64 BAD = 0xFFFFFFFF80610101ull, SEQ = 0xFFFFFFFF80610102ull, BUSY = 0xFFFFFFFF80610103ull, EMPTY = 0xFFFFFFFF80610104ull; auto in = units("c1.avi", 0, 24); u32 box = mem(16), format = record({ 3, 1, 0 }), u = unit(in[0], 0), type = record({ 1, 42, 0 }), cb = record({ native_descriptor(on_message), 0 });
    CHECK(L(cellVdecQueryAttrEx, 0, box) == BAD); CHECK(L(cellVdecOpenEx, type, record({ 0x10000, 16, 1000, 0x4000, 250, 4, 0 }), cb, box) == BAD); CHECK(L(cellVdecOpenEx, type, record({ 0x10000, 0x100000, 1000, 0x4000, 250, 4, 0 }), record({ 0, 0 }), box) == BAD); CHECK(L(cellVdecStartSeq, 0x56001234) == BAD);
    Player p; p.keep = false; open(c, p, 0); CHECK(L(cellVdecGetPicItem, p.handle, box) == EMPTY); CHECK(L(cellVdecGetPicture, p.handle, format, p.out) == EMPTY); CHECK(L(cellVdecGetPicture, p.handle, record({ 4, 1, 0 }), p.out) == BAD); CHECK(L(cellVdecDecodeAu, p.handle, 0, 0) == BAD); CHECK(L(cellVdecDecodeAu, p.handle, 0, record({ 0, 5, 0, 0, 0, 0, 0, 0, 0, 0 })) == BAD);
    finish_sequence(c, p); CHECK(L(cellVdecDecodeAu, p.handle, 0, u) == SEQ); CHECK(L(cellVdecEndSeq, p.handle) == SEQ); CHECK(p.order == "E");
    // the callback stands still, as when the game has no room for a picture: exactly 4 units are taken besides the one whose picture is waiting
    p.gate = CreateEventW(nullptr, TRUE, FALSE, nullptr); CHECK(!L(cellVdecStartSeq, p.handle)); send(c, p, in[0], 0); for (int i = 0; i < 1000 && p.done < 1; i++) Sleep(1); Sleep(20); u32 taken = 0; u64 r; while (!(r = L(cellVdecDecodeAu, p.handle, 0, unit(in[1 + taken], 1 + taken))) && taken < 20) taken++; CHECK(r == BUSY); CHECK(taken == 4); CHECK(L(cellVdecDecodeAu, p.handle, 0, u) == BUSY);
    CHECK(!L(cellVdecEndSeq, p.handle)); CHECK(L(cellVdecEndSeq, p.handle) == SEQ); CHECK(L(cellVdecStartSeq, p.handle) == SEQ); CHECK(L(cellVdecDecodeAu, p.handle, 0, u) == SEQ); SetEvent(p.gate); for (int i = 0; i < 2000 && p.ended < 2; i++) Sleep(1); CHECK(p.ended == 2 && p.got.size() == 5 && p.done == 5); CHECK(p.order == "EAPAPAPAPAPE");
    // starting over in the middle: every unit is counted off, but no old picture comes, and the new ones are right
    ResetEvent(p.gate); p.got.clear(); p.done = p.sent = 0; p.order.clear(); CHECK(!L(cellVdecStartSeq, p.handle)); for (u32 i = 0; i < 4; i++) send(c, p, in[i], i); for (int i = 0; i < 1000 && p.done < 1; i++) Sleep(1); Sleep(20); CHECK(!L(cellVdecStartSeq, p.handle)); SetEvent(p.gate); p.keep = true; for (u32 i = 12; i < 20; i++) send(c, p, in[i], i); finish_sequence(c, p); CHECK(p.done == 12); CHECK(p.got.size() == 9); CHECK(p.got.size() > 2 && p.got[0].pts == 7 && p.got[1].pts == 12007);
    auto want = reference({ in.begin() + 12, in.begin() + 20 }); u32 wrong = 0; for (u32 i = 0; i < 8 && i + 1 < p.got.size(); i++) wrong += want[i].second != p.got[i + 1].picture; CHECK(!wrong);
    // a unit's place is free by the time of its AUDONE, and a start over in just that moment drops its picture
    p.gate_done = CreateEventW(nullptr, TRUE, FALSE, nullptr); p.done = p.sent = 0; p.order.clear(); CHECK(!L(cellVdecStartSeq, p.handle)); send(c, p, in[0], 0); for (int i = 0; i < 1000 && p.done < 1; i++) Sleep(1); for (u32 i = 1; i < 5; i++) CHECK(!L(cellVdecDecodeAu, p.handle, 0, unit(in[i], i))); CHECK(L(cellVdecDecodeAu, p.handle, 0, u) == BUSY);
    CHECK(!L(cellVdecStartSeq, p.handle)); SetEvent(p.gate_done); p.again = true; finish_sequence(c, p); CHECK(p.order == "AAAAAE"); p.gate_done = nullptr;   // and the callback at the end started the next sequence itself
    // and one that begins without a key picture: nothing of the old sequence is left to build on, so pictures come from the next key picture on
    p.done = p.sent = 0; for (u32 i = 0; i < 3; i++) send(c, p, in[i], i); for (int i = 0; i < 1000 && p.done < 3; i++) Sleep(1); Sleep(10); CHECK(!L(cellVdecStartSeq, p.handle)); p.got.clear(); for (u32 i = 5; i < 15; i++) send(c, p, in[i], i); finish_sequence(c, p); CHECK(p.got.size() == 3 && p.got[0].pts == 12007);
    // pictures that nobody fetches wait; without an output they are dropped, in order
    p.fetch = false; p.got.clear(); CHECK(!L(cellVdecStartSeq, p.handle)); for (u32 i = 0; i < 3; i++) send(c, p, in[i], i); finish_sequence(c, p); for (u32 i = 0; i < 3; i++) { CHECK(!L(cellVdecGetPicItem, p.handle, box)); CHECK(rd(rd(box) + 20) == i * 1000 + 7); CHECK(!L(cellVdecGetPicture, p.handle, format, 0)); } CHECK(L(cellVdecGetPicItem, p.handle, box) == EMPTY);
    // each picture is described once, and all descriptions stay until the pictures are fetched; the pictures are still there afterwards
    { p.got.clear(); CHECK(!L(cellVdecStartSeq, p.handle)); for (u32 i = 0; i < 3; i++) send(c, p, in[i], i); finish_sequence(c, p); u32 item[3]{}, n = 0; while (n < 4 && !L(cellVdecGetPicItem, p.handle, box)) { if (n < 3) item[n] = rd(box); n++; } CHECK(n == 3); for (u32 i = 0; i < 3 && n == 3; i++) CHECK(rd(item[i] + 20) == i * 1000 + 7); n = 0; while (n < 4 && !L(cellVdecGetPicture, p.handle, format, 0)) n++; CHECK(n == 3); }
    // closed while a callback runs: cellVdecClose waits for it
    p.fetch = true; ResetEvent(p.gate); p.got.clear(); p.done = 0; CHECK(!L(cellVdecStartSeq, p.handle)); send(c, p, in[0], 0); for (int i = 0; i < 1000 && p.done < 1; i++) Sleep(1); Sleep(20); CloseHandle(CreateThread(nullptr, 0, [](void* e) -> DWORD { Sleep(50); SetEvent(e); return 0; }, p.gate, 0, nullptr)); CHECK(!L(cellVdecClose, p.handle)); CHECK(p.got.size() == 1); p.thread = 0; p.gate = nullptr; p.sent = p.done = 0; open(c, p, 0);
    // closed in the middle of everything: nothing is called afterwards
    CHECK(!L(cellVdecStartSeq, p.handle)); for (u32 i = 0; i < 6; i++) send(c, p, in[i], i); CHECK(!L(cellVdecClose, p.handle)); size_t n = p.order.size(); Sleep(60); CHECK(p.order.size() == n); CHECK(L(cellVdecDecodeAu, p.handle, 0, u) == BAD); CHECK(L(cellVdecGetPicItem, p.handle, box) == BAD);
}
static void damaged(Ppu& c) {  // noise in the middle: the game hears of every unit, and from the next key picture on all is right again
    auto in = units("c1.avi", 0, 36); auto bad_units = in; u32 x = 1; for (u32 i = 14; i < 17; i++) for (size_t k = 5; k < bad_units[i].size(); k++) { x = x * 69069 + 1; bad_units[i][k] = (u8)(x >> 24); } bad_units[17].resize(40); Player p; open(c, p, 0); for (u32 i = 0; i < in.size(); i++) send(c, p, bad_units[i], i); finish_sequence(c, p); CHECK(p.done == in.size()); CHECK(p.got.size() >= 30 && p.got.size() <= 36);
    auto want = reference(in); u32 right = 0; for (auto& q : p.got) if (q.user >= 24 || q.user < 14) right += want[q.user].second == q.picture; CHECK(right == 26); printf("  %zu pictures from 36 units, 4 of them damaged\n", p.got.size()); CHECK(!L(cellVdecClose, p.handle));
}
static void two_movies(Ppu& c) {  // the game opens a second decoder for stereo movies
    auto a = units("c1.avi", 0, 48), b = units("credits.avi", 600, 48); auto wa = reference(a), wb = reference(b); static Player p[2]; for (u32 k = 0; k < 2; k++) open(c, p[k], k);
    for (int round = 0; round < 3; round++) { for (auto& q : p) q.got.clear(); if (round) for (auto& q : p) CHECK(!L(cellVdecStartSeq, q.handle)); go(c, 2, [&](Ppu& c, int me) { auto& in = me ? b : a; for (u32 i = 0; i < in.size(); i++) send(c, p[me], in[i], i); finish_sequence(c, p[me]); }); for (int me = 0; me < 2; me++) { CHECK(p[me].got.size() == 48); u32 wrong = 0; for (u32 i = 0; i < 48 && i < p[me].got.size(); i++) wrong += (me ? wb : wa)[i].second != p[me].got[i].picture; CHECK(!wrong); } } for (auto& q : p) CHECK(!L(cellVdecClose, q.handle));
}
static void leaks(Ppu& c) {  // a movie after a movie: threads and memory come back
    struct Held { u64 stacks, handles, bytes; }; auto held = [] { Held h; h.stacks = stack_memory.used.size(); DWORD n = 0; GetProcessHandleCount(GetCurrentProcess(), &n); h.handles = n; PROCESS_MEMORY_COUNTERS_EX x{}; K32GetProcessMemoryInfo(GetCurrentProcess(), (PROCESS_MEMORY_COUNTERS*)&x, sizeof x); h.bytes = x.PrivateUsage; return h; };
    auto in = units("unlock.avi", 0, 6); Held first{}; static Player p; p.keep = false; for (int i = 0; i < 40; i++) { p.sent = p.done = 0; p.thread = 0; open(c, p, 0); for (u32 k = 0; k < 6; k++) send(c, p, in[k], k); finish_sequence(c, p); CHECK(!L(cellVdecClose, p.handle)); Sleep(5); if (i == 9) first = held(); } CHECK(p.got.size() == 240);
    Held h = held(); printf("  after 30 more movies: %lld stacks, %lld handles, %.1f MB more\n", (s64)(h.stacks - first.stacks), (s64)(h.handles - first.handles), (s64)(h.bytes - first.bytes) / 1e6); CHECK(h.stacks == first.stacks && h.handles < first.handles + 20 && (s64)(h.bytes - first.bytes) < 30000000);
}
static Test t1("movies", movies), t2("colours", colours), t3("moviestates", states), t4("damaged", damaged), t5("twomovies", two_movies), t6("movieleaks", leaks);
static const u32 RESIZE_BITS[] = { 16, 18, 21 };                       // found by trying: these give 1296 x 720 and the like
static void resized(Ppu& c) {  // one wrong bit in the second description of the picture: no picture of another size may reach the game, whose buffer fits the first one
    auto in = units("c1.avi", 0, 24); auto& u = in[12]; size_t k = 0; while (k + 40 < u.size() && !(!u[k] && !u[k + 1] && u[k + 2] == 1 && (u[k + 3] & 31) == 7)) k++; CHECK(k + 40 < u.size()); u32 lost = 0;
    for (u32 bit : RESIZE_BITS) { u[k + 7 + bit / 8] ^= 1 << bit % 8; static Player p; p.keep = false; p.sent = p.done = p.ended = 0; p.thread = 0; p.got.clear(); open(c, p, 0); for (u32 i = 0; i < 24; i++) send(c, p, in[i], i); finish_sequence(c, p); CHECK(p.done == 24); u32 bad = 0; for (auto& q : p.got) bad += q.width != 1280 || q.height != 720; CHECK(!bad); lost += p.got.size() < 24; CHECK(!L(cellVdecClose, p.handle)); u[k + 7 + bit / 8] ^= 1 << bit % 8; }
    CHECK(lost); printf("  %u of %zu wrong bits cost pictures\n", lost, std::size(RESIZE_BITS));
}
static Test t7("resized", resized);

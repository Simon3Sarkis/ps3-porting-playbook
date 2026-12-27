// Calls that were missing: the display's second signal, answers of the chip by their place, a mapping taken back by the chip's address, what a controller can do, UTF-16, seconds since 1970, an error by its number
#include "test.h"
#include "dialogs.h"
static std::atomic<u32> seen; static u32 seen_with; static u64 on_second(Ppu& c, u8*) { seen_with = (u32)c.r[3]; seen++; return 0; }
static void second_signal(Ppu& c) {
    u32 p = mem(16), h = mem(4), ring = user_memory.take(0x100000, 0x100000), io = user_memory.take(0x100000, 0x100000); CHECK(!L(_cellGcmInitBody, p, 0x10000, 0x100000, ring));
    CHECK(!L(cellGcmSetSecondVFrequency, 1)); seen = 0; CHECK(!L(cellGcmSetSecondVHandler, native_descriptor(on_second)));
    bool steady = false, fresh = false; for (u32 i = 0; i < 10 && !steady; i++) { const u32 from = seen; const u64 t = micros(); Sleep(500); const double a_second = (seen - from) * 1e6 / (double)(micros() - t); steady = a_second > 48 && a_second < 72; } CHECK(steady); CHECK(seen_with == 1); for (u32 i = 0; i < 100 && !fresh; i++) { const u64 a = L(cellGcmGetLastSecondVTime); fresh = a && micros() - a < 60000; if (!fresh) Sleep(10); } CHECK(fresh);      // several tries: on a busy PC a thread waits for a processor now and then
    CHECK(!L(cellGcmSetSecondVFrequency, 3)); L(cellGcmSetSecondVFrequency, 0); L(cellGcmSetSecondVFrequency, 4); Sleep(40); const u32 k = seen; Sleep(100); CHECK(seen == k); CHECK(!L(cellGcmSetSecondVFrequency, 1)); CHECK(!L(cellGcmSetSecondVHandler, 0)); Sleep(40); const u32 e = seen; Sleep(100); CHECK(seen == e);
    // answers by place: those in the chip's memory stand in a row, those in main memory where the game has mapped them
    const u32 r = (u32)L(cellGcmGetReportDataAddressLocation, 0, 0); CHECK(r && L(cellGcmGetReportDataAddressLocation, 7, 0) == r + 112); st32(g + r + 112 + 8, 0x4711); CHECK(L(cellGcmGetReportDataLocation, 7, 0) == 0x4711); CHECK(!L(cellGcmGetReportDataAddressLocation, 0x800, 0));
    for (u32 far_ : { 0x0E100000u, 0x0F000000u }) { CHECK(!L(cellGcmMapEaIoAddress, io, far_, 0x100000)); CHECK(L(cellGcmGetReportDataAddressLocation, (far_ - 0x0E000000) / 16, 1) == (far_ < 0x0F000000 ? io : 0)); CHECK(!L(cellGcmUnmapIoAddress, far_)); }      // sixteen megabytes of them, and none behind
    CHECK(!L(cellGcmMapEaIoAddress, io, 0x0E000000, 0x100000)); CHECK(L(cellGcmGetReportDataAddressLocation, 0, 1) == io); CHECK(L(cellGcmGetReportDataAddressLocation, 3, 1) == io + 48); st32(g + io + 56, 0x815); CHECK(L(cellGcmGetReportDataLocation, 3, 1) == 0x815);
    CHECK(!L(cellGcmUnmapIoAddress, 0x0E000000)); CHECK(L(cellGcmUnmapIoAddress, 0x0E000000) == 0xFFFFFFFF802100FFull); CHECK(L(cellGcmUnmapIoAddress, 0x20000000) == 0xFFFFFFFF802100FFull); CHECK(L(cellGcmIoOffsetToAddress, 0x0E000000, h) == 0xFFFFFFFF802100FFull); CHECK(L(cellGcmAddressToOffset, io, h) != 0); CHECK(!L(cellGcmMapEaIoAddress, io, 0x0E000000, 0x100000)); CHECK(!L(cellGcmUnmapIoAddress, 0x0E000000));
    // of a larger piece only the megabyte that is named, on both sides, like cellGcmUnmapEaIoAddress. Our choice: whoever learns that the console takes the whole piece changes this line
    const u32 three = user_memory.take(0x300000, 0x100000); CHECK(!L(cellGcmMapEaIoAddress, three, 0x0E000000, 0x300000)); CHECK(!L(cellGcmUnmapIoAddress, 0x0E000000)); CHECK(L(cellGcmAddressToOffset, three, h) != 0); for (u32 k : { 0x100000u, 0x200000u }) { CHECK(!L(cellGcmAddressToOffset, three + k, h) && rd(h) == 0x0E000000 + k); CHECK(!L(cellGcmIoOffsetToAddress, 0x0E000000 + k, h) && rd(h) == three + k); CHECK(!L(cellGcmUnmapIoAddress, 0x0E000000 + k)); }
}
static void utf16(Ppu& c) {
    u32 a = mem(64), b = mem(64), x = mem(64), n = mem(4), k = mem(4); const u8 text8[] = { 'A', 0xC3, 0xA9, 0xE2, 0x82, 0xAC, 0xF0, 0x9F, 0x98, 0x80, 0 }; const u16 text16[] = { 'A', 0xE9, 0x20AC, 0xD83D, 0xDE00, 0 }; memcpy(g + a, text8, 11);
    st32(g + n, 11); st32(g + k, 32); CHECK(!L(UTF8stoUTF16s, a, n, b, k)); CHECK(rd(k) == 6); for (u32 i = 0; i < 6; i++) CHECK(ld16(g + b + 2 * i) == text16[i]);
    st32(g + n, 6); st32(g + k, 64); CHECK(!L(UTF16stoUTF8s, b, n, x, k)); CHECK(rd(k) == 11 && !memcmp(g + x, text8, 11)); st32(g + n, 6); st32(g + k, 0); CHECK(!L(UTF16stoUTF8s, b, n, 0, k)); CHECK(rd(k) == 11);
    memset(g + x, 0xEE, 64); st32(g + n, 6); st32(g + k, 9); CHECK(L(UTF16stoUTF8s, b, n, x, k) == 2); CHECK(rd(k) == 6 && rd(n) == 3 && g[x + 6] == 0xEE); st32(g + n, 11); st32(g + k, 4); st16(g + b + 6, 0x7777); CHECK(L(UTF8stoUTF16s, a, n, b, k) == 2); CHECK(rd(k) == 3 && rd(n) == 5 && ld16(g + b + 6) == 0x7777);
    st16(g + b, 0xD83D); st16(g + b + 2, 'A'); st32(g + n, 2); st32(g + k, 64); CHECK(L(UTF16stoUTF8s, b, n, x, k) == 1); st16(g + b + 2, 0xDE00); st32(g + n, 1); st32(g + k, 64); CHECK(L(UTF16stoUTF8s, b, n, x, k) == 1); const u8 wrong[3][4] = { { 0xF0, 0x80, 0x80, 0x80 }, { 0xF4, 0x90, 0x80, 0x80 }, { 0xF0, 0x9F, 0x98, 'A' } }; for (auto& w : wrong) { memcpy(g + a, w, 4); st32(g + n, 4); st32(g + k, 32); CHECK(L(UTF8stoUTF16s, a, n, b, k) == 1); }
    memcpy(g + a, text8 + 6, 3); g[a + 3] = 0x80; st32(g + n, 3); st32(g + k, 32); CHECK(L(UTF8stoUTF16s, a, n, b, k) == 1);
}
static void since_1970(Ppu& c) {
    u32 p = mem(16), t = mem(8); auto at = [&](u32 y, u32 mo, u32 d, u32 h, u32 mi, u32 s) { const u32 v[6] = { y, mo, d, h, mi, s }; for (u32 i = 0; i < 6; i++) st16(g + p + 2 * i, v[i]); st32(g + p + 12, 999999); st64(g + t, 77); return L(cellRtcGetTime_t, p, t); };
    CHECK(!at(1970, 1, 1, 0, 0, 0) && !ld64(g + t)); CHECK(!at(2008, 8, 31, 12, 34, 56) && ld64(g + t) == 1220186096); CHECK(!at(2000, 2, 29, 23, 59, 59) && ld64(g + t) == 951868799); CHECK(!at(2040, 1, 1, 0, 0, 0) && ld64(g + t) == 2208988800ull); CHECK(at(1969, 12, 31, 23, 59, 59) == 0xFFFFFFFF80010603ull && !ld64(g + t)); CHECK(L(cellRtcGetTime_t, 0, t) == 0xFFFFFFFF80010602ull); CHECK(L(cellRtcGetTime_t, p, 0) == 0xFFFFFFFF80010602ull);
}
static void what_pads_can(Ppu& c) {
    u32 a = mem(192); const bool mine = !L(cellPadInit, 7); u32 i = mem(192); CHECK(!L(cellPadGetInfo2, i)); memset(g + a, 0xEE, 192); const u64 r = L(cellPadGetCapabilityInfo, 0, a);
    if (rd(i + 12) & 1) { CHECK(!r); CHECK(rd(a) == rd(i + 68)); for (u32 k = 4; k < 128; k++) CHECK(!g[a + k]); } else CHECK(r && rd(a) == 0xEEEEEEEE); CHECK(g[a + 128] == 0xEE); CHECK(L(cellPadGetCapabilityInfo, 200, a) != 0); if (mine) CHECK(!L(cellPadEnd));
}
static u32 button, own, answers; static u64 on_button(Ppu& c, u8*) { button = (u32)c.r[3]; own = (u32)c.r[4]; answers++; return 0; }
static void error_by_number(Ppu& c) {
    CHECK(!L(cellMsgDialogOpenErrorCode, 0x80130183, 0, 0, 0)); CHECK(L(cellMsgDialogOpenErrorCode, 0x80130183, 0, 0, 0) == 0xFFFFFFFF8002B101ull); CHECK(!L(cellMsgDialogAbort));
    // the number stands in the text, and the answer reaches the game's function with the game's own value
    player_decides = true; button = own = answers = 0; CHECK(!L(cellMsgDialogOpenErrorCode, 0x8001002B, native_descriptor(on_button), 0x5A17, 0)); Dialog d; const u32 id = dialog_in_front(d); CHECK(id && d.error && d.buttons == Buttons::OK && d.text.find("8001002B") != d.text.npos);
    run_system_calls(c); CHECK(!answers); dialog_answer(id, Answer::YES); run_system_calls(c); CHECK(answers == 1 && button == 1 && own == 0x5A17); player_decides = false; CHECK(!L(cellMsgDialogAbort));
}
static Test t1("secondv", second_signal), t2("utf16", utf16), t3("since1970", since_1970), t4("padcan", what_pads_can), t5("errorcode", error_by_number);

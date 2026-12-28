// cpu_sensors_test: the readers of CPU temperature and power (shared/ui/overlay/cpu_sensors.h) with made-up shared memory, whole and broken. cpu_sensors_test [show]: also what this PC gives now
#include <algorithm>
#include <cstddef>
#include <cstdio>
#include "../shared/ui/overlay/cpu_sensors.h"
using namespace rex::ui::overlay_sensors; static int checks, failed; static void check(bool ok, const char* w, int l) { checks++; if (!ok) { failed++; printf("FAILED line %d: %s\n", l, w); } }
#define CHECK(x) check(bool(x), #x, __LINE__)
struct Fake {                                                          // a memory of `bytes`, whose last page ends right behind it: who reads too far is stopped
  HANDLE h; uint8_t* b; std::wstring name; size_t bytes;
  explicit Fake(size_t n) : name(L"sensors_test_" + std::to_wstring(GetCurrentProcessId()) + L"_" + std::to_wstring(checks)), bytes((n + 4095) / 4096 * 4096) { h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, DWORD(bytes), name.c_str()); b = (uint8_t*)MapViewOfFile(h, FILE_MAP_WRITE, 0, 0, 0); memset(b, 0, bytes); }
  ~Fake() { UnmapViewOfFile(b); CloseHandle(h); }
  void u32(size_t at, uint32_t v) { memcpy(b + at, &v, 4); }
  void head(uint32_t n, uint32_t time, uint32_t entry = 1324, uint32_t hs = 32) { u32(0, 0x4D41484D); u32(4, 0x20000); u32(8, hs); u32(12, n); u32(16, entry); u32(20, time); }
  void put(int i, const char* n, float v, uint32_t what = 0) { uint8_t* e = b + 32 + i * 1324; strcpy((char*)e, n); memcpy(e + 1300, &v, 4); memcpy(e + 1320, &what, 4); }
};
int main(int argc, char**) {
  const int64_t now = 1798350000; float t, w; auto read = [&](Fake& f, int64_t at = 1798350000) { Afterburner a(f.name.c_str()); return a.Read(t, w, at); };
  { Fake f(32 + 4 * 1324); f.head(4, now - 1); f.put(0, "GPU temperature", 71); f.put(1, "CPU3 temperature", 61, 0x80); f.put(2, "CPU temperature", 53.25f, 0x80); f.put(3, "CPU power", 38.66f); CHECK(read(f) && t == 53.25f && w == 38.66f); CHECK(!read(f, now + 60) && t == kNoTemp && w == kNoWatts); CHECK(!read(f, now - 60));
    f.put(2, "CPU temperature", NAN); CHECK(read(f) && t == 61); f.put(2, "CPU temperature", 9000); f.put(3, "CPU power", -4); CHECK(read(f) && t == 61 && w == kNoWatts);
    f.u32(0, 0xDEAD); CHECK(!read(f)); f.head(0, now); CHECK(!read(f) && t == kNoTemp); f.head(4, now, 1324, 0xFFFFFFF0u); CHECK(!read(f)); f.head(0xFFFFFFFFu, now); CHECK(!read(f)); f.head(4, now, 0); CHECK(!read(f)); f.head(4, now, 1303); CHECK(!read(f)); f.head(4, now, 0xFFFFFFFFu); CHECK(!read(f)); f.head(4, now, 1324, 0); CHECK(!read(f)); f.head(200, now); CHECK(!read(f)); }
  { Fake f(4096); f.head(4, now); f.put(0, "CPU power", 90); CHECK(read(f) == false); f.head(2, now); f.put(1, "CPU5 temperature", 44, 0x80); CHECK(read(f) && w == 90 && t == 44); memset(f.b + 32, 'A', 1324); CHECK(read(f) && w == kNoWatts); }      // four entries do not fit into 4096 bytes
  { Fake f(32 + 1324); f.head(1, now); f.put(0, "CPU power", 50); Afterburner a(f.name.c_str()); CHECK(a.Read(t, w, now) && w == 50); f.u32(0, 0); CHECK(!a.Read(t, w, now)); CHECK(!a.Read(t, w, now)); }      // it closes while the game runs
  { Afterburner a(L"nothing_of_this_name"); CHECK(!a.Read(t, w, now)); }
  CHECK(EnergyMeter::Package(L"RAPL_Package0_PKG") && EnergyMeter::Package(L"rapl_package12_pkg") && !EnergyMeter::Package(L"RAPL_Package0_Core1_CORE") && !EnergyMeter::Package(L"_Total") && !EnergyMeter::Package(L"RAPL_Package_PKG") && !EnergyMeter::Package(L"RAPL_Package0_PKG2") && !EnergyMeter::Package(L"RAPL_Package0_DRAM"));
  Choose(60, 80, 40, 50, 38, t, w); CHECK(t == 60 && w == 40); Choose(kNoTemp, 80, kNoWatts, 50, 38, t, w); CHECK(t == 50 && w == 80); Choose(kNoTemp, kNoWatts, kNoWatts, kNoTemp, 38, t, w); CHECK(t == kNoTemp && w == 38); Choose(NAN, NAN, 0, 0, 0, t, w); CHECK(t == kNoTemp && w == kNoWatts);
  EnergyMeter e; float first = e.Watts(); if (argc > 1) { Afterburner a; for (int i = 0; i < 3; i++) { Sleep(700); const float x = e.Watts(); const bool r = a.Read(t, w); printf("this PC: Windows %.1f W (first look %.1f), Afterburner %s %.1f C %.1f W\n", x, first, r ? "there" : "not there", t, w); } }
  printf("%d of %d right\n", checks - failed, checks); return failed != 0;
}

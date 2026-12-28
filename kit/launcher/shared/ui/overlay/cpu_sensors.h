// CPU temperature and power on Windows without administrator rights, from what is there: Windows' energy counters (power) and the shared memory of MSI Afterburner (both). HWiNFO: fps_overlay.cpp.
// Measured on a Ryzen 9 9950X3D, 27 December 2026. launcher/tests/cpu_sensors_test.cpp feeds the reader with made-up memory, broken sizes too.
#pragma once
#ifdef _WIN32
#include <windows.h>
#include <pdh.h>
#include <pdhmsg.h>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>
namespace rex::ui::overlay_sensors {
constexpr float kNoTemp = -1000.0f, kNoWatts = -1.0f;
inline bool GoodTemp(float t) { return std::isfinite(t) && t > 0.0f && t < 130.0f; }
inline bool GoodWatts(float w) { return std::isfinite(w) && w > 0.0f && w < 1500.0f; }

// \Energy Meter(RAPL_Package<n>_PKG)\Power, milliwatts, all packages together. Not every PC has it. pdh.dll is loaded when it is asked for the first time
class EnergyMeter {
 public:
  ~EnergyMeter() { if (query_) close_(query_); if (dll_) FreeLibrary(dll_); }
  float Watts() {
    if (!tried_) { tried_ = true; Open(); }
    if (!query_ || collect_(query_) != ERROR_SUCCESS) return kNoWatts;
    DWORD bytes = 0, items = 0;
    if (array_(counter_, PDH_FMT_DOUBLE, &bytes, &items, nullptr) != (PDH_STATUS)PDH_MORE_DATA || !bytes || bytes > (1u << 20)) return kNoWatts;
    std::vector<std::max_align_t> room(bytes / sizeof(std::max_align_t) + 1); auto* v = reinterpret_cast<PDH_FMT_COUNTERVALUE_ITEM_W*>(room.data());
    if (array_(counter_, PDH_FMT_DOUBLE, &bytes, &items, v) != ERROR_SUCCESS) return kNoWatts;
    double sum = 0; bool any = false;
    for (DWORD i = 0; i < items; ++i) if (v[i].szName && Package(v[i].szName) && (v[i].FmtValue.CStatus == PDH_CSTATUS_VALID_DATA || v[i].FmtValue.CStatus == PDH_CSTATUS_NEW_DATA)) { sum += v[i].FmtValue.doubleValue; any = true; }
    const float w = float(sum / 1000.0); return any && GoodWatts(w) ? w : kNoWatts;
  }
  static bool Package(const wchar_t* n) {                              // RAPL_Package0_PKG, not RAPL_Package0_Core3_CORE and not _Total
    static constexpr wchar_t kHead[] = L"RAPL_Package"; if (_wcsnicmp(n, kHead, 12)) return false; n += 12; if (*n < L'0' || *n > L'9') return false; while (*n >= L'0' && *n <= L'9') ++n; return !_wcsicmp(n, L"_PKG");
  }
 private:
  void Open() {
    dll_ = LoadLibraryExW(L"pdh.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32); if (!dll_) return;
    auto get = [&](auto& f, const char* n) { f = reinterpret_cast<std::remove_reference_t<decltype(f)>>(reinterpret_cast<void*>(GetProcAddress(dll_, n))); return f != nullptr; };
    decltype(&PdhOpenQueryW) open = nullptr; decltype(&PdhAddEnglishCounterW) add = nullptr;      // English: the names of counters are translated in other Windows
    if (!get(open, "PdhOpenQueryW") || !get(add, "PdhAddEnglishCounterW") || !get(collect_, "PdhCollectQueryData") || !get(array_, "PdhGetFormattedCounterArrayW") || !get(close_, "PdhCloseQuery")) return;
    if (open(nullptr, 0, &query_) != ERROR_SUCCESS) { query_ = nullptr; return; }
    if (add(query_, L"\\Energy Meter(*)\\Power", 0, &counter_) != ERROR_SUCCESS || collect_(query_) != ERROR_SUCCESS) { close_(query_); query_ = nullptr; }
  }
  HMODULE dll_ = nullptr; bool tried_ = false; PDH_HQUERY query_ = nullptr; PDH_HCOUNTER counter_ = nullptr;
  decltype(&PdhCollectQueryData) collect_ = nullptr; decltype(&PdhGetFormattedCounterArrayW) array_ = nullptr; decltype(&PdhCloseQuery) close_ = nullptr;
};

// "MAHMSharedMemory": signature 'MAHM', version, size of the head, entries, size of an entry, time of the last reading (seconds since 1970; it moves every two seconds here). An entry: its name (never translated;
// the translated one is another field), 260 bytes; value at 1300; what it is at 1320 (0x80: a temperature of the CPU). Closed: the signature changes, or the time stands still
class Afterburner {
 public:
  explicit Afterburner(const wchar_t* name = L"MAHMSharedMemory") : name_(name) {}
  ~Afterburner() { Close(); }
  bool Read(float& temp, float& watts, int64_t now = int64_t(std::time(nullptr))) {
    temp = kNoTemp; watts = kNoWatts; const auto clock = std::chrono::steady_clock::now();
    if (!view_ && clock >= next_try_) { next_try_ = clock + std::chrono::seconds(5); Open(); }
    if (!view_) return false;
    const auto* b = static_cast<const uint8_t*>(view_); auto u32 = [&](size_t at) { uint32_t v; std::memcpy(&v, b + at, 4); return v; };
    if (size_ < 24 || u32(0) != 0x4D41484Du) { Close(); return false; }
    const size_t head = u32(8), count = u32(12), entry = u32(16); const int64_t age = now - int64_t(u32(20));
    if (age > 15 || age < -15) { Close(); return false; }              // old values of a program that has gone: let go, so that its memory can go too
    if (head < 24 || head > size_ || entry < 1304 || count > 4096 || count > (size_ - head) / entry) return false;
    float cores = kNoTemp;
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* e = b + head + i * entry; char n[33]; std::memcpy(n, e, 32); n[32] = 0; float v; std::memcpy(&v, e + 1300, 4); uint32_t what = 0; if (entry >= 1324) std::memcpy(&what, e + 1320, 4);
      if (!std::strcmp(n, "CPU temperature")) { if (GoodTemp(v)) temp = v; }
      else if (!std::strcmp(n, "CPU power")) { if (GoodWatts(v)) watts = v; }
      else if (what == 0x80 && GoodTemp(v) && v > cores) cores = v;      // only single cores are there: the warmest
    }
    if (temp == kNoTemp) temp = cores; return temp != kNoTemp || watts != kNoWatts;
  }
 private:
  void Open() {
    mapping_ = OpenFileMappingW(FILE_MAP_READ, FALSE, name_.c_str()); if (!mapping_) return; view_ = MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0); MEMORY_BASIC_INFORMATION i = {};
    if (!view_ || !VirtualQuery(view_, &i, sizeof i)) { Close(); return; } size_ = i.RegionSize;
  }
  void Close() { if (view_) UnmapViewOfFile(view_); if (mapping_) CloseHandle(mapping_); view_ = nullptr; mapping_ = nullptr; size_ = 0; }
  std::wstring name_; HANDLE mapping_ = nullptr; const void* view_ = nullptr; size_t size_ = 0; std::chrono::steady_clock::time_point next_try_{};
};
// Which source counts. Temperature: HWiNFO, Afterburner. Power: Windows, HWiNFO, Afterburner
inline void Choose(float hw_temp, float hw_watts, float win_watts, float ab_temp, float ab_watts, float& temp, float& watts) {
  temp = GoodTemp(hw_temp) ? hw_temp : GoodTemp(ab_temp) ? ab_temp : kNoTemp; watts = GoodWatts(win_watts) ? win_watts : GoodWatts(hw_watts) ? hw_watts : GoodWatts(ab_watts) ? ab_watts : kNoWatts;
}
}  // namespace rex::ui::overlay_sensors
#endif

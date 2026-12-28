/**
 * @file        ui/overlay/fps_overlay.cpp
 *
 * @brief       The performance overlay: frame rate (Basic); frame time and its graph, CPU, GPU,
 *              RAM, VRAM, temperatures and power (Advanced), in the game's style and away from
 *              its HUD. See fps_overlay.h and perf_overlay.h.
 *
 * Data, all without new libraries: the presenter's guest frame statistics (frame rate, frame
 * time); Windows (GetSystemTimes for CPU use, the process's working set for RAM); DXGI's video
 * memory info for the adapter the game uses (VRAM); NVML loaded from the NVIDIA driver at run
 * time (GPU use, temperature, power); HWiNFO's shared memory when the player runs HWiNFO with
 * "Shared Memory Support", MSI Afterburner's shared memory and Windows' own energy counters (CPU
 * temperature and power; cpu_sensors.h). What this PC does not give is left out. The values
 * are read on a thread of the overlay's own, a few times a second; the render thread only
 * copies them.
 *
 * Changed for the Twisted Metal PC port: a class without the SDK's dialog, presenter and cvars.
 *
 * @copyright   Copyright (c) 2026 Tom Clay <tomc@tctechstuff.com>
 *              All rights reserved.
 *
 * @license     BSD 3-Clause License
 *              See LICENSE file in the project root for full license text.
 */
#include "fps_overlay.h"
#include "overlay_text.h"
#include "cpu_sensors.h"

#ifdef _WIN32
#pragma comment(lib, "dxgi.lib")
#endif
#include <algorithm>
#include <array>
#include <atomic>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

#include <format>
#include <imgui.h>

#include <windows.h>
#ifdef _WIN32
#include <dxgi1_4.h>
#endif
#include <psapi.h>

namespace rex::ui {

namespace {

using overlay_text::GlyphSet;
using overlay_text::MakeGlyphSet;
using overlay_text::RasterizeFont;
using overlay_text::TextFont;
using overlay_text::Upper;
using perf_overlay::Font;
using perf_overlay::Rect;
using perf_overlay::Theme;

ImU32 ToImColor(uint32_t rgba) {
  return IM_COL32((rgba >> 24) & 0xFF, (rgba >> 16) & 0xFF, (rgba >> 8) & 0xFF, rgba & 0xFF);
}

// ---------------------------------------------------------------------------------------------
// Values read off the render thread.

struct Sample {
  float cpu_percent = -1.0f;
  float cpu_temp = -1000.0f;
  float cpu_watts = -1.0f;
  float gpu_percent = -1.0f;
  float gpu_temp = -1000.0f;
  float gpu_watts = -1.0f;
  double ram_gb = -1.0;
  double vram_gb = -1.0;
};

// NVML, loaded from the driver (no SDK, no import library).
struct Nvml {
  using Device = void*;
  struct Utilization {
    unsigned int gpu;
    unsigned int memory;
  };
  using InitFn = int (*)();
  using ShutdownFn = int (*)();
  using CountFn = int (*)(unsigned int*);
  using HandleFn = int (*)(unsigned int, Device*);
  using NameFn = int (*)(Device, char*, unsigned int);
  using UtilizationFn = int (*)(Device, Utilization*);
  using TemperatureFn = int (*)(Device, int, unsigned int*);
  using PowerFn = int (*)(Device, unsigned int*);

  HMODULE module = nullptr;
  ShutdownFn shutdown = nullptr;
  UtilizationFn utilization = nullptr;
  TemperatureFn temperature = nullptr;
  PowerFn power = nullptr;
  Device device = nullptr;

  // The NVML device named `adapter_name` (the DXGI adapter the game draws on), else the first.
  bool Load(const std::string& adapter_name) {
    module = LoadLibraryExW(L"nvml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!module) {
      wchar_t path[MAX_PATH];
      DWORD n = GetEnvironmentVariableW(L"ProgramW6432", path, MAX_PATH);
      if (n && n < MAX_PATH - 64) {
        std::wstring full = std::wstring(path) + L"\\NVIDIA Corporation\\NVSMI\\nvml.dll";
        module = LoadLibraryExW(full.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
      }
    }
    if (!module) {
      return false;
    }
    auto init = reinterpret_cast<InitFn>(GetProcAddress(module, "nvmlInit_v2"));
    shutdown = reinterpret_cast<ShutdownFn>(GetProcAddress(module, "nvmlShutdown"));
    auto count = reinterpret_cast<CountFn>(GetProcAddress(module, "nvmlDeviceGetCount_v2"));
    auto handle =
        reinterpret_cast<HandleFn>(GetProcAddress(module, "nvmlDeviceGetHandleByIndex_v2"));
    auto name = reinterpret_cast<NameFn>(GetProcAddress(module, "nvmlDeviceGetName"));
    utilization =
        reinterpret_cast<UtilizationFn>(GetProcAddress(module, "nvmlDeviceGetUtilizationRates"));
    temperature =
        reinterpret_cast<TemperatureFn>(GetProcAddress(module, "nvmlDeviceGetTemperature"));
    power = reinterpret_cast<PowerFn>(GetProcAddress(module, "nvmlDeviceGetPowerUsage"));
    if (!init || !shutdown || !count || !handle || init() != 0) {
      FreeLibrary(module);
      module = nullptr;
      return false;
    }
    unsigned int devices = 0;
    count(&devices);
    for (unsigned int i = 0; i < devices; ++i) {
      Device d = nullptr;
      if (handle(i, &d) != 0) {
        continue;
      }
      char device_name[96] = {};
      if (!device) {
        device = d;
      }
      if (name && name(d, device_name, sizeof(device_name)) == 0 && adapter_name == device_name) {
        device = d;
        break;
      }
    }
    if (!device) {
      Unload();
      return false;
    }
    return true;
  }
  void Unload() {
    if (module) {
      if (shutdown) {
        shutdown();
      }
      FreeLibrary(module);
      module = nullptr;
    }
    device = nullptr;
  }
};

// HWiNFO's sensor shared memory (HWiNFO_SENSORS_SHARED_MEM2, packed): read by offsets.
class HwInfo {
 public:
  ~HwInfo() { Close(); }
  // CPU temperature (C) and package power (W) from HWiNFO's readings, or false.
  bool Read(float& temp, float& watts) {
    const auto now = std::chrono::steady_clock::now();
    if (!view_ && now >= next_try_) {
      next_try_ = now + std::chrono::seconds(5);
      Open();
    }
    if (!view_) {
      return false;
    }
    const auto* base = static_cast<const uint8_t*>(view_);
    auto u32 = [&](size_t offset) {
      uint32_t v;
      std::memcpy(&v, base + offset, 4);
      return v;
    };
    if (size_ < 48 || u32(0) != 0x53695748u) {  // 'HWiS'; 'DEAD' when HWiNFO stopped sharing
      Close();
      return false;
    }
    const size_t offset = u32(32), element = u32(36), count = u32(40);
    if (element < 292 || offset > size_ || count > (size_ - offset) / element) {
      return false;
    }
    // Most specific label first: AMD, Intel, then general ones.
    static constexpr const char* kTemps[] = {"CPU (Tctl/Tdie)", "CPU Package", "CPU (Tctl)",
                                             "CPU Die (average)", "Core Max", "CPU"};
    static constexpr const char* kPowers[] = {"CPU Package Power", "CPU PPT", "CPU Power"};
    int best_temp = int(std::size(kTemps)), best_power = int(std::size(kPowers));
    temp = -1000.0f;
    watts = -1.0f;
    for (size_t i = 0; i < count; ++i) {
      const uint8_t* r = base + offset + i * element;
      uint32_t type;
      std::memcpy(&type, r, 4);
      if (type != 1 && type != 5) {  // SENSOR_TYPE_TEMP, SENSOR_TYPE_POWER
        continue;
      }
      char label[129];
      std::memcpy(label, r + 12, 128);  // szLabelOrig
      label[128] = '\0';
      double value;
      std::memcpy(&value, r + 284, 8);
      if (type == 1) {
        for (int k = 0; k < best_temp; ++k) {
          if (std::strcmp(label, kTemps[k]) == 0) {
            best_temp = k;
            temp = float(value);
          }
        }
      } else {
        for (int k = 0; k < best_power; ++k) {
          if (std::strcmp(label, kPowers[k]) == 0) {
            best_power = k;
            watts = float(value);
          }
        }
      }
    }
    return best_temp < int(std::size(kTemps)) || best_power < int(std::size(kPowers));
  }

 private:
  void Open() {
    const std::string name = std::string("Global\\HWiNFO_SENS_SM2");
    if (name.empty()) {
      return;
    }
    std::wstring wide(name.begin(), name.end());
    mapping_ = OpenFileMappingW(FILE_MAP_READ, FALSE, wide.c_str());
    if (!mapping_) {
      return;
    }
    view_ = MapViewOfFile(mapping_, FILE_MAP_READ, 0, 0, 0);
    MEMORY_BASIC_INFORMATION info = {};
    if (!view_ || !VirtualQuery(view_, &info, sizeof(info))) {
      Close();
      return;
    }
    size_ = info.RegionSize;
  }
  void Close() {
    if (view_) {
      UnmapViewOfFile(view_);
      view_ = nullptr;
    }
    if (mapping_) {
      CloseHandle(mapping_);
      mapping_ = nullptr;
    }
    size_ = 0;
  }
  HANDLE mapping_ = nullptr;
  const void* view_ = nullptr;
  size_t size_ = 0;
  std::chrono::steady_clock::time_point next_try_{};
};

// Reads the values on its own thread while the overlay exists; also asks the game for its font.
class Sampler {
 public:
  Sampler() : thread_([this] { Run(); }) {}
  ~Sampler() {
    {
      std::lock_guard lock(mutex_);
      stop_ = true;
    }
    wake_.notify_all();
    thread_.join();
  }
  void SetAdvanced(bool advanced) {
    if (advanced_.exchange(advanced) != advanced && advanced) {
      wake_.notify_all();
    }
  }
  Sample Latest() {
    std::lock_guard lock(mutex_);
    return latest_;
  }

 private:
  void Run() {
    perf_overlay::LoadGameFont();
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    std::unique_lock lock(mutex_);
    while (!stop_) {
      if (advanced_.load()) {
        lock.unlock();
        Sample sample = Read();
        lock.lock();
        latest_ = sample;
      }
      perf_overlay::LoadGameFont();
      wake_.wait_for(lock, std::chrono::milliseconds(250),
                     [this] { return stop_; });
    }
    lock.unlock();
#ifndef _WIN32
  }
#include "../../../../runtime/linux/sensors.inl"
#else
    nvml_.Unload();
    for (auto& a : adapters_) {
      a.adapter->Release();
    }
    adapters_.clear();
  }

  Sample Read() {
    Sample s;
    FILETIME idle, kernel, user;
    if (GetSystemTimes(&idle, &kernel, &user)) {
      auto u64 = [](const FILETIME& t) {
        return (uint64_t(t.dwHighDateTime) << 32) | t.dwLowDateTime;
      };
      const uint64_t i = u64(idle), total = u64(kernel) + u64(user);  // kernel includes idle
      if (last_total_ && total > last_total_) {
        const double busy = 1.0 - double(i - last_idle_) / double(total - last_total_);
        s.cpu_percent = float(std::clamp(busy, 0.0, 1.0) * 100.0);
      }
      last_idle_ = i;
      last_total_ = total;
    }
    PROCESS_MEMORY_COUNTERS memory = {};
    memory.cb = sizeof(memory);
    if (K32GetProcessMemoryInfo(GetCurrentProcess(), &memory, sizeof(memory))) {
      s.ram_gb = double(memory.WorkingSetSize) / (1024.0 * 1024.0 * 1024.0);
    }
    // VRAM: this process's use of the adapter it uses most (the one the game draws on).
    if (!adapters_tried_) {
      adapters_tried_ = true;
      IDXGIFactory1* factory = nullptr;
      if (SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) {
        IDXGIAdapter1* adapter1 = nullptr;
        for (UINT i = 0; factory->EnumAdapters1(i, &adapter1) != DXGI_ERROR_NOT_FOUND; ++i) {
          DXGI_ADAPTER_DESC1 desc;
          IDXGIAdapter3* adapter3 = nullptr;
          if (SUCCEEDED(adapter1->GetDesc1(&desc)) && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) &&
              SUCCEEDED(adapter1->QueryInterface(IID_PPV_ARGS(&adapter3)))) {
            std::string name;
            for (const wchar_t* c = desc.Description; *c; ++c) {
              name.push_back(*c < 128 ? char(*c) : '?');
            }
            adapters_.push_back({adapter3, desc.VendorId, std::move(name)});
          }
          adapter1->Release();
        }
        factory->Release();
      }
    }
    const Adapter* used = nullptr;
    uint64_t used_bytes = 0;
    for (const Adapter& a : adapters_) {
      DXGI_QUERY_VIDEO_MEMORY_INFO info = {};
      if (SUCCEEDED(a.adapter->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &info)) &&
          (!used || info.CurrentUsage > used_bytes)) {
        used = &a;
        used_bytes = info.CurrentUsage;
      }
    }
    if (used && used_bytes) {
      s.vram_gb = double(used_bytes) / (1024.0 * 1024.0 * 1024.0);
      if (used->vendor == 0x10DE && !nvml_tried_) {  // NVIDIA
        nvml_tried_ = true;
        if (nvml_.Load(used->name)) {
          gpu_source_ = "NVML";
        }
      }
    }
    if (nvml_.device) {
      Nvml::Utilization u = {};
      unsigned int value = 0;
      if (nvml_.utilization && nvml_.utilization(nvml_.device, &u) == 0) {
        s.gpu_percent = float(u.gpu);
      }
      if (nvml_.temperature && nvml_.temperature(nvml_.device, 0, &value) == 0) {
        s.gpu_temp = float(value);
      }
      if (nvml_.power && nvml_.power(nvml_.device, &value) == 0) {
        s.gpu_watts = float(value) / 1000.0f;
      }
    }
    float temp = -1000.0f, watts = -1.0f, ab_temp = -1000.0f, ab_watts = -1.0f;
    if (hwinfo_.Read(temp, watts)) {
      hwinfo_seen_ = true;
    } else {
      temp = -1000.0f;
      watts = -1.0f;
    }
    afterburner_.Read(ab_temp, ab_watts);
    rex::ui::overlay_sensors::Choose(temp, watts, energy_.Watts(), ab_temp, ab_watts, s.cpu_temp, s.cpu_watts);
    return s;
  }
#endif

  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
  std::atomic<bool> advanced_{false};
  Sample latest_;
  const char* gpu_source_ = "none";
  bool hwinfo_seen_ = false;
#ifdef _WIN32
  struct Adapter {
    IDXGIAdapter3* adapter;
    uint32_t vendor;
    std::string name;
  };
  std::vector<Adapter> adapters_;
  bool adapters_tried_ = false;
  Nvml nvml_;
  bool nvml_tried_ = false;
  HwInfo hwinfo_;
  rex::ui::overlay_sensors::Afterburner afterburner_;
  rex::ui::overlay_sensors::EnergyMeter energy_;
#endif
  uint64_t last_idle_ = 0, last_total_ = 0;
  std::thread thread_;  // last: starts after the members above exist
};

float Overlap(const Rect& a, const Rect& b) {
  const float w = std::min(a.x1, b.x1) - std::max(a.x0, b.x0);
  const float h = std::min(a.y1, b.y1) - std::max(a.y0, b.y0);
  return w > 0.0f && h > 0.0f ? w * h : 0.0f;
}

}  // namespace

struct PerfOverlay::State {
  Sampler sampler;
  // Frame times (ms), newest last, from the presenter's guest frame count.
  std::array<float, 600> history{};
  size_t history_head = 0, history_count = 0;
  uint64_t last_frame_count = 0;
  std::chrono::steady_clock::time_point last_frame_time{};
  float target_ms = 1000.0f / 60.0f;
  int frames_until_target_check = 0;
  // The game's font as drawn: its atlas, or a TrueType one at two sizes.
  uint64_t font_generation = 0;
  std::shared_ptr<const Font> font;
  std::unique_ptr<GlyphSet> head_font, body_font;
  float big_px = 0.0f, small_px = 0.0f;
  std::vector<Rect> areas;
};

PerfOverlay::PerfOverlay() : state_(std::make_unique<State>()) {}
PerfOverlay::~PerfOverlay() = default;

void PerfOverlay::Draw(ImDrawList* list, const FrameStats& stats, ImmediateDrawer* immediate, ImFont* plain, float out_w, float out_h, bool advanced, int corner) {
  State& st = *state_;
  st.sampler.SetAdvanced(advanced);

  // Frame times: the time since the last guest frame, split over the frames since.
  const auto now = std::chrono::steady_clock::now();
  if (stats.frame_count != st.last_frame_count) {
    if (st.last_frame_count && stats.frame_count > st.last_frame_count) {
      const uint64_t frames = std::min<uint64_t>(stats.frame_count - st.last_frame_count, 8);
      const float ms =
          std::chrono::duration<float, std::milli>(now - st.last_frame_time).count() / frames;
      for (uint64_t i = 0; i < frames; ++i) {
        st.history[st.history_head] = ms;
        st.history_head = (st.history_head + 1) % st.history.size();
        st.history_count = std::min(st.history_count + 1, st.history.size());
      }
    }
    st.last_frame_count = stats.frame_count;
    st.last_frame_time = now;
  }
  // The usual frame time (the median of the last 2 s, at least the display refresh interval):
  // the graph's reference line; frames over twice it count as slow.
  if (--st.frames_until_target_check <= 0) {
    st.frames_until_target_check = 30;
    const float refresh_ms = float(1000.0 / std::clamp(stats.refresh_hz > 0.0 ? stats.refresh_hz : 60.0, 24.0, 480.0));
    const size_t n = std::min<size_t>(st.history_count, 120);
    float median = 0.0f;
    if (n) {
      std::array<float, 120> recent;
      for (size_t i = 0; i < n; ++i) {
        recent[i] = st.history[(st.history_head + st.history.size() - n + i) % st.history.size()];
      }
      std::nth_element(recent.begin(), recent.begin() + n / 2, recent.begin() + n);
      median = recent[n / 2];
    }
    st.target_ms = std::max(refresh_ms, median);
  }

  // The game's hooks.
  Theme theme;
  std::shared_ptr<perf_overlay::HudAreasCallback> hud;
  {
    auto& hooks = perf_overlay::GetHooks();
    std::lock_guard lock(hooks.mutex);
    theme = hooks.theme;
    hud = hooks.hud_callback;
    if (st.font_generation != hooks.font_loaded_generation) {
      st.font_generation = hooks.font_loaded_generation;
      st.font = hooks.font;
      st.head_font.reset();
      st.body_font.reset();
      st.big_px = st.small_px = 0.0f;
    }
  }
  if (out_w <= 0.0f || out_h <= 0.0f) {
    return;
  }
  const float scale = out_h / 1080.0f;
  const float big_size = std::max(8.0f, std::round(theme.text_size * scale));
  const float small_size = std::max(7.0f, std::round(theme.small_text_size * scale));
  if (st.font) {
    if (!st.font->atlas.empty()) {
      if (!st.head_font) {
        st.head_font = MakeGlyphSet(immediate, *st.font);
      }
    } else {
      if (st.big_px != big_size) {
        Font raster;
        st.head_font = RasterizeFont(*st.font, big_size, raster) ? MakeGlyphSet(immediate, raster)
                                                           : nullptr;
        st.big_px = big_size;
      }
      if (advanced && st.small_px != small_size) {
        Font raster;
        st.body_font = RasterizeFont(*st.font, small_size, raster) ? MakeGlyphSet(immediate, raster)
                                                               : nullptr;
        st.small_px = small_size;
      }
    }
  }
  TextFont head_font{st.head_font.get(), plain, big_size};
  TextFont body_font{st.body_font ? st.body_font.get() : st.head_font.get(), plain, small_size};
  const bool up = theme.uppercase;
  const ImU32 text_color = ToImColor(theme.text), label_color = ToImColor(theme.label);

  // Contents.
  const bool have_fps = stats.frame_count > 0 && stats.fps > 0.0;
  const std::string fps = have_fps ? std::format("{:.0f}", stats.fps) : "-";
  const std::string fps_unit = Upper(" FPS", up);
  const std::string ms = have_fps ? std::format("{:.1f}", stats.frame_time_ms) : "-";
  const std::string ms_unit = Upper(" ms", up);
  const float pad_x = std::round(theme.padding_x * scale);
  const float pad_y = std::round(theme.padding_y * scale);
  const float gap = std::round(theme.line_gap * scale);
  const float col_gap = std::round(8.0f * scale);
  const float graph_w = std::round(theme.graph_width * scale);
  const float graph_h = std::round(theme.graph_height * scale);
  struct Row {
    std::string cells[4];
  };
  std::vector<Row> rows;
  float col_w[4] = {};
  // The one-line layout: text pieces (value or label) and the graph, left to right.
  struct Piece {
    std::string text;
    bool label = false;
    bool graph = false;
    float space = 0.0f;  // before it
  };
  std::vector<Piece> line_pieces;
  if (advanced) {
    const Sample s = st.sampler.Latest();
    auto pct = [](float v) { return v >= 0.0f ? std::format("{:.0f}%", v) : std::string("-"); };
    auto deg = [](float v) {
      return v > -1000.0f ? std::format("{:.0f}\xC2\xB0" "C", v) : std::string("-");
    };
    auto watts = [](float v) {
      return v >= 0.0f ? std::format("{:.0f} W", v) : std::string("-");
    };
    auto gb = [](double v) { return v >= 0.0 ? std::format("{:.1f} GB", v) : std::string("-"); };
    rows.push_back({Upper("CPU", up), pct(s.cpu_percent), deg(s.cpu_temp), watts(s.cpu_watts)});
    rows.push_back({Upper("GPU", up), pct(s.gpu_percent), deg(s.gpu_temp), watts(s.gpu_watts)});
    rows.push_back({Upper("RAM", up), gb(s.ram_gb), Upper("VRAM", up), gb(s.vram_gb)});
    for (int r = 0; r < 2; ++r) {      // a value that this PC doesn't give: nothing, instead of a "-" (the person the port is for, 27 December 2026)
      for (int c = 2; c < 4; ++c) {
        if (rows[r].cells[c] == "-") rows[r].cells[c].clear();
      }
    }
    for (const Row& r : rows) {
      for (int c = 0; c < 4; ++c) {
        col_w[c] = std::max(col_w[c], body_font.Width(r.cells[c]));
      }
    }
    const float wide = col_gap * 2.0f;
    line_pieces = {{fps}, {fps_unit, true}, {ms, false, false, wide}, {ms_unit, true},
                   {"", false, true, wide}};
    for (int r = 0; r < 2; ++r) {
      line_pieces.push_back({rows[r].cells[0] + " ", true, false, wide});
      line_pieces.push_back({rows[r].cells[1]});
      for (int c = 2; c < 4; ++c) {
        if (!rows[r].cells[c].empty()) {  // a value this PC doesn't give is left out of the line
          line_pieces.push_back({rows[r].cells[c], false, false, col_gap});
        }
      }
    }
    line_pieces.push_back({rows[2].cells[0] + " ", true, false, wide});
    line_pieces.push_back({rows[2].cells[1]});
    line_pieces.push_back({rows[2].cells[2] + " ", true, false, wide});
    line_pieces.push_back({rows[2].cells[3]});
  }
  const float line_graph_w = std::round(graph_w * 0.5f);

  // The layouts, in the order they are tried: Basic is one line; Advanced is a column (frame
  // rate and time, the graph, the table) or, when no corner is free for that, one line at the
  // small size (fits the strips HUDs leave along the screen's edges).
  enum class Layout { kBasic, kColumn, kLine };
  struct Candidate {
    Layout layout;
    float w, h;
  };
  std::vector<Candidate> candidates;
  if (!advanced) {
    candidates.push_back({Layout::kBasic, head_font.Width(fps) + head_font.Width(fps_unit), big_size});
  } else {
    const float table_w = col_w[0] + col_w[1] + col_w[2] + col_w[3] + 3 * col_gap;
    const float first_w = head_font.Width(fps) + head_font.Width(fps_unit) + col_gap * 2 +
                          head_font.Width(ms) + head_font.Width(ms_unit);
    candidates.push_back({Layout::kColumn, std::max({table_w, first_w, graph_w}),
                          big_size + gap + graph_h + gap +
                              float(rows.size()) * (small_size + gap) - gap});
    float line_w = 0.0f;
    for (const Piece& piece : line_pieces) {
      line_w += piece.space + (piece.graph ? line_graph_w : body_font.Width(piece.text));
    }
    candidates.push_back({Layout::kLine, line_w, small_size});
  }

  // Where: the first layout and corner (the game's corner first) that no HUD area covers; if
  // none is free, the one covering least.
  perf_overlay::Screen screen;
  screen.output_width = out_w;
  screen.output_height = out_h;
  screen.picture = {0.0f, 0.0f, out_w, out_h};
  if (stats.picture.x1 > stats.picture.x0) screen.picture = stats.picture;
  st.areas.clear();
  if (hud && *hud) {
    (*hud)(screen, st.areas);
  }
  const float margin = std::round(theme.margin * scale);
  int first = corner;
  if (first < 0 || first > 3) {
    first = std::clamp(theme.corner, 0, 3);
  }
  int order[4] = {first, 0, 1, 2};
  for (int i = 1, next = 0; i < 4; ++next) {
    if (next != first) {
      order[i++] = next;
    }
  }
  auto corner_box = [&](int c, float w, float h) -> Rect {
    w = std::ceil(w + 2 * pad_x);
    h = std::ceil(h + 2 * pad_y);
    const float x0 = (c == 0 || c == 2) ? out_w - margin - w : margin;
    const float y0 = (c == 0 || c == 1) ? margin : out_h - margin - h;
    return {x0, y0, x0 + w, y0 + h};
  };
  Rect box{};
  Layout layout = candidates[0].layout;
  float least = FLT_MAX;
  bool found = false;
  for (const Candidate& cand : candidates) {
    for (int c : order) {
      Rect r = corner_box(c, cand.w, cand.h);
      const Rect placed = r;
      r.x0 -= margin * 0.5f;
      r.y0 -= margin * 0.5f;
      r.x1 += margin * 0.5f;
      r.y1 += margin * 0.5f;
      float covered = 0.0f;
      for (const Rect& a : st.areas) {
        covered += Overlap(r, a);
      }
      if (covered < least) {
        least = covered;
        box = placed;
        layout = cand.layout;
      }
      if (covered == 0.0f) {
        found = true;
        break;
      }
    }
    if (found) {
      break;
    }
  }

  // Draw.
  const float radius = theme.corner_radius * scale;
  list->AddRectFilled(ImVec2(box.x0, box.y0), ImVec2(box.x1, box.y1), ToImColor(theme.box), radius);
  if ((theme.border & 0xFF) && theme.border_width > 0.0f) {
    const float bw = std::max(1.0f, std::round(theme.border_width * scale));
    list->AddRect(ImVec2(box.x0 + bw * 0.5f, box.y0 + bw * 0.5f),
                  ImVec2(box.x1 - bw * 0.5f, box.y1 - bw * 0.5f), ToImColor(theme.border), radius,
                  0, bw);
  }

  // Frame-time graph: the last frames, newest on the right; up to 2.5x the usual frame time, that
  // time marked, frames over twice it in the spike colour.
  auto draw_graph = [&](float gx0, float gy0, float gx1, float gy1) {
    const float h_max = gy1 - gy0;
    const float range = st.target_ms * 2.5f;
    const float unit = std::max(1.0f, std::round(scale));
    const size_t columns = size_t(std::max(1.0f, (gx1 - gx0) / unit));
    const size_t n = std::min(columns, st.history_count);
    const float col = (gx1 - gx0) / float(columns);
    std::vector<ImVec2> points;
    points.reserve(n);
    for (size_t i = 0; i < n; ++i) {
      const size_t idx = (st.history_head + st.history.size() - n + i) % st.history.size();
      const float v = st.history[idx];
      const float h = std::min(v / range, 1.0f) * h_max;
      const float cx = gx1 - float(n - i) * col;
      list->AddRectFilled(ImVec2(cx, gy1 - h), ImVec2(cx + col, gy1),
                          v > st.target_ms * 2.0f ? ToImColor(theme.graph_spike)
                                                  : ToImColor(theme.graph_fill));
      points.emplace_back(cx + col * 0.5f, gy1 - h);
    }
    const float target_y = std::round(gy1 - h_max / 2.5f);
    list->AddLine(ImVec2(gx0, target_y), ImVec2(gx1, target_y), ToImColor(theme.graph_target),
                  std::max(1.0f, scale));
    if (points.size() >= 2) {
      list->AddPolyline(points.data(), int(points.size()), ToImColor(theme.graph_line), 0,
                        std::max(1.0f, 1.5f * scale));
    }
  };

  float x = box.x0 + pad_x, y = box.y0 + pad_y;
  if (layout == Layout::kBasic) {
    head_font.Draw(list, x, y, text_color, fps);
    head_font.Draw(list, x + head_font.Width(fps), y, label_color, fps_unit);
    return;
  }
  if (layout == Layout::kLine) {
    for (const Piece& piece : line_pieces) {
      x += piece.space;
      if (piece.graph) {
        draw_graph(x, y + small_size * 0.1f, x + line_graph_w, y + small_size * 0.9f);
        x += line_graph_w;
      } else {
        body_font.Draw(list, x, y, piece.label ? label_color : text_color, piece.text);
        x += body_font.Width(piece.text);
      }
    }
    return;
  }
  head_font.Draw(list, x, y, text_color, fps);
  head_font.Draw(list, x + head_font.Width(fps), y, label_color, fps_unit);
  const float ms_x = box.x1 - pad_x - head_font.Width(ms) - head_font.Width(ms_unit);
  head_font.Draw(list, ms_x, y, text_color, ms);
  head_font.Draw(list, ms_x + head_font.Width(ms), y, label_color, ms_unit);
  y += big_size + gap;
  draw_graph(box.x0 + pad_x, y, box.x1 - pad_x, y + graph_h);
  y += graph_h + gap;

  // CPU / GPU / memory table: names left, values right-aligned in their columns.
  for (size_t ri = 0; ri < rows.size(); ++ri) {
    const Row& r = rows[ri];
    float cx = box.x0 + pad_x;
    body_font.Draw(list, cx, y, label_color, r.cells[0]);
    cx += col_w[0];
    for (int c = 1; c < 4; ++c) {
      cx += col_gap;
      const bool label = ri == 2 && c == 2;  // "VRAM"
      const float w = body_font.Width(r.cells[c]);
      body_font.Draw(list, label ? cx : cx + col_w[c] - w, y, label ? label_color : text_color,
                     r.cells[c]);
      cx += col_w[c];
    }
    y += small_size + gap;
  }
}

}  // namespace rex::ui

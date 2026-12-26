  // Linux: the kernel's own values (hwmon, amdgpu); inside the class Sampler of fps_overlay.cpp
  static double number(const std::string& file) { double v = -1; if (FILE* f = fopen(file.c_str(), "r")) { if (fscanf(f, "%lf", &v) != 1) v = -1; fclose(f); } return v; }
  static std::string word(const std::string& file) { char b[64] = {}; if (FILE* f = fopen(file.c_str(), "r")) { if (fscanf(f, "%63s", b) != 1) b[0] = 0; fclose(f); } return b; }
  std::string cpu_, gpu_, card_; bool looked_ = false;
  void Look() {
    looked_ = true; for (int i = 0; i < 32; ++i) { const std::string d = "/sys/class/hwmon/hwmon" + std::to_string(i), n = word(d + "/name"); if (n == "k10temp" || n == "coretemp" || n == "zenpower") cpu_ = d; else if (n == "amdgpu") gpu_ = d; }
    for (int i = 0; i < 16; ++i) { const std::string d = "/sys/class/drm/card" + std::to_string(i) + "/device"; if (number(d + "/gpu_busy_percent") >= 0) { card_ = d; gpu_source_ = "amdgpu"; break; } }
  }
  Sample Read() {
    Sample s; if (!looked_) Look(); unsigned long long t[8] = {}; if (FILE* f = fopen("/proc/stat", "r")) { if (fscanf(f, "cpu %llu %llu %llu %llu %llu %llu %llu %llu", t, t + 1, t + 2, t + 3, t + 4, t + 5, t + 6, t + 7) < 4) t[0] = 0; fclose(f); }
    uint64_t total = 0; for (auto v : t) total += v; const uint64_t idle = t[3] + t[4]; if (last_total_ && total > last_total_) s.cpu_percent = float(std::clamp(1.0 - double(idle - last_idle_) / double(total - last_total_), 0.0, 1.0) * 100.0); last_idle_ = idle; last_total_ = total;
    if (FILE* f = fopen("/proc/self/statm", "r")) { unsigned long long all = 0, here = 0; if (fscanf(f, "%llu %llu", &all, &here) == 2) s.ram_gb = double(here) * 4096.0 / (1024.0 * 1024.0 * 1024.0); fclose(f); }
    if (!cpu_.empty()) if (double v = number(cpu_ + "/temp1_input"); v > 0) { s.cpu_temp = float(v / 1000); hwinfo_seen_ = true; }
    if (!card_.empty()) { if (double v = number(card_ + "/gpu_busy_percent"); v >= 0) s.gpu_percent = float(v); double a = number(card_ + "/mem_info_vram_used"), b = number(card_ + "/mem_info_gtt_used"); if (a >= 0) s.vram_gb = (a + std::max(b, 0.0)) / (1024.0 * 1024.0 * 1024.0); }
    if (!gpu_.empty()) { if (double v = number(gpu_ + "/temp1_input"); v > 0) s.gpu_temp = float(v / 1000); double w = number(gpu_ + "/power1_average"); if (w <= 0) w = number(gpu_ + "/power1_input"); if (w > 0) s.gpu_watts = float(w / 1e6); }   // on the Deck this is the whole chip, processor included
    return s;
  }

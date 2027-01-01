/**
 * @file        ui/native_setup.cpp
 * @brief       The native setup window (Windows) and its helpers. See native_setup.h.
 *
 * Taken from the rexglue SDK (BSD 3-Clause, see launcher/shared/LICENSE) for a PC port of ours. Changed: no SDK parts
 * (settings, log, disc images of the Xbox 360), other files than disc images, one more switch, the time left,
 * one folder for everything (Options::look).
 *
 * Drawn with Direct2D / DirectWrite in Windows 11 (Fluent) colours, sizes and type; no controls of
 * its own besides the system's file and folder pickers. One page at a time: the choices, the install
 * with one progress bar, done (Play) or failed.
 */

#include "native_setup.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <map>
#include <mutex>
#include <span>
#include <thread>
#include <tuple>

#include <windows.h>
#include <d2d1.h>
#include <dwmapi.h>
#include <dwrite_3.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <wrl/client.h>
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan_core.h>
#pragma comment(lib, "d2d1.lib")
#pragma comment(lib, "dwrite.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "windowscodecs.lib")

namespace fmt { using std::format; }
#define REXLOG_INFO(...) Log(fmt::format(__VA_ARGS__))
#define REXLOG_WARN(...) Log(fmt::format(__VA_ARGS__))
namespace rex {
static std::string path_to_utf8(const std::filesystem::path& p) { auto u = p.u8string(); return std::string(u.begin(), u.end()); }
static std::string path_to_show(const std::filesystem::path& p) { return path_to_utf8(std::filesystem::path(p).make_preferred()); }
}

namespace rex::ui::setup {

namespace fs = std::filesystem;
TestSwitches test;
static std::string Shown(std::string s) {  // TestSwitches::show_as
  for (size_t a = 0; a < test.show_as.size();) {
    const size_t b = std::min(test.show_as.find('|', a), test.show_as.size()), k = test.show_as.find('=', a);
    if (k < b) {
      const std::string real = test.show_as.substr(a, k - a), other = test.show_as.substr(k + 1, b - k - 1);
      for (size_t i = 0; !real.empty() && real != "free" && !(real.size() == 5 && real.starts_with("free")) && (i = s.find(real, i)) != std::string::npos; i += other.size()) {
        s.replace(i, real.size(), other);
      }
    }
    a = b + 1;
  }
  return s;
}
std::function<void(const std::string&)> log_to;
void Log(const std::string& line) { if (log_to) log_to(line); }

// ---------------------------------------------------------------------------------------------
// Portable helpers
// ---------------------------------------------------------------------------------------------

std::string FormatBytes(uint64_t bytes) {
  const double gb = double(bytes) / (1024.0 * 1024.0 * 1024.0);
  if (gb >= 1000.0) {
    return fmt::format("{:.1f} TB", gb / 1024.0);
  }
  if (gb >= 1.0) {
    return gb >= 100.0 ? fmt::format("{:.0f} GB", gb) : fmt::format("{:.1f} GB", gb);
  }
  return fmt::format("{:.0f} MB", std::max(1.0, double(bytes) / (1024.0 * 1024.0)));
}

uint64_t FreeSpace(const fs::path& path) {
  // Tests: "freeC=5" or "free=5" (GB); "free*=5" is for X:\Games of every drive, as if that were another one.
  if (const size_t k = test.show_as.find("free*="); k != std::string::npos && !path.relative_path().empty() && *path.relative_path().begin() == "Games") {
    return strtoull(test.show_as.c_str() + k + 6, nullptr, 10) << 30;
  }
  for (const std::string& name : {"free" + (path.has_root_name() ? path.root_name().string().substr(0, 1) : std::string()) + "=", std::string("free=")}) {
    if (const size_t k = test.show_as.find(name); k != std::string::npos) {
      return strtoull(test.show_as.c_str() + k + name.size(), nullptr, 10) << 30;
    }
  }
  std::error_code ec;
  fs::path p = path;
  while (!p.empty() && !fs::exists(p, ec)) {
    const fs::path parent = p.parent_path();
    if (parent == p) {
      break;
    }
    p = parent;
  }
  if (p.empty()) {
    return 0;
  }
  const auto info = fs::space(p, ec);
  return ec ? 0 : info.available;
}

namespace {

std::string Lower(std::string s) {
  for (auto& c : s) {
    c = char(std::tolower(static_cast<unsigned char>(c)));
  }
  return s;
}

bool Skipped(const std::string& name, const std::vector<std::string>& skip) {
  const std::string lower = Lower(name);
  for (const auto& pattern : skip) {
    const std::string p = Lower(pattern);
    if (p.size() > 1 && p[0] == '*') {
      const std::string ext = p.substr(1);
      if (lower.size() >= ext.size() && lower.compare(lower.size() - ext.size(), ext.size(), ext) == 0) {
        return true;
      }
    } else if (lower == p) {
      return true;
    }
  }
  return false;
}

}  // namespace

std::string CopyFolder(const fs::path& from, const fs::path& to, const std::vector<std::string>& dirs,
                       const std::vector<std::string>& skip, StepContext& ctx) {
  std::error_code ec;
  if (fs::equivalent(from, to, ec)) {
    return {};  // installing where it already is
  }
  struct Item {
    fs::path src, dst;
    uint64_t size;
  };
  std::vector<Item> items;
  uint64_t total = 0;
  for (const auto& entry : fs::directory_iterator(from, ec)) {
    const std::string name = rex::path_to_utf8(entry.path().filename());
    if (Skipped(name, skip)) {
      continue;
    }
    if (entry.is_regular_file(ec)) {
      items.push_back({entry.path(), to / entry.path().filename(), entry.file_size(ec)});
      total += items.back().size;
    } else if (entry.is_directory(ec) &&
               std::any_of(dirs.begin(), dirs.end(),
                           [&](const std::string& d) { return d == "*" || Lower(d) == Lower(name); })) {
      for (const auto& sub : fs::recursive_directory_iterator(entry.path(), ec)) {
        if (sub.is_regular_file(ec)) {
          items.push_back({sub.path(), to / fs::relative(sub.path(), from, ec), sub.file_size(ec)});
          total += items.back().size;
        }
      }
    }
  }
  uint64_t done = 0;
  for (const auto& item : items) {
    if (ctx.Cancelled()) {
      return "Stopped.";
    }
    ctx.Detail(rex::path_to_utf8(item.dst.filename()));
    std::error_code size_ec;
    if (fs::file_size(item.dst, size_ec) == item.size && !size_ec) {
      done += item.size;  // already there (a stopped install resumes)
      ctx.Progress(total ? double(done) / double(total) : 1.0);
      continue;
    }
    fs::create_directories(item.dst.parent_path(), ec);
    fs::copy_file(item.src, item.dst, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      return fmt::format("Couldn't copy {}: {}", rex::path_to_utf8(item.src.filename()), ec.message());
    }
    done += item.size;
    ctx.Progress(total ? double(done) / double(total) : 1.0);
  }
  return {};
}

using Microsoft::WRL::ComPtr;

namespace {

std::wstring Wide(std::string_view s) {
  if (s.empty()) {
    return {};
  }
  const int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  std::wstring w(size_t(n), L'\0');
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), w.data(), n);
  return w;
}

fs::path KnownFolder(REFKNOWNFOLDERID id) {
  PWSTR raw = nullptr;
  fs::path p;
  if (SUCCEEDED(SHGetKnownFolderPath(id, KF_FLAG_CREATE, nullptr, &raw)) && raw) {
    p = raw;
  }
  CoTaskMemFree(raw);
  return p;
}

std::wstring QuoteArg(const std::wstring& a) {
  if (!a.empty() && a.find_first_of(L" \t\"") == std::wstring::npos) {
    return a;
  }
  std::wstring out = L"\"";
  size_t slashes = 0;
  for (wchar_t c : a) {
    if (c == L'\\') {
      ++slashes;
      continue;
    }
    if (c == L'"') {
      out.append(slashes * 2 + 1, L'\\');
    } else {
      out.append(slashes, L'\\');
    }
    slashes = 0;
    out += c;
  }
  out.append(slashes * 2, L'\\');
  out += L'"';
  return out;
}

}  // namespace

fs::path DesktopFolder() {
  const std::string other = setup::test.shortcut_folder;
  return other.empty() ? KnownFolder(FOLDERID_Desktop) : fs::u8path(other) / "Desktop";
}

fs::path StartMenuFolder() {
  const std::string other = setup::test.shortcut_folder;
  return other.empty() ? KnownFolder(FOLDERID_Programs) : fs::u8path(other) / "Start Menu";
}

fs::path FolderName(const Options& o) {
  if (!o.default_install_dir.empty() && o.default_install_dir.has_filename()) {
    return o.default_install_dir.filename();
  }
  std::string n = o.game_name;
  std::erase_if(n, [](char c) { return strchr("<>:\"/\\|?*", c) != nullptr; });
  return fs::u8path(n);
}

fs::path DefaultDir(const std::string& game_name) {
  return KnownFolder(FOLDERID_UserProgramFiles) / fs::u8path(game_name);
}

std::string MakeShortcut(const fs::path& lnk, const fs::path& target, const fs::path& icon,
                         const std::string& description) {
  const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  std::string error;
  {
    ComPtr<IShellLinkW> link;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&link));
    if (SUCCEEDED(hr)) {
      link->SetPath(target.c_str());
      link->SetWorkingDirectory(target.parent_path().c_str());
      link->SetDescription(Wide(description).c_str());
      if (!icon.empty()) {
        link->SetIconLocation(icon.c_str(), 0);
      }
      ComPtr<IPersistFile> file;
      hr = link.As(&file);
      if (SUCCEEDED(hr)) {
        std::error_code ec;
        fs::create_directories(lnk.parent_path(), ec);
        hr = file->Save(lnk.c_str(), TRUE);
      }
    }
    if (FAILED(hr)) {
      error = fmt::format("Couldn't make the shortcut {} (error {:08X}).", rex::path_to_utf8(lnk),
                          uint32_t(hr));
    }
  }
  if (SUCCEEDED(init)) {
    CoUninitialize();
  }
  return error;
}

void ApplyWindowIcon(void* native_window, const fs::path& ico) {
  HWND hwnd = static_cast<HWND>(native_window);
  std::error_code ec;
  if (!hwnd || !fs::is_regular_file(ico, ec)) {
    return;
  }
  const UINT dpi = GetDpiForWindow(hwnd);
  const int size_big = GetSystemMetricsForDpi(SM_CXICON, dpi);
  const int size_small = GetSystemMetricsForDpi(SM_CXSMICON, dpi);
  // Kept for the life of the process (the window may use them until it ends).
  if (HICON icon_big = static_cast<HICON>(
          LoadImageW(nullptr, ico.c_str(), IMAGE_ICON, size_big, size_big, LR_LOADFROMFILE))) {
    SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(icon_big));
  }
  if (HICON icon_small = static_cast<HICON>(
          LoadImageW(nullptr, ico.c_str(), IMAGE_ICON, size_small, size_small, LR_LOADFROMFILE))) {
    SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(icon_small));
  }
}

std::string RunProgram(const fs::path& exe, const std::vector<std::string>& args, const fs::path& work_dir,
                       StepContext& ctx, const std::function<void()>& on_poll) {
  std::wstring cmd = QuoteArg(exe.wstring());
  for (const auto& a : args) {
    cmd += L' ';
    cmd += QuoteArg(Wide(a));
  }
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                      work_dir.empty() ? nullptr : work_dir.c_str(), &si, &pi)) {
    return fmt::format("Couldn't start {} (error {}).", rex::path_to_utf8(exe.filename()), GetLastError());
  }
  REXLOG_INFO("Setup: started {} (pid {})", rex::path_to_utf8(exe), pi.dwProcessId);
  std::string error;
  for (;;) {
    const DWORD wait = WaitForSingleObject(pi.hProcess, 100);
    if (on_poll) {
      on_poll();
    }
    if (wait == WAIT_OBJECT_0) {
      DWORD code = 1;
      GetExitCodeProcess(pi.hProcess, &code);
      if (code != 0) {
        error = fmt::format("{} ended with code {} (see the log).", rex::path_to_utf8(exe.filename()),
                            code);
      }
      break;
    }
    if (ctx.Cancelled()) {
      TerminateProcess(pi.hProcess, 1);
      WaitForSingleObject(pi.hProcess, 10000);
      error = "Stopped.";
      break;
    }
  }
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return error;
}

std::string GpuFingerprint() {
  HMODULE loader = LoadLibraryW(L"vulkan-1.dll");
  if (!loader) {
    return {};
  }
  std::string line;
  auto gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(loader, "vkGetInstanceProcAddr"));
  auto create = gipa ? reinterpret_cast<PFN_vkCreateInstance>(gipa(nullptr, "vkCreateInstance")) : nullptr;
  VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
  app.apiVersion = VK_API_VERSION_1_1;
  VkInstanceCreateInfo info{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
  info.pApplicationInfo = &app;
  VkInstance instance = VK_NULL_HANDLE;
  if (create && create(&info, nullptr, &instance) == VK_SUCCESS) {
    auto enumerate = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(gipa(instance, "vkEnumeratePhysicalDevices"));
    auto props = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(gipa(instance, "vkGetPhysicalDeviceProperties"));
    auto destroy = reinterpret_cast<PFN_vkDestroyInstance>(gipa(instance, "vkDestroyInstance"));
    uint32_t count = 0;
    std::vector<VkPhysicalDevice> devices;
    if (enumerate && props && enumerate(instance, &count, nullptr) == VK_SUCCESS && count) {
      devices.resize(count);
      enumerate(instance, &count, devices.data());
      devices.resize(count);
    }
    // As VulkanProvider: the vulkan_device index when set, else discrete before integrated before the
    // rest, in enumeration order (the feature bits it also weighs are on every GPU this port runs on).
    int chosen = -1;
    const int index = setup::test.gpu;
    if (index >= 0 && size_t(index) < devices.size()) {
      chosen = index;
    } else {
      int best = -1;
      for (size_t i = 0; i < devices.size(); ++i) {
        VkPhysicalDeviceProperties p;
        props(devices[i], &p);
        const int score = p.deviceType == VK_PHYSICAL_DEVICE_TYPE_DISCRETE_GPU     ? 2
                          : p.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ? 1
                                                                                   : 0;
        if (score > best) {
          best = score;
          chosen = int(i);
        }
      }
    }
    if (chosen >= 0) {
      VkPhysicalDeviceProperties p;
      props(devices[size_t(chosen)], &p);
      std::string uuid;
      for (uint8_t b : p.pipelineCacheUUID) {
        uuid += fmt::format("{:02x}", b);
      }
      line = fmt::format("vendor {:04x} device {:04x} driver {:08x} cache {} {}", p.vendorID, p.deviceID,
                         p.driverVersion, uuid, p.deviceName);
    }
    if (destroy) {
      destroy(instance, nullptr);
    }
  }
  FreeLibrary(loader);
  return line;
}

// ---------------------------------------------------------------------------------------------
// The window
// ---------------------------------------------------------------------------------------------

namespace {

D2D1_COLOR_F Rgb(uint32_t rgb, float a = 1.0f) {
  return D2D1::ColorF(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, a);
}

D2D1_COLOR_F Mix(D2D1_COLOR_F a, D2D1_COLOR_F b, float t) {
  return D2D1::ColorF(a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, 1.0f);
}

struct Theme {
  bool dark = false;
  D2D1_COLOR_F bg, card, card_stroke, text, text2, text_off, button, button_hover, button_pressed,
      button_stroke, accent, accent_hover, accent_pressed, accent_text, accent_off, success, error,
      caution, track;
};

bool SystemDark() {
  DWORD value = 1, size = sizeof(value);
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                   L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &value, &size) != ERROR_SUCCESS) {
    return false;
  }
  return value == 0;
}

// The accent palette Windows shows (Settings > Personalization > Colors): 8 RGBA entries, light 3
// to dark 3. Fluent's accent buttons use "dark 1" on light and "light 2" on dark.
bool AccentColor(bool dark, uint32_t* rgb) {
  uint8_t palette[32];
  DWORD size = sizeof(palette);
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent",
                   L"AccentPalette", RRF_RT_REG_BINARY, nullptr, palette, &size) != ERROR_SUCCESS ||
      size < 32) {
    return false;
  }
  const uint8_t* c = &palette[(dark ? 1 : 4) * 4];
  *rgb = uint32_t(c[0]) << 16 | uint32_t(c[1]) << 8 | c[2];
  return true;
}

Theme MakeTheme(bool dark, const uint32_t* own = nullptr) {  // own: the game's colour, for light and for dark
  Theme t;
  t.dark = dark;
  uint32_t accent = dark ? 0x60CDFF : 0x005FB8;  // Windows 11's default blue
  if (own && own[0]) {
    accent = own[dark];
  } else {
    AccentColor(dark, &accent);
  }
  t.accent = Rgb(accent);
  if (dark) {
    t.bg = Rgb(0x202020);
    t.card = Rgb(0x2B2B2B);
    t.card_stroke = Rgb(0x1D1D1D);
    t.text = Rgb(0xFFFFFF);
    t.text2 = Rgb(0xC5C5C5);
    t.text_off = Rgb(0x787878);
    t.button = Rgb(0x2D2D2D);
    t.button_hover = Rgb(0x323232);
    t.button_pressed = Rgb(0x272727);
    t.button_stroke = Rgb(0x3A3A3A);
    t.accent_hover = Mix(t.accent, Rgb(0x202020), 0.10f);
    t.accent_pressed = Mix(t.accent, Rgb(0x202020), 0.20f);
    t.accent_text = Rgb(0x000000);
    t.accent_off = Rgb(0x434343);
    t.success = Rgb(0x6CCB5F);
    t.error = Rgb(0xFF99A4);
    t.caution = Rgb(0xFCE100);
    t.track = Rgb(0x3F3F3F);
  } else {
    t.bg = Rgb(0xF3F3F3);
    t.card = Rgb(0xFBFBFB);
    t.card_stroke = Rgb(0xE5E5E5);
    t.text = Rgb(0x1B1B1B);
    t.text2 = Rgb(0x5D5D5D);
    t.text_off = Rgb(0xA0A0A0);
    t.button = Rgb(0xFDFDFD);
    t.button_hover = Rgb(0xF6F6F6);
    t.button_pressed = Rgb(0xF0F0F0);
    t.button_stroke = Rgb(0xD9D9D9);
    t.accent_hover = Mix(t.accent, Rgb(0xF3F3F3), 0.10f);
    t.accent_pressed = Mix(t.accent, Rgb(0xF3F3F3), 0.20f);
    t.accent_text = Rgb(0xFFFFFF);
    t.accent_off = Rgb(0xBFBFBF);
    t.success = Rgb(0x0F7B0F);
    t.error = Rgb(0xC42B1C);
    t.caution = Rgb(0x9D5D00);
    t.track = Rgb(0xDCDCDC);
  }
  return t;
}

enum class Page { kChoose, kAsk, kInstalling, kDone, kFailed };

enum Hot : int {
  kNone = 0,
  kBrowse = 100,  // + slot
  kBrowseFolder = 150,  // + slot
  kChangeDir = 200,
  kToggleDesktop = 210,
  kToggleStartMenu = 211,
  kToggleExtra = 212,
  kToggleControls = 213,
  kPrimary = 300,
  kSecondary = 301,
  kLookFolder = 400,
  kLookStop = 402,
  kLookAgain = 403,
  kChange = 420,   // + slot
  kGet = 430,
  kGetOptional = 431,
  kOptions = 432,
  kGetOne = 440,   // + slot
  kLink = 450,     // + number
  kOther = 500,    // + slot * 20 + number
};

float kWidth = 600.0f;   // a skin may have others (UseSkin)
float kMargin = 24.0f;
constexpr float kPad = 16.0f;
constexpr float kButtonW = 104.0f;
constexpr float kButtonH = 32.0f;
constexpr UINT kTimerId = 1;
constexpr UINT kMsgFinished = WM_APP + 1;
constexpr UINT kLookTimerId = 2;
constexpr UINT kMsgLooked = WM_APP + 2;
constexpr UINT kMsgScript = WM_APP + 3;

class SetupWindow : public StepContext {
 public:
  SetupWindow(const Options& options) : options_(options) {}

  Outcome Run(Choices* chosen);

  // StepContext (install thread).
  void Progress(double fraction) override {
    std::lock_guard<std::mutex> lock(mutex_);
    step_fraction_ = std::clamp(fraction, 0.0, 1.0);
  }
  void Detail(std::string text) override {
    std::lock_guard<std::mutex> lock(mutex_);
    detail_ = std::move(text);
  }
  bool Cancelled() const override { return cancel_.load(); }

 private:
  static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp);
  LRESULT Handle(UINT msg, WPARAM wp, LPARAM lp);

  // "About 2 minutes left", from how fast the bar moved in the last 20 seconds; empty while unknown.
  std::string TimeLeft(double fraction) {
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (past_.empty() || now - past_.back().first > 0.5) {
      past_.push_back({now, fraction});
      while (past_.size() > 2 && now - past_.front().first > 20.0) {
        past_.erase(past_.begin());
      }
    }
    const double seconds = now - past_.front().first, moved = fraction - past_.front().second;
    if (seconds < 4.0 || moved <= 0.0005) {
      return {};
    }
    const double left = (1.0 - fraction) * seconds / moved;
    if (left < 10) return "A few seconds left";
    if (left < 55) return fmt::format("About {} seconds left", int(left / 10 + 0.5) * 10);
    if (left < 90) return "About a minute left";
    return left > 5400 ? std::string() : fmt::format("About {} minutes left", int(left / 60 + 0.5));
  }
  std::vector<std::pair<double, double>> past_;
  bool CreateDeviceResources();
  void CreateFormats();
  float Draw(ID2D1RenderTarget* rt, bool measure);  // returns the content height (DIPs)
  void Paint();
  void FitWindow();
  void Snap(const std::string& name);
  void OnClick(int id);
  void PickDisc(size_t slot, bool folder = false);
  // One folder for everything (Options::look).
  struct LookContext : StepContext {
    void Progress(double folders) override { count = uint64_t(folders); }
    void Detail(std::string text) override {
      std::lock_guard<std::mutex> lock(mutex);
      where = std::move(text);
    }
    bool Cancelled() const override { return cancel.load(); }
    std::atomic<bool> cancel{false};
    std::atomic<uint64_t> count{0};
    std::mutex mutex;
    std::string where;
  };
  float DrawFound(ID2D1RenderTarget* rt, bool measure, float y);
  float DrawGet(ID2D1RenderTarget* rt, bool measure, float y);
  float DrawFolded(ID2D1RenderTarget* rt, bool measure, float y);
  std::string Short(const fs::path& p) const;
  std::string SpaceLine() const {  // of the drive that it is installed on
    return fmt::format("Needs {}, {} free on {}{}", FormatBytes(needed_), FormatBytes(free_),
                       rex::path_to_utf8(choices_.install_dir.root_name()),
                       needed_ > free_ ? fmt::format(": {} too little", FormatBytes(needed_ - free_)) : "");
  }
  bool Beside() const {  // an earlier version is installed, and the player has chosen another folder than that
    if (options_.installed_at.empty() || choices_.install_dir.empty()) {
      return false;
    }
    std::error_code ec;
    return !fs::equivalent(options_.installed_at, choices_.install_dir, ec);
  }
  void StartGet();
  void Ask(int slot);                  // what would be downloaded, from whom and how large: one yes, then it goes on by itself. slot -1: all, and then the installation
  std::vector<GetItem> Asked() const;  // those
  std::string AskText() const;
  float DrawAsk(ID2D1RenderTarget* rt, bool measure, float y);
  std::string State(size_t slot) const;  // "found", "missing", "not needed": what every line says behind its name
  const GetItem* Item(size_t slot) const {  // what the setup can bring for this line
    for (const auto& i : get_items_) {
      if (i.slot == int(slot)) {
        return &i;
      }
    }
    return nullptr;
  }
  bool Pick(const char* title, bool folder, const std::string& filter_name, const std::string& filter,
            const fs::path& start, fs::path* out);
  void PickLook(bool folder, int slot);
  void ChangeSlot(size_t slot);
  bool Installation(const fs::path& where, bool below);
  void SetDir(fs::path picked);
  void StartLook(const fs::path& where, int slot);  // slot -1: for all of them
  void StopLook();
  void Looked();
  void Script();
  void TakeArt(const std::vector<uint8_t>& bytes);
  void ApplyArt();
  void PickFolder();
  void CheckSlot(size_t slot);
  void UpdateSpace();
  bool CanInstall(bool after_getting = true) const;  // after_getting: what is missing may be something that the setup brings first
  void StartInstall();
  void InstallThread();
  bool ConfirmStop();
  void SetPage(Page page);
  void Close(Outcome outcome);

  // Drawing helpers (measure = layout only).
  float Text(ID2D1RenderTarget* rt, bool measure, const std::string& text, IDWriteTextFormat* format,
             float x, float y, float w, D2D1_COLOR_F color, bool single_line = false,
             bool center = false, float h = 0);
  void Button(ID2D1RenderTarget* rt, bool measure, int id, D2D1_RECT_F r, const std::string& text,
              bool accent, bool enabled);
  void Toggle(ID2D1RenderTarget* rt, bool measure, int id, float x, float y, bool on);
  void Card(ID2D1RenderTarget* rt, bool measure, float y, float h);
  bool UseSkin();                                                        // true: it is another one now
  bool Part(ID2D1RenderTarget* rt, Skin::Part part, D2D1_RECT_F r, float reach = 0.0f, float shown = 1.0f);  // false: there is no skin
  float Status(ID2D1RenderTarget* rt, bool measure, float x, float y, float w, bool ok, bool warn,
               const std::string& message);

  const Options& options_;
  Theme theme_;
  std::shared_ptr<const Skin> skin_;
  struct Kept {
    int width, height;
    std::vector<uint32_t> px;
  };
  std::map<std::tuple<int, int, int, int, int>, Kept> parts_;  // part, size, and for the ground where the contents stand
  ComPtr<IDWriteFontCollection1> own_fonts_;
  std::wstring own_face_;
  float height_ = 0.0f;  // of the page, from the last measuring pass
  HWND hwnd_ = nullptr;
  UINT dpi_ = 96;         // what the page is drawn with: the screen's, or less where the window would be taller than the screen
  UINT screen_dpi_ = 96;
  float content_h_ = 480.0f;
  Outcome outcome_ = Outcome::kClosed;
  bool test_ = false;

  ComPtr<ID2D1Factory> d2d_;
  ComPtr<IDWriteFactory> dwrite_;
  ComPtr<ID2D1HwndRenderTarget> target_;
  ComPtr<ID2D1SolidColorBrush> brush_;  // of target_
  ID2D1SolidColorBrush* draw_brush_ = nullptr;  // of the target being drawn
  ComPtr<IDWriteTextFormat> f_title_, f_body_, f_strong_, f_small_, f_glyph_, f_button_;
  ComPtr<IDWriteInlineObject> ellipsis_;
  // The game's picture (Options::disc_art / art): PNG bytes, decoded once the window exists.
  std::vector<uint8_t> art_bytes_;
  ComPtr<IWICBitmap> art_;
  HICON art_icon_big_ = nullptr, art_icon_small_ = nullptr;

  struct HotRect {
    int id;
    D2D1_RECT_F r;
    bool enabled;
  };
  std::vector<HotRect> hot_;
  // Cards (top, height) from the last measuring pass: drawn first, under the contents.
  std::vector<std::pair<float, float>> cards_, cards_now_;
  int hover_ = kNone;
  int pressed_ = kNone;

  // The search: its thread, what it says, what it brought.
  std::thread look_thread_;
  LookContext look_context_;
  LookAnswer look_answer_;  // written by the thread before kMsgLooked, read after it
  bool looking_ = false;
  int look_slot_ = -1;
  fs::path look_at_, looked_in_;       // now; and the last whole one, for "Look again"
  fs::path shown_in_;
  std::string look_note_, together_;
  std::vector<std::vector<fs::path>> alike_;  // per slot: copies that are equally good, in the order they are shown
  std::vector<fs::path> seen_;
  std::vector<std::string> script_;
  size_t script_at_ = 0;

  Page page_ = Page::kChoose;
  Choices choices_;
  std::vector<DiscCheck> checks_;
  std::vector<bool> checked_;
  uint64_t needed_ = 0, free_ = 0;
  std::vector<GetItem> get_items_;
  std::string get_error_;
  bool getting_ = false;               // the steps that run are those of "Get what is missing"
  int ask_slot_ = -1;
  bool then_install_ = false;          // the player has said yes to both: the installation begins when everything is there
  bool unfolded_ = false;              // the card with where it goes, shortcuts and the rest
  bool dir_by_hand_ = false;
  std::string dir_error_;
  int snap_count_ = 0;

  std::thread worker_;
  std::atomic<bool> cancel_{false};
  std::mutex mutex_;
  std::vector<Step> steps_;
  size_t step_index_ = 0;
  double step_fraction_ = 0, fraction_ = 0;
  std::string detail_;
  std::string error_;
  bool finished_ = false;
  size_t snapped_step_ = size_t(-1);
};

float SetupWindow::Text(ID2D1RenderTarget* rt, bool measure, const std::string& text,
                        IDWriteTextFormat* format, float x, float y, float w, D2D1_COLOR_F color,
                        bool single_line, bool center, float h) {
  std::wstring wide = Wide(test.show_as.empty() ? text : Shown(text));
  const bool own = skin_ && (format == f_title_.Get() || format == f_strong_.Get() || format == f_button_.Get());
  if (own && skin_->capitals) {
    CharUpperBuffW(wide.data(), DWORD(wide.size()));
  }
  ComPtr<IDWriteTextLayout> layout;
  if (FAILED(dwrite_->CreateTextLayout(wide.c_str(), UINT32(wide.size()), format, std::max(w, 1.0f),
                                       h > 0 ? h : 10000.0f, &layout))) {
    return 0;
  }
  layout->SetWordWrapping(single_line ? DWRITE_WORD_WRAPPING_NO_WRAP : DWRITE_WORD_WRAPPING_WRAP);
  if (single_line && ellipsis_) {
    // Paths keep their end (the file name) and lose their middle.
    DWRITE_TRIMMING trimming{DWRITE_TRIMMING_GRANULARITY_CHARACTER, L'\\', 1};
    layout->SetTrimming(&trimming, ellipsis_.Get());
  }
  if (center) {
    layout->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
    layout->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  }
  DWRITE_TEXT_METRICS metrics{};
  layout->GetMetrics(&metrics);
  if (!measure && draw_brush_) {
    if (own && color.r + color.g + color.b > 1.0f) {  // a hard shadow, as the game's letters have on metal
      draw_brush_->SetColor(D2D1::ColorF(0.0f, 0.0f, 0.0f, 0.75f));
      rt->DrawTextLayout(D2D1::Point2F(x + 1.0f, y + 1.5f), layout.Get(), draw_brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    draw_brush_->SetColor(color);
    rt->DrawTextLayout(D2D1::Point2F(x, y), layout.Get(), draw_brush_, D2D1_DRAW_TEXT_OPTIONS_CLIP);
  }
  return metrics.height;
}

void SetupWindow::Button(ID2D1RenderTarget* rt, bool measure, int id, D2D1_RECT_F r, const std::string& text,
                         bool accent, bool enabled) {
  hot_.push_back({id, r, enabled});
  if (measure) {
    return;
  }
  const bool hover = enabled && hover_ == id;
  const bool pressed = hover && pressed_ == id;
  D2D1_COLOR_F fill, fg;
  if (accent) {
    fill = !enabled ? theme_.accent_off : pressed ? theme_.accent_pressed : hover ? theme_.accent_hover : theme_.accent;
    fg = enabled ? theme_.accent_text : (theme_.dark ? Rgb(0xA7A7A7) : Rgb(0xFFFFFF));
  } else {
    fill = pressed ? theme_.button_pressed : hover ? theme_.button_hover : theme_.button;
    fg = !enabled ? theme_.text_off : pressed ? theme_.text2 : theme_.text;
  }
  if (Part(rt, accent ? !enabled ? Skin::kMainOff : pressed ? Skin::kMainDown : hover ? Skin::kMainLit : Skin::kMain
                      : pressed ? Skin::kButtonDown : hover ? Skin::kButtonLit : Skin::kButton, r, skin_ ? skin_->reach : 0.0f,
           accent || enabled ? 1.0f : 0.5f)) {
    fg = Rgb(!enabled ? skin_->off : accent || hover ? skin_->main : skin_->button);
    Text(rt, false, text, f_button_.Get(), r.left, r.top, r.right - r.left, fg, true, true, r.bottom - r.top);
    return;
  }
  const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(r, 4.0f, 4.0f);
  draw_brush_->SetColor(fill);
  rt->FillRoundedRectangle(rr, draw_brush_);
  if (!accent) {
    draw_brush_->SetColor(theme_.button_stroke);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f,
                                                           r.bottom - 0.5f),
                                               4.0f, 4.0f),
                             draw_brush_, 1.0f);
  }
  Text(rt, false, text, f_button_.Get(), r.left, r.top, r.right - r.left, fg, true, true,
       r.bottom - r.top);
}

void SetupWindow::Toggle(ID2D1RenderTarget* rt, bool measure, int id, float x, float y, bool on) {
  const D2D1_RECT_F r = D2D1::RectF(x, y, x + 40.0f, y + 20.0f);
  hot_.push_back({id, D2D1::RectF(r.left - 60.0f, r.top - 6.0f, r.right + 4.0f, r.bottom + 6.0f), true});
  if (measure) {
    return;
  }
  const bool hover = hover_ == id;
  // "On" / "Off" to its left, as Windows' toggle switches.
  Text(rt, false, on ? "On" : "Off", f_body_.Get(), x - 44.0f, y, 36.0f, theme_.text, true, false, 20.0f);
  const D2D1_ROUNDED_RECT track = D2D1::RoundedRect(r, 10.0f, 10.0f);
  const float knob = hover ? 7.0f : 6.0f;
  if (on) {
    draw_brush_->SetColor(hover ? theme_.accent_hover : theme_.accent);
    rt->FillRoundedRectangle(track, draw_brush_);
    draw_brush_->SetColor(theme_.accent_text);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(r.right - 10.0f, y + 10.0f), knob, knob), draw_brush_);
  } else {
    draw_brush_->SetColor(theme_.text2);
    rt->DrawRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(r.left + 0.5f, r.top + 0.5f, r.right - 0.5f,
                                                           r.bottom - 0.5f),
                                               9.5f, 9.5f),
                             draw_brush_, 1.0f);
    rt->FillEllipse(D2D1::Ellipse(D2D1::Point2F(r.left + 10.0f, y + 10.0f), knob, knob), draw_brush_);
  }
}

void SetupWindow::Card(ID2D1RenderTarget* rt, bool measure, float y, float h) {
  if (measure) {
    return;
  }
  if (skin_) {  // all stand on one part of the ground: a line between two is enough
    if (y > cards_.front().first + 1.0f) {
      draw_brush_->SetColor(theme_.card_stroke);
      rt->FillRectangle(D2D1::RectF(kMargin + kPad, y - 3.0f, kWidth - kMargin - kPad, y - 2.0f), draw_brush_);
    }
    return;
  }
  const D2D1_RECT_F r = D2D1::RectF(kMargin + 0.5f, y + 0.5f, kWidth - kMargin - 0.5f, y + h - 0.5f);
  draw_brush_->SetColor(theme_.card);
  rt->FillRoundedRectangle(D2D1::RoundedRect(r, 6.0f, 6.0f), draw_brush_);
  draw_brush_->SetColor(theme_.card_stroke);
  rt->DrawRoundedRectangle(D2D1::RoundedRect(r, 6.0f, 6.0f), draw_brush_, 1.0f);
}

float SetupWindow::Status(ID2D1RenderTarget* rt, bool measure, float x, float y, float w, bool ok, bool warn,
                          const std::string& message) {
  // Segoe Fluent Icons: CompletedSolid, ErrorBadge, Warning.
  const wchar_t* glyph = ok && !warn ? L"\xEC61" : ok ? L"\xE7BA" : L"\xEA39";
  const D2D1_COLOR_F color = ok && !warn ? theme_.success : ok ? theme_.caution : theme_.error;
  if (!measure) {
    draw_brush_->SetColor(color);
    rt->DrawText(glyph, 1, f_glyph_.Get(), D2D1::RectF(x, y + 1.0f, x + 20.0f, y + 21.0f), draw_brush_);
  }
  const float h = Text(rt, measure, message, f_small_.Get(), x + 24.0f, y + 1.0f, w - 24.0f, theme_.text);
  return std::max(h + 1.0f, 18.0f);
}

bool SetupWindow::Part(ID2D1RenderTarget* rt, Skin::Part part, D2D1_RECT_F r, float reach, float shown) {
  if (!skin_) {
    return false;
  }
  float dpi_x = 96.0f, dpi_y = 96.0f;
  rt->GetDpi(&dpi_x, &dpi_y);
  const float scale = dpi_x / 96.0f;
  r = D2D1::RectF(r.left - reach, r.top - reach, r.right + reach, r.bottom + reach);
  const int w = std::max(1, int(std::lround((r.right - r.left) * scale))), h = std::max(1, int(std::lround((r.bottom - r.top) * scale)));
  const bool ground = part == Skin::kGround && !cards_.empty();
  const float top = ground ? cards_.front().first : 0.0f, bottom = ground ? cards_.back().first + cards_.back().second : 0.0f;
  const auto key = std::make_tuple(int(part), w, h, int(top * 4), int(bottom * 4));
  auto i = parts_.find(key);
  if (i == parts_.end()) {
    if (parts_.size() > 60) {  // the page grows and shrinks while it is searched
      parts_.clear();
    }
    i = parts_.emplace(key, Kept{w, h, skin_->paint(part, w, h, scale, top, bottom)}).first;
  }
  ComPtr<ID2D1Bitmap> bitmap;
  if (i->second.px.size() != size_t(w) * size_t(h) ||
      FAILED(rt->CreateBitmap(D2D1::SizeU(UINT32(w), UINT32(h)), i->second.px.data(), UINT32(w) * 4,
                              D2D1::BitmapProperties(D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), dpi_x, dpi_y), &bitmap))) {
    return true;
  }
  const float x = std::round(r.left * scale) / scale, y = std::round(r.top * scale) / scale;  // on whole pixels: no blur
  rt->DrawBitmap(bitmap.Get(), D2D1::RectF(x, y, x + w / scale, y + h / scale), shown, D2D1_BITMAP_INTERPOLATION_MODE_NEAREST_NEIGHBOR);
  return true;
}

bool SetupWindow::UseSkin() {
  const std::shared_ptr<const Skin> now = options_.skin ? options_.skin() : nullptr;
  if (now == skin_) {
    return false;
  }
  skin_ = now;
  parts_.clear();
  own_fonts_.Reset();
  own_face_.clear();
  if (!skin_) {
    return true;
  }
  kWidth = skin_->width;
  kMargin = skin_->margin;
  Theme& t = theme_;
  t.dark = true;
  t.bg = Rgb(0x0C1412);
  t.text = Rgb(skin_->text);
  t.text2 = Rgb(skin_->text2);
  t.text_off = Rgb(skin_->off);
  t.card_stroke = t.track = Rgb(skin_->line);
  t.accent = t.accent_hover = t.accent_pressed = Rgb(skin_->link);
  t.accent_text = Rgb(skin_->main);
  t.success = Rgb(skin_->success);
  t.caution = Rgb(skin_->caution);
  t.error = Rgb(skin_->error);
  // The letters from memory: Windows 10 1703 and later. Without them the texts are in Windows' own.
  ComPtr<IDWriteFactory5> f5;
  ComPtr<IDWriteInMemoryFontFileLoader> loader;
  ComPtr<IDWriteFontFile> file;
  ComPtr<IDWriteFontSetBuilder1> builder;
  ComPtr<IDWriteFontSet> set;
  if (skin_->font.empty() || !dwrite_ || FAILED(dwrite_.As(&f5)) || FAILED(f5->CreateInMemoryFontFileLoader(&loader)) ||
      FAILED(f5->RegisterFontFileLoader(loader.Get())) ||
      FAILED(loader->CreateInMemoryFontFileReference(f5.Get(), skin_->font.data(), UINT32(skin_->font.size()), nullptr, &file)) ||
      FAILED(f5->CreateFontSetBuilder(&builder)) || FAILED(builder->AddFontFile(file.Get())) || FAILED(builder->CreateFontSet(&set)) ||
      FAILED(f5->CreateFontCollectionFromFontSet(set.Get(), &own_fonts_)) || !own_fonts_->GetFontFamilyCount()) {
    own_fonts_.Reset();
    return true;
  }
  ComPtr<IDWriteFontFamily1> family;
  ComPtr<IDWriteLocalizedStrings> names;
  wchar_t name[128] = L"";
  if (SUCCEEDED(own_fonts_->GetFontFamily(0, &family)) && SUCCEEDED(family->GetFamilyNames(&names)) && SUCCEEDED(names->GetString(0, name, 128))) {
    own_face_ = name;
  }
  return true;
}

void SetupWindow::CreateFormats() {
  ComPtr<IDWriteFontCollection> fonts;
  dwrite_->GetSystemFontCollection(&fonts);
  auto has = [&](const wchar_t* name) {
    UINT32 index = 0;
    BOOL exists = FALSE;
    return fonts && SUCCEEDED(fonts->FindFamilyName(name, &index, &exists)) && exists;
  };
  const wchar_t* display = has(L"Segoe UI Variable Display") ? L"Segoe UI Variable Display" : L"Segoe UI";
  const wchar_t* text = has(L"Segoe UI Variable Text") ? L"Segoe UI Variable Text" : L"Segoe UI";
  const wchar_t* icons = has(L"Segoe Fluent Icons") ? L"Segoe Fluent Icons" : L"Segoe MDL2 Assets";
  auto make = [&](const wchar_t* family, float size, DWRITE_FONT_WEIGHT weight, ComPtr<IDWriteTextFormat>* out) {
    dwrite_->CreateTextFormat(family, nullptr, weight, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL,
                              size, L"en-us", out->ReleaseAndGetAddressOf());
  };
  make(display, 28.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, &f_title_);
  make(text, 14.0f, DWRITE_FONT_WEIGHT_NORMAL, &f_body_);
  make(text, 14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD, &f_strong_);
  make(text, 12.0f, DWRITE_FONT_WEIGHT_NORMAL, &f_small_);
  make(text, 14.0f, DWRITE_FONT_WEIGHT_NORMAL, &f_button_);
  make(icons, 16.0f, DWRITE_FONT_WEIGHT_NORMAL, &f_glyph_);
  if (own_fonts_ && !own_face_.empty()) {
    const float k = skin_->font_size;
    auto own = [&](float size, ComPtr<IDWriteTextFormat>* out) {
      dwrite_->CreateTextFormat(own_face_.c_str(), own_fonts_.Get(), DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size * k,
                                L"en-us", out->ReleaseAndGetAddressOf());
    };
    own(30.0f, &f_title_);
    own(16.0f, &f_strong_);
    own(14.0f, &f_button_);
  }
  dwrite_->CreateEllipsisTrimmingSign(f_small_.Get(), &ellipsis_);
}

float SetupWindow::Draw(ID2D1RenderTarget* rt, bool measure) {
  hot_.clear();
  cards_now_.clear();
  if (!measure) {
    rt->Clear(theme_.bg);
    Part(rt, Skin::kGround, D2D1::RectF(0.0f, 0.0f, kWidth, height_));
    for (const auto& [top, height] : cards_) {
      Card(rt, false, top, height);
    }
  }
  const float x0 = kMargin + kPad;
  const float inner_w = kWidth - 2 * (kMargin + kPad);
  float y = std::min(kMargin, 28.0f) - 4.0f;
  // The game's picture left of its name, once known.
  const float art_size = 56.0f;
  const float head_x = art_ ? kMargin + art_size + 14.0f : kMargin;
  const float head_top = y;
  if (art_ && !measure) {
    ComPtr<ID2D1Bitmap> bitmap;
    if (SUCCEEDED(rt->CreateBitmapFromWicBitmap(art_.Get(), nullptr, &bitmap))) {
      rt->DrawBitmap(bitmap.Get(), D2D1::RectF(kMargin, y + 4.0f, kMargin + art_size, y + 4.0f + art_size), 1.0f,
                     D2D1_BITMAP_INTERPOLATION_MODE_LINEAR);
    }
  }
  y += Text(rt, measure, options_.game_name, f_title_.Get(), head_x, y, kWidth - kMargin - head_x, skin_ ? Rgb(skin_->head) : theme_.text);
  y += 2.0f;
  std::string intro = Beside() ? options_.beside_intro : options_.intro;
  if (page_ == Page::kInstalling && !options_.run_at_once) {
    intro = getting_ ? options_.get_busy : Beside() ? options_.beside_busy : options_.busy_text;
  }
  if (!intro.empty()) {
    y += Text(rt, measure, intro, f_body_.Get(), head_x, y, kWidth - kMargin - head_x, skin_ ? Rgb(skin_->head2) : theme_.text2);
  }
  if (art_) {
    y = std::max(y, head_top + 4.0f + art_size);
  }
  y += skin_ ? skin_->above : 18.0f;

  if (page_ == Page::kAsk) {
    y = DrawAsk(rt, measure, y);
  } else if (page_ == Page::kChoose) {
    if (options_.look) {
      y = DrawFound(rt, measure, y);
      y = DrawGet(rt, measure, y);
    }
    for (size_t i = 0; !options_.look && i < options_.discs.size(); ++i) {
      const DiscSlot& slot = options_.discs[i];
      const float top = y;
      float cy = y + 14.0f;
      const float text_w = inner_w - kButtonW - 12.0f;
      Text(rt, measure, slot.label + (slot.optional ? "  (optional)" : ""), f_body_.Get(), x0, cy, text_w,
           theme_.text, true);
      if (slot.file_ok) {
        Button(rt, measure, kBrowse + int(i),
               D2D1::RectF(kWidth - kMargin - kPad - kButtonW, cy + 2.0f, kWidth - kMargin - kPad, cy + 2.0f + kButtonH),
               "Browse...", false, true);
      }
      float row_text_w = text_w;
      if (slot.folder_ok) {
        const float right = kWidth - kMargin - kPad - (slot.file_ok ? kButtonW + 8.0f : 0.0f);
        Button(rt, measure, kBrowseFolder + int(i), D2D1::RectF(right - kButtonW, cy + 2.0f, right, cy + 2.0f + kButtonH),
               "Folder...", false, true);
        row_text_w -= slot.file_ok ? kButtonW + 8.0f : 0.0f;
      }
      const fs::path& path = choices_.discs[i];
      Text(rt, measure,
           path.empty() && !slot.empty_note.empty() ? slot.empty_note
           : path.empty() ? std::string(slot.folder_ok ? "No disc image or game folder selected" : "No disc image selected")
                        : rex::path_to_utf8(path),
           f_small_.Get(), x0, cy + 21.0f, row_text_w, theme_.text2, true);
      cy += 44.0f;
      if (!path.empty() && checked_[i]) {
        cy += 6.0f;
        cy += Status(rt, measure, x0, cy, inner_w, checks_[i].ok, checks_[i].warn, checks_[i].message);
      }
      if ((path.empty() || !checks_[i].ok || checks_[i].warn) && !slot.recommended.empty()) {
        cy += 8.0f;
        std::string rec = "Recommended: " + slot.recommended;
        if (slot.recommended_size) {
          rec += " (" + FormatBytes(slot.recommended_size) + ")";
        }
        rec += ". Any dump of this same version works.";
        cy += Text(rt, measure, rec, f_small_.Get(), x0, cy, inner_w, theme_.text2);
        if (!slot.recommended_sha1.empty()) {
          cy += Text(rt, measure, "SHA-1 " + slot.recommended_sha1, f_small_.Get(), x0, cy, inner_w,
                     theme_.text2);
        }
      }
      if (slot.optional && path.empty() && !slot.missing_note.empty()) {
        cy += 4.0f;
        cy += Text(rt, measure, slot.missing_note, f_small_.Get(), x0, cy, inner_w, theme_.text2);
      }
      cy += 14.0f;
      cards_now_.push_back({top, cy - top});
      y = cy + 6.0f;
    }
    if (options_.look && !unfolded_) {
      y = DrawFolded(rt, measure, y);
    } else {
      const float top = y;
      float cy = y + 14.0f;
      const float text_w = inner_w - kButtonW - 12.0f;
      Text(rt, measure, options_.in_place ? "Installs here" : "Install location", f_body_.Get(), x0, cy, text_w,
           theme_.text, true);
      if (!options_.in_place) {
        Button(rt, measure, kChangeDir,
               D2D1::RectF(kWidth - kMargin - kPad - kButtonW, cy + 2.0f, kWidth - kMargin - kPad,
                           cy + 2.0f + kButtonH),
               "Change...", false, true);
      }
      Text(rt, measure, rex::path_to_utf8(choices_.install_dir), f_small_.Get(), x0, cy + 21.0f, text_w,
           theme_.text2, true);
      cy += 44.0f;
      if (!dir_error_.empty()) {
        cy += 6.0f;
        cy += Status(rt, measure, x0, cy, inner_w, false, false, dir_error_);
      } else if (needed_) {
        cy += 6.0f;
        const bool enough = free_ >= needed_;
        const std::string space = SpaceLine() + ".";
        if (enough) {
          cy += Text(rt, measure, space, f_small_.Get(), x0, cy, inner_w, theme_.text2);
        } else {
          cy += Status(rt, measure, x0, cy, inner_w, false, false,
                       space + (options_.installed_at.empty() || Beside() ? " Free some space or pick another drive." : " Free some space there."));
        }
      }
      cards_now_.push_back({top, cy + 14.0f - top});
      y = cy + 14.0f + 6.0f;
    }
    const bool folded = options_.look && !unfolded_;
    if (!folded && !options_.extra_label.empty() && (!options_.extra_shown || options_.extra_shown(choices_))) {
      const float top = y;
      Text(rt, measure, options_.extra_label, f_body_.Get(), x0, y + 20.0f, inner_w - 120.0f, theme_.text, true);
      Toggle(rt, measure, kToggleExtra, kWidth - kMargin - kPad - 40.0f, y + 20.0f, choices_.extra);
      cards_now_.push_back({top, 60.0f});
      y += 66.0f;
    }
    if (!options_.controls_label.empty() && (!options_.controls_shown || options_.controls_shown(choices_))) {
      const float top = y;
      Text(rt, measure, options_.controls_label, f_body_.Get(), x0, y + 12.0f, inner_w - 120.0f, theme_.text, true);
      Text(rt, measure, choices_.modern ? options_.controls_on : options_.controls_off, f_small_.Get(), x0, y + 34.0f,
           inner_w - 120.0f, theme_.text2, true);
      Toggle(rt, measure, kToggleControls, kWidth - kMargin - kPad - 40.0f, y + 22.0f, choices_.modern);
      cards_now_.push_back({top, 64.0f});
      y += 70.0f;
    }
    if (!folded && !options_.in_place) {
      const float top = y;
      float cy = y + 10.0f;
      Text(rt, measure, "Desktop shortcut", f_body_.Get(), x0, cy + 10.0f, inner_w - 120.0f, theme_.text, true);
      Toggle(rt, measure, kToggleDesktop, kWidth - kMargin - kPad - 40.0f, cy + 10.0f, choices_.desktop_shortcut);
      cy += 40.0f;
      Text(rt, measure, "Start menu shortcut", f_body_.Get(), x0, cy + 10.0f, inner_w - 120.0f, theme_.text,
           true);
      Toggle(rt, measure, kToggleStartMenu, kWidth - kMargin - kPad - 40.0f, cy + 10.0f,
             choices_.start_menu_shortcut);
      cy += 40.0f;
      cards_now_.push_back({top, cy + 10.0f - top});
      y = cy + 10.0f + 6.0f;
    }
  } else {
    const float top = y;
    float cy = y + 16.0f;
    if (page_ == Page::kInstalling) {
      std::lock_guard<std::mutex> lock(mutex_);
      double total = 0, done = 0;
      for (size_t i = 0; i < steps_.size(); ++i) {
        total += steps_[i].weight;
        if (i < step_index_) {
          done += steps_[i].weight;
        } else if (i == step_index_) {
          done += steps_[i].weight * step_fraction_;
        }
      }
      const double fraction = total > 0 ? done / total : 0;
      fraction_ = fraction;
      const std::string label = step_index_ < steps_.size() ? steps_[step_index_].label : std::string("Finishing");
      cy += Text(rt, measure, label, f_strong_.Get(), x0, cy, inner_w - 60.0f, theme_.text, true);
      Text(rt, measure, fmt::format("{}%", int(fraction * 100.0)), f_body_.Get(), kWidth - kMargin - kPad - 60.0f,
           cy - 20.0f, 60.0f, theme_.text2, true);
      cy += 12.0f;
      if (skin_) {  // a real bar, as the game has them
        if (!measure) {
          Part(rt, Skin::kTrack, D2D1::RectF(x0, cy, x0 + inner_w, cy + 14.0f));
          if (fraction > 0) {
            Part(rt, Skin::kBar, D2D1::RectF(x0, cy, x0 + std::max(4.0f, float(inner_w * fraction)), cy + 14.0f));
          }
        }
        cy += 10.0f;
      } else if (!measure) {
        const D2D1_RECT_F track = D2D1::RectF(x0, cy, x0 + inner_w, cy + 4.0f);
        draw_brush_->SetColor(theme_.track);
        rt->FillRoundedRectangle(D2D1::RoundedRect(track, 2.0f, 2.0f), draw_brush_);
        if (fraction > 0) {
          draw_brush_->SetColor(theme_.accent);
          rt->FillRoundedRectangle(
              D2D1::RoundedRect(D2D1::RectF(x0, cy, x0 + std::max(4.0f, float(inner_w * fraction)), cy + 4.0f), 2.0f,
                                2.0f),
              draw_brush_);
        }
      }
      cy += 4.0f + 10.0f;
      const std::string left = TimeLeft(fraction);
      if (!left.empty()) {
        Text(rt, measure, left, f_small_.Get(), kWidth - kMargin - kPad - 130.0f, cy, 134.0f, theme_.text2, true);
      }
      cy += std::max(16.0f, Text(rt, measure, detail_.empty() ? std::string(" ") : detail_, f_small_.Get(), x0, cy,
                                 inner_w - 146.0f, theme_.text2, true));
    } else if (page_ == Page::kDone) {
      cy += Status(rt, measure, x0, cy, inner_w, true, false, options_.game_name + " is installed.");
      if (!options_.done_text.empty()) {
        cy += 6.0f;
        cy += Text(rt, measure, options_.done_text, f_small_.Get(), x0 + 24.0f, cy, inner_w - 24.0f, theme_.text2);
      }
    } else {
      std::string error;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        error = error_;
      }
      cy += Status(rt, measure, x0, cy, inner_w, false, false,
                   error == "Stopped." ? std::string("The installation was stopped.")
                                       : std::string("The installation didn't finish."));
      if (error != "Stopped.") {
        cy += 6.0f;
        cy += Text(rt, measure, error, f_small_.Get(), x0 + 24.0f, cy, inner_w - 24.0f, theme_.text);
      }
      cy += 6.0f;
      cy += Text(rt, measure, options_.nothing_changed, f_small_.Get(), x0 + 24.0f,
                 cy, inner_w - 24.0f, theme_.text2);
    }
    cards_now_.push_back({top, cy + 16.0f - top});
    y = cy + 16.0f + 6.0f;
  }

  // Footer: the secondary button, then the primary (accent) one on the right.
  y += skin_ ? skin_->below : 12.0f;
  const float footer_h = page_ == Page::kChoose || page_ == Page::kAsk ? 40.0f : kButtonH;  // the one button of this page
  const D2D1_RECT_F primary = D2D1::RectF(kWidth - kMargin - kButtonW - (page_ == Page::kChoose ? 76.0f : page_ == Page::kAsk ? 126.0f : 16.0f), y,
                                          kWidth - kMargin, y + footer_h);
  const D2D1_RECT_F secondary = D2D1::RectF(primary.left - 8.0f - kButtonW - 16.0f, y, primary.left - 8.0f,
                                            y + footer_h);
  switch (page_) {
    case Page::kChoose:
      Button(rt, measure, kSecondary, secondary, "Close", false, true);
      Button(rt, measure, kPrimary, primary, Beside() ? options_.beside_label : options_.install_label, true, CanInstall());
      break;
    case Page::kAsk:
      Button(rt, measure, kSecondary, secondary, "Back", false, true);
      Button(rt, measure, kPrimary, primary, ask_slot_ < 0 ? "DOWNLOAD AND INSTALL" : "DOWNLOAD", true, true);
      break;
    case Page::kInstalling:
      Button(rt, measure, kSecondary, primary, "Cancel", false, true);
      break;
    case Page::kDone:
      Button(rt, measure, kSecondary, secondary, "Close", false, true);
      Button(rt, measure, kPrimary, primary, "Play", true, true);
      break;
    case Page::kFailed:
      Button(rt, measure, kSecondary, secondary, "Close", false, true);
      Button(rt, measure, kPrimary, primary, options_.run_at_once ? "Try again" : "Back", true, true);
      break;
  }
  y += footer_h + std::min(kMargin, 28.0f);
  if (measure) {
    cards_ = cards_now_;
    height_ = y;
  }
  return y;
}

// The first card: a line per slot with a sign, what it is, where it is, and a way to change it. While the search runs: how far it is.
float SetupWindow::DrawFound(ID2D1RenderTarget* rt, bool measure, float y) {
  const float x0 = kMargin + kPad, right = kWidth - kMargin - kPad, inner_w = right - x0, top = y;
  const float tx = x0 + 28.0f, change_w = skin_ ? 92.0f : 84.0f, small_h = 28.0f, again_w = skin_ ? 112.0f : 92.0f, folder_w = skin_ ? 140.0f : 116.0f;
  float cy = y + 14.0f;
  if (looking_) {
    std::string where;
    {
      std::lock_guard<std::mutex> lock(look_context_.mutex);
      where = look_context_.where;
    }
    const float text_w = inner_w - kButtonW - 12.0f;
    Text(rt, measure, "Looking for the game...", f_strong_.Get(), x0, cy, text_w, theme_.text, true);
    Button(rt, measure, kLookStop, D2D1::RectF(right - kButtonW, cy + 2.0f, right, cy + 2.0f + kButtonH), "Stop",
           false, true);
    const uint64_t n = look_context_.count;
    Text(rt, measure, where, f_small_.Get(), x0, cy + 21.0f, text_w, theme_.text2, true);
    cy += 46.0f;
    if (!measure) {
      const float w = inner_w * 0.25f, at = float(GetTickCount64() % 1600) / 1600.0f * (inner_w + w) - w;
      draw_brush_->SetColor(theme_.track);
      rt->FillRoundedRectangle(D2D1::RoundedRect(D2D1::RectF(x0, cy, right, cy + 4.0f), 2.0f, 2.0f), draw_brush_);
      draw_brush_->SetColor(theme_.accent);
      rt->FillRoundedRectangle(
          D2D1::RoundedRect(D2D1::RectF(std::max(x0, x0 + at), cy, std::max(x0, std::min(right, x0 + at + w)),
                                        cy + 4.0f),
                            2.0f, 2.0f),
          draw_brush_);
    }
    cy += 10.0f;
    cy += Text(rt, measure, n == 1 ? std::string("1 folder looked at") : fmt::format("{} folders looked at", n),
               f_small_.Get(), x0, cy, inner_w, theme_.text2, true);
    cards_now_.push_back({top, cy + 14.0f - top});
    return cy + 14.0f + 6.0f;
  }
  const bool nothing = choices_.discs.empty() || choices_.discs[0].empty();
  float bx = right;
  Button(rt, measure, kLookFolder, D2D1::RectF(bx - folder_w, cy + 2.0f, bx, cy + 2.0f + small_h), "Other folder...",
         false, true);
  bx -= folder_w + 8.0f;
  if (!looked_in_.empty()) {
    Button(rt, measure, kLookAgain, D2D1::RectF(bx - again_w, cy + 2.0f, bx, cy + 2.0f + small_h), "Look again", false,
           true);
    bx -= again_w + 8.0f;
  }
  Text(rt, measure, nothing ? "What the game needs" : "What was found", f_strong_.Get(), x0, cy, bx - x0, theme_.text,
       true);
  if (!looked_in_.empty()) {
    Text(rt, measure, "in " + rex::path_to_show(shown_in_.empty() ? looked_in_ : shown_in_), f_small_.Get(), x0,
         cy + 20.0f, bx - x0, theme_.text2, true);
  }
  cy += 44.0f;
  if (nothing && seen_[0].empty() && !options_.look_note.empty()) {
    cy += Text(rt, measure, options_.look_note, f_small_.Get(), x0, cy, inner_w, theme_.text);
    cy += 10.0f;
  }
  std::vector<size_t> order = options_.order;
  if (order.empty()) {
    for (size_t i = 0; i < options_.discs.size(); ++i) {
      order.push_back(i);
    }
  }
  for (size_t i : order) {
    const DiscSlot& slot = options_.discs[i];
    const fs::path& path = choices_.discs[i];
    const DiscCheck& check = checks_[i];
    const bool chosen = checked_[i];
    const bool good = check.ok && !check.warn, fine = check.fine && !check.ok;
    if (!measure) {  // a line between them
      draw_brush_->SetColor(theme_.card_stroke);
      rt->FillRectangle(D2D1::RectF(x0, cy, right, cy + 1.0f), draw_brush_);
    }
    cy += 9.0f;
    const float text_w = right - tx - change_w - 12.0f;
    float links_h = 0.0f;
    // Segoe Fluent Icons: CompletedSolid, Warning, Info, ErrorBadge, CircleRing.
    const wchar_t* glyph = check.spare && chosen ? L"\xE946" : !chosen ? L"\xEA3A" : good ? L"\xEC61" : check.ok || (fine && check.warn) ? L"\xE7BA" : fine ? L"\xE946" : L"\xEA39";
    const D2D1_COLOR_F color = !chosen                                   ? theme_.text_off
                               : check.spare                             ? theme_.text2
                               : good                                    ? theme_.success
                               : check.ok || (fine && check.warn)        ? theme_.caution
                               : fine                                    ? theme_.text2
                                                                         : theme_.error;
    if (!measure) {
      draw_brush_->SetColor(color);
      rt->DrawText(glyph, 1, f_glyph_.Get(), D2D1::RectF(x0, cy + 2.0f, x0 + 20.0f, cy + 22.0f), draw_brush_);
    }
    if (chosen && !check.ok && !fine) {  // what can be done about it, in the line itself
      const GetItem* item = Item(i);
      const int get = kGetOne + int(i), choose = kChange + int(i);
      if (item) {
        hot_.push_back({get, D2D1::RectF(right - change_w, cy - 4.0f, right, cy + 19.0f), true});
        Text(rt, measure, "Get it", f_small_.Get(), right - change_w, cy + 3.0f, change_w, hover_ == get ? theme_.text : theme_.accent, true);
      }
      const float at = item ? cy + 18.0f : cy;
      hot_.push_back({choose, D2D1::RectF(right - change_w, at - (item ? -1.0f : 4.0f), right, at + 24.0f), true});
      Text(rt, measure, slot.file_ok ? "Choose file..." : "Choose...", f_small_.Get(), right - change_w, at + 3.0f, change_w, hover_ == choose ? theme_.text : theme_.accent, true);
      links_h = item ? 42.0f : 0.0f;
    } else if (!(check.spare && check.fine)) {  // "Change..." as a quiet word: it is hardly ever needed
      const int id = kChange + int(i);
      hot_.push_back({id, D2D1::RectF(right - change_w, cy - 4.0f, right, cy + 26.0f), true});
      Text(rt, measure, "Change...", f_small_.Get(), right - 56.0f, cy + 3.0f, 60.0f,
           hover_ == id ? theme_.text : theme_.accent, true);
    }
    const float line_top = cy;
    const std::string state = State(i);
    cy += Text(rt, measure, slot.label + (slot.optional && !check.spare ? "  (optional)" : "") + (state.empty() ? "" : ": " + state), f_strong_.Get(), tx, cy, text_w,
               theme_.text, true);
    cy += 1.0f;
    cy += Text(rt, measure, chosen ? check.message : slot.empty_note, f_small_.Get(), tx, cy, text_w,
               chosen ? theme_.text : theme_.text2);
    const auto& alike = alike_[i];
    if (alike.size() > 1) {
      cy += 4.0f;
      cy += Text(rt, measure, fmt::format("There are {} good copies. Any of them will do:", alike.size()),
                 f_small_.Get(), tx, cy, text_w, theme_.text);
      for (size_t k = 0; k < alike.size() && k < 4; ++k) {  // more of them: with Change
        cy += 3.0f;
        const bool on = alike[k] == path;
        hot_.push_back({kOther + int(i) * 20 + int(k), D2D1::RectF(tx, cy, right, cy + 20.0f), true});
        if (!measure) {
          const D2D1_POINT_2F c = D2D1::Point2F(tx + 8.0f, cy + 10.0f);
          const bool hover = hover_ == kOther + int(i) * 20 + int(k);
          draw_brush_->SetColor(on ? theme_.accent : hover ? theme_.text : theme_.text2);
          if (on) {
            rt->FillEllipse(D2D1::Ellipse(c, 7.5f, 7.5f), draw_brush_);
            draw_brush_->SetColor(theme_.accent_text);
            rt->FillEllipse(D2D1::Ellipse(c, hover ? 4.0f : 3.2f, hover ? 4.0f : 3.2f), draw_brush_);
          } else {
            rt->DrawEllipse(D2D1::Ellipse(c, 7.0f, 7.0f), draw_brush_, 1.0f);
          }
        }
        Text(rt, measure, rex::path_to_show(alike[k]), f_small_.Get(), tx + 24.0f, cy + 2.0f, right - tx - 24.0f,
             on ? theme_.text : theme_.text2, true);
        cy += 20.0f;
      }
    } else if (!path.empty() || (chosen && !seen_[i].empty())) {
      cy += 1.0f;
      cy += Text(rt, measure, Short(path.empty() ? seen_[i] : path), f_small_.Get(), tx, cy, text_w, theme_.text2,
                 true);
    }
    cy = std::max(cy, line_top + std::max(small_h, links_h));
    if (chosen && (!check.ok || check.warn) && !check.more.empty()) {
      cy += 3.0f;
      cy += Text(rt, measure, check.more, f_small_.Get(), tx, cy, right - tx, theme_.text2);
    }
    cy += 9.0f;
  }
  for (const std::string* note : {&together_, &look_note_}) {
    if (!note->empty()) {
      cy += 2.0f;
      cy += Status(rt, measure, x0, cy, inner_w, note != &together_, true, *note);
      cy += 6.0f;
    }
  }
  cards_now_.push_back({top, cy + 5.0f - top});
  return cy + 5.0f + 6.0f;
}

// A path as the player knows it: without the folder that stands over the lines already.
std::string SetupWindow::Short(const fs::path& p) const {
  const std::string all = rex::path_to_show(p), in = rex::path_to_show(shown_in_.empty() ? looked_in_ : shown_in_);
  if (all == in) {
    return "in this folder";
  }
  return !in.empty() && all.size() > in.size() + 1 && all.starts_with(in) && (all[in.size()] == '\\' || in.back() == '\\')
             ? all.substr(in.size() + (in.back() == '\\' ? 0 : 1))
             : all;
}

std::string SetupWindow::State(size_t slot) const {
  const DiscCheck& c = checks_[slot];
  return !checked_[slot] ? "" : c.spare ? "not needed" : c.ok ? "found" : c.fine ? "not here" : choices_.discs[slot].empty() && seen_[slot].empty() ? "missing" : "cannot be used";
}

void SetupWindow::Ask(int slot) {
  if (page_ != Page::kChoose || looking_) {
    return;
  }
  ask_slot_ = slot;
  if (!Asked().empty()) {
    SetPage(Page::kAsk);
  }
}

std::vector<GetItem> SetupWindow::Asked() const {
  std::vector<GetItem> v;
  for (const auto& i : get_items_) {
    if (ask_slot_ >= 0 ? i.slot == ask_slot_ : !i.optional || choices_.get_optional) {
      v.push_back(i);
    }
  }
  return v;
}

// One sentence: what, how large, from whom.
std::string SetupWindow::AskText() const {
  const auto v = Asked();
  std::string s = "The setup downloads ";
  for (size_t i = 0; i < v.size(); ++i) {
    s += fmt::format("{}{} ({}) from {}", !i ? "" : i + 1 < v.size() ? ", " : " and ", v[i].name, FormatBytes(v[i].bytes), v[i].from);
  }
  return s + (ask_slot_ < 0 ? ". Then it installs the game by itself." : ".");
}

float SetupWindow::DrawAsk(ID2D1RenderTarget* rt, bool measure, float y) {
  const float x0 = kMargin + kPad, inner_w = kWidth - 2 * x0, top = y;
  float cy = y + 16.0f;
  cy += Text(rt, measure, ask_slot_ < 0 ? "Download what is missing, and install?" : "Download it?", f_strong_.Get(), x0, cy, inner_w, theme_.text, true);
  cy += 8.0f;
  cy += Text(rt, measure, AskText(), f_body_.Get(), x0, cy, inner_w, theme_.text);
  uint64_t all = 0;
  for (const auto& i : Asked()) {
    all += i.bytes;
  }
  const int m = int(std::ceil(double(all) * 8 / 50.0 / 6e7));
  cy += 8.0f;
  cy += Text(rt, measure, fmt::format("{} in all, about {} minute{} at 50 Mbit/s. It can be stopped and goes on from there. Only these files, and only from these addresses; the game itself is never downloaded.", FormatBytes(all), m, m == 1 ? "" : "s"),
             f_small_.Get(), x0, cy, inner_w, theme_.text2);
  cards_now_.push_back({top, cy + 16.0f - top});
  return cy + 16.0f + 6.0f;
}

// The second card: what is missing, from where it would come and how large it is. Nothing is asked of the internet before the button is pressed.
float SetupWindow::DrawGet(ID2D1RenderTarget* rt, bool measure, float y) {
  if (get_items_.empty() || looking_) {
    return y;
  }
  const float x0 = kMargin + kPad, right = kWidth - kMargin - kPad, inner_w = right - x0, top = y, get_w = skin_ ? 200.0f : 160.0f;
  bool needed = false, optional = false;
  uint64_t all = 0;
  for (const auto& i : get_items_) {
    needed |= !i.optional;
    optional |= i.optional;
    all += i.optional && !choices_.get_optional ? 0 : i.bytes;
  }
  float cy = y + 14.0f;
  Text(rt, measure, needed ? "Something is missing" : "Optional", f_strong_.Get(), x0, cy, inner_w - get_w - 12.0f,
       theme_.text, true);
  Button(rt, measure, kGet, D2D1::RectF(right - get_w, cy, right, cy + kButtonH), needed ? "Get what is missing" : "Get it", needed, all > 0);
  if (all) {
    auto minutes = [&](double mbit) {
      const int m = int(std::ceil(double(all) * 8 / mbit / 6e7));
      return fmt::format("{} minute{}", m, m == 1 ? "" : "s");
    };
    Text(rt, measure, fmt::format("{} from the internet: about {} at 50 Mbit/s", FormatBytes(all), minutes(50)),
         f_small_.Get(), x0, cy + 20.0f, inner_w - get_w - 12.0f, theme_.text2, true);
  }
  cy += 46.0f;
  for (const auto& i : get_items_) {
    const bool on = !i.optional || choices_.get_optional;
    Text(rt, measure, i.name + (i.optional && needed ? "  (optional)" : ""), f_small_.Get(), x0, cy, 230.0f,
         on ? theme_.text : theme_.text_off, true);
    Text(rt, measure, FormatBytes(i.bytes), f_small_.Get(), x0 + 232.0f, cy, 60.0f, on ? theme_.text2 : theme_.text_off, true);
    Text(rt, measure, i.from, f_small_.Get(), x0 + 292.0f, cy, right - x0 - 292.0f - (i.optional && needed ? 92.0f : 0.0f), on ? theme_.text2 : theme_.text_off, true);
    if (i.optional && needed) {
      Toggle(rt, measure, kGetOptional, right - 40.0f, cy - 2.0f, choices_.get_optional);
    }
    cy += 22.0f;
  }
  if (!options_.get_note.empty()) {
    cy += 4.0f;
    cy += Text(rt, measure, options_.get_note, f_small_.Get(), x0, cy, inner_w, theme_.text2);
  }
  float lx = x0;
  cy += options_.get_links.empty() ? 0.0f : 3.0f;
  for (size_t k = 0; k < options_.get_links.size() && k < 4; ++k) {
    const int id = kLink + int(k);
    const float w = (inner_w - 12.0f) / float(options_.get_links.size());
    hot_.push_back({id, D2D1::RectF(lx, cy, lx + w, cy + 18.0f), true});
    Text(rt, measure, options_.get_links[k].first, f_small_.Get(), lx, cy + 1.0f, w,
         hover_ == id ? theme_.text : theme_.accent, true);
    lx += w + 12.0f;
  }
  cy += options_.get_links.empty() ? 0.0f : 18.0f;
  if (!get_error_.empty()) {
    cy += 6.0f;
    cy += Status(rt, measure, x0, cy, inner_w, get_error_ == "Stopped.", true,
                 get_error_ == "Stopped." ? std::string("Stopped. What has come stays: the button goes on from there.") : get_error_);
  }
  cards_now_.push_back({top, cy + 12.0f - top});
  return cy + 12.0f + 6.0f;
}

// The third card, folded: where the game goes, in one line. Whoever wants it otherwise opens it.
float SetupWindow::DrawFolded(ID2D1RenderTarget* rt, bool measure, float y) {
  const float x0 = kMargin + kPad, right = kWidth - kMargin - kPad, inner_w = right - x0, top = y;
  float cy = y + 12.0f;
  const float text_w = inner_w - kButtonW - 12.0f;
  Text(rt, measure, "Installs into", skin_ ? f_strong_.Get() : f_body_.Get(), x0, cy, text_w, theme_.text, true);
  Button(rt, measure, kOptions, D2D1::RectF(right - kButtonW, cy + 2.0f, right, cy + 2.0f + kButtonH), "Options...",
         false, true);
  Text(rt, measure, rex::path_to_show(choices_.install_dir), f_small_.Get(), x0, cy + 21.0f, text_w, theme_.text2,
       true);
  cy += 39.0f;
  if (!dir_error_.empty()) {
    cy += 4.0f;
    cy += Status(rt, measure, x0, cy, inner_w, false, false, dir_error_);
  } else if (needed_) {
    const std::string space = SpaceLine();
    if (free_ >= needed_) {
      cy += Text(rt, measure, space, f_small_.Get(), x0, cy, text_w, theme_.text2, true);
    } else {
      cy += 4.0f;
      cy += Status(rt, measure, x0, cy, inner_w, false, false,
                   space + (options_.installed_at.empty() || Beside() ? ". Free some space, or choose another drive under Options." : ". Free some space there."));
    }
  }
  cy = std::max(cy, top + 12.0f + 2.0f + kButtonH);
  cards_now_.push_back({top, cy + 12.0f - top});
  return cy + 12.0f + 6.0f;
}

bool SetupWindow::CreateDeviceResources() {
  if (target_) {
    return true;
  }
  RECT rc;
  GetClientRect(hwnd_, &rc);
  D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE);
  props.dpiX = props.dpiY = float(dpi_);
  if (FAILED(d2d_->CreateHwndRenderTarget(
          props, D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(UINT32(rc.right), UINT32(rc.bottom))),
          &target_))) {
    return false;
  }
  target_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_CLEARTYPE);
  target_->CreateSolidColorBrush(theme_.text, &brush_);
  return true;
}

void SetupWindow::Paint() {
  PAINTSTRUCT ps;
  BeginPaint(hwnd_, &ps);
  if (CreateDeviceResources()) {
    target_->BeginDraw();
    draw_brush_ = brush_.Get();
    // Two passes: layout (where the cards go), then everything, cards first.
    Draw(target_.Get(), true);
    const float h = Draw(target_.Get(), false);
    if (target_->EndDraw() == D2DERR_RECREATE_TARGET) {
      target_.Reset();
      brush_.Reset();
    }
    if (std::abs(h - content_h_) > 0.5f) {
      content_h_ = h;
      FitWindow();
    }
  }
  EndPaint(hwnd_, &ps);
}

void SetupWindow::FitWindow() {
  // The whole page has to be on the screen, buttons too: where it is too tall (a high scaling on a small screen) everything is drawn smaller, and the window is moved up
  // when it would hang over the lower edge.
  const DWORD style = DWORD(GetWindowLongPtrW(hwnd_, GWL_STYLE));
  RECT frame{};
  AdjustWindowRectExForDpi(&frame, style, FALSE, 0, screen_dpi_);
  MONITORINFO mi{sizeof(mi)};
  GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
  if (setup::test.screen_h) {
    mi.rcWork = {0, 0, setup::test.screen_w, setup::test.screen_h};
  }
  const float room_w = float(mi.rcWork.right - mi.rcWork.left - (frame.right - frame.left));
  const float room_h = float(mi.rcWork.bottom - mi.rcWork.top - (frame.bottom - frame.top));
  const UINT fits = UINT(std::max(48.0f, std::floor(96.0f * std::min(room_w / kWidth, room_h / content_h_))));
  const UINT use = std::min(screen_dpi_, fits);
  if (use != dpi_) {
    dpi_ = use;
    target_.Reset();
    brush_.Reset();
  }
  const int w = int(std::lround(kWidth * dpi_ / 96.0f)) + frame.right - frame.left;
  const int h = int(std::lround(content_h_ * dpi_ / 96.0f)) + frame.bottom - frame.top;
  RECT now;
  GetWindowRect(hwnd_, &now);
  if (!test_) {
    now.left = std::max(mi.rcWork.left, std::min(now.left, mi.rcWork.right - w));
    now.top = std::max(mi.rcWork.top, std::min(now.top, mi.rcWork.bottom - h));
  }
  if (setup::test.screen_h) {
    setup::Log(fmt::format("setup window: {} x {} on {} x {} at {} dpi, drawn with {}", w, h, setup::test.screen_w, setup::test.screen_h, screen_dpi_, dpi_));
  }
  SetWindowPos(hwnd_, nullptr, now.left, now.top, w, h,
               SWP_NOZORDER | SWP_NOACTIVATE);
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void SetupWindow::Snap(const std::string& name) {
  const std::string dir = setup::test.snap_dir;
  if (dir.empty()) {
    return;
  }
  ComPtr<IWICImagingFactory> wic;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic)))) {
    return;
  }
  // Measured first, so the picture has the window's height.
  ComPtr<IWICBitmap> probe;
  wic->CreateBitmap(8, 8, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &probe);
  ComPtr<ID2D1RenderTarget> probe_rt;
  d2d_->CreateWicBitmapRenderTarget(probe.Get(), D2D1::RenderTargetProperties(), &probe_rt);
  const float h = probe_rt ? Draw(probe_rt.Get(), true) : content_h_;
  if (std::abs(h - content_h_) > 0.5f) {  // as OnPaint does it: a window that is not shown is never painted
    content_h_ = h;
    FitWindow();
  }
  // At 96 dpi, or as the pretended screen has it (setup::test.screen_dpi).
  const float snap_dpi = setup::test.screen_dpi ? float(dpi_) : 96.0f;
  const UINT w_px = UINT(std::ceil(kWidth * snap_dpi / 96.0f)), h_px = UINT(std::ceil(h * snap_dpi / 96.0f));
  ComPtr<IWICBitmap> bitmap;
  if (FAILED(wic->CreateBitmap(w_px, h_px, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &bitmap))) {
    return;
  }
  D2D1_RENDER_TARGET_PROPERTIES props = D2D1::RenderTargetProperties(
      D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED),
      snap_dpi, snap_dpi);
  ComPtr<ID2D1RenderTarget> rt;
  if (FAILED(d2d_->CreateWicBitmapRenderTarget(bitmap.Get(), props, &rt))) {
    return;
  }
  ComPtr<ID2D1SolidColorBrush> brush;
  rt->CreateSolidColorBrush(theme_.text, &brush);
  rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  ID2D1SolidColorBrush* saved = draw_brush_;
  draw_brush_ = brush.Get();
  rt->BeginDraw();
  Draw(rt.Get(), false);
  rt->EndDraw();
  draw_brush_ = saved;
  std::error_code ec;
  fs::create_directories(fs::u8path(dir), ec);
  const fs::path file = fs::u8path(dir) / fmt::format("{:02}_{}.png", snap_count_++, name);
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapEncoder> encoder;
  ComPtr<IWICBitmapFrameEncode> frame;
  if (FAILED(wic->CreateStream(&stream)) || FAILED(stream->InitializeFromFilename(file.c_str(), GENERIC_WRITE)) ||
      FAILED(wic->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder)) ||
      FAILED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)) ||
      FAILED(encoder->CreateNewFrame(&frame, nullptr)) || FAILED(frame->Initialize(nullptr))) {
    return;
  }
  frame->SetSize(w_px, h_px);
  WICPixelFormatGUID format = GUID_WICPixelFormat32bppPBGRA;
  frame->SetPixelFormat(&format);
  frame->WriteSource(bitmap.Get(), nullptr);
  frame->Commit();
  encoder->Commit();
  REXLOG_INFO("Setup: page picture {}", rex::path_to_utf8(file));
}

void SetupWindow::CheckSlot(size_t slot) {
  const fs::path& p = choices_.discs[slot];
  checked_[slot] = !p.empty();
  checks_[slot] = p.empty() || !options_.check_disc ? DiscCheck{} : options_.check_disc(slot, p);
  if (!p.empty()) {
    REXLOG_INFO("Setup: {} {} - {}", options_.discs[slot].label, rex::path_to_utf8(p), checks_[slot].message);
  }
  if (!p.empty() && checks_[slot].ok && options_.disc_art && art_bytes_.empty()) {
    TakeArt(options_.disc_art(slot, p));
  }
}

void SetupWindow::TakeArt(const std::vector<uint8_t>& bytes) {
  if (bytes.empty()) {
    return;
  }
  art_bytes_ = bytes;
  ApplyArt();
}

// The picture as a bitmap for drawing and as the window's icons (title bar, taskbar, Alt+Tab).
void SetupWindow::ApplyArt() {
  if (!hwnd_ || art_bytes_.empty() || art_) {
    return;
  }
  ComPtr<IWICImagingFactory> wic;
  ComPtr<IWICStream> stream;
  ComPtr<IWICBitmapDecoder> decoder;
  ComPtr<IWICBitmapFrameDecode> frame;
  ComPtr<IWICFormatConverter> converter;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic))) ||
      FAILED(wic->CreateStream(&stream)) ||
      FAILED(stream->InitializeFromMemory(art_bytes_.data(), DWORD(art_bytes_.size()))) ||
      FAILED(wic->CreateDecoderFromStream(stream.Get(), nullptr, WICDecodeMetadataCacheOnLoad, &decoder)) ||
      FAILED(decoder->GetFrame(0, &frame)) || FAILED(wic->CreateFormatConverter(&converter)) ||
      FAILED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0,
                                   WICBitmapPaletteTypeCustom)) ||
      FAILED(wic->CreateBitmapFromSource(converter.Get(), WICBitmapCacheOnLoad, &art_))) {
    REXLOG_WARN("Setup: the game's picture can't be decoded");
    art_.Reset();
    return;
  }
  if (!options_.art.empty()) {
    return;  // the program's own icon has every size, sharper than this one made smaller
  }
  // PNG bytes are an icon resource as they are (Windows Vista and later).
  const UINT dpi = GetDpiForWindow(hwnd_);
  const int size_big = GetSystemMetricsForDpi(SM_CXICON, dpi);
  const int size_small = GetSystemMetricsForDpi(SM_CXSMICON, dpi);
  art_icon_big_ = CreateIconFromResourceEx(art_bytes_.data(), DWORD(art_bytes_.size()), TRUE, 0x00030000, size_big,
                                           size_big, LR_DEFAULTCOLOR);
  art_icon_small_ = CreateIconFromResourceEx(art_bytes_.data(), DWORD(art_bytes_.size()), TRUE, 0x00030000,
                                             size_small, size_small, LR_DEFAULTCOLOR);
  if (art_icon_big_) {
    SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(art_icon_big_));
  }
  if (art_icon_small_) {
    SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(art_icon_small_));
  }
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void SetupWindow::UpdateSpace() {
  if (options_.settle) {
    options_.settle(choices_, checks_, checked_);
  }
  get_items_ = options_.missing && !choices_.discs.empty() && !choices_.discs[0].empty() && !(checked_.size() && checked_[0] && checks_.size() && !checks_[0].ok) ? options_.missing(choices_) : std::vector<GetItem>();
  needed_ = options_.space_needed ? options_.space_needed(choices_) : 0;
  free_ = FreeSpace(choices_.install_dir);
  if (!dir_by_hand_ && !options_.in_place && options_.installed_at.empty() && options_.other_dir && needed_ && free_ < needed_) {  // too little room there: the drive where the player's things lie, if that has more
    const fs::path other = options_.other_dir(choices_);
    if (!other.empty() && FreeSpace(other) >= needed_ && (!options_.check_dir || options_.check_dir(other).empty()) && [&] {
      Choices there = choices_;
      there.install_dir = other;
      return !options_.check_place || options_.check_place(there).empty();
    }()) {
      REXLOG_INFO("Setup: too little room in {}, so {}", rex::path_to_utf8(choices_.install_dir), rex::path_to_utf8(other));
      choices_.install_dir = other;
      free_ = FreeSpace(other);
    }
  }
  dir_error_ = options_.check_dir && !choices_.install_dir.empty() ? options_.check_dir(choices_.install_dir) : "";
  if (dir_error_.empty() && options_.check_place && !choices_.install_dir.empty()) {
    dir_error_ = options_.check_place(choices_);
  }
  together_ = options_.together ? options_.together(choices_) : "";
}

bool SetupWindow::CanInstall(bool after_getting) const {
  if (looking_ || !together_.empty()) {
    return false;
  }
  for (size_t i = 0; i < options_.discs.size(); ++i) {
    if (choices_.without[i]) {
      continue;
    }
    const bool given = !choices_.discs[i].empty();
    if (checks_[i].ok || (!given && options_.discs[i].optional)) {
      continue;
    }
    const GetItem* item = after_getting ? Item(i) : nullptr;
    if (!item || item->optional) {
      return false;
    }
  }
  return !choices_.install_dir.empty() && dir_error_.empty() && (!needed_ || free_ >= needed_);
}

void SetupWindow::PickDisc(size_t slot, bool folder_pick) {
  ComPtr<IFileOpenDialog> dialog;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
    return;
  }
  if (folder_pick) {
    FILEOPENDIALOGOPTIONS flags = 0;
    dialog->GetOptions(&flags);
    dialog->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
    dialog->SetTitle(Wide("Select the folder (" + options_.discs[slot].label + ")").c_str());
  } else {
    const std::wstring filter_name = Wide(options_.discs[slot].filter_name), filter = Wide(options_.discs[slot].filter);
    const COMDLG_FILTERSPEC filters[] = {{filter_name.c_str(), filter.c_str()}, {L"All files", L"*.*"}};
    dialog->SetFileTypes(2, filters);
    dialog->SetTitle(Wide("Select " + options_.discs[slot].label).c_str());
  }
  if (!choices_.discs[slot].empty()) {
    ComPtr<IShellItem> folder;
    if (SUCCEEDED(SHCreateItemFromParsingName(choices_.discs[slot].parent_path().c_str(), nullptr,
                                              IID_PPV_ARGS(&folder)))) {
      dialog->SetFolder(folder.Get());
    }
  }
  if (FAILED(dialog->Show(hwnd_))) {
    return;
  }
  ComPtr<IShellItem> item;
  PWSTR raw = nullptr;
  if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw))) {
    return;
  }
  choices_.discs[slot] = fs::path(raw);
  CoTaskMemFree(raw);
  CheckSlot(slot);
  if (options_.find_disc && checks_[slot].ok) {
    for (size_t i = 0; i < options_.discs.size(); ++i) {
      if (i != slot && choices_.discs[i].empty()) {
        choices_.discs[i] = options_.find_disc(i, choices_.discs[slot]);
        CheckSlot(i);
      }
    }
  }
  UpdateSpace();
  InvalidateRect(hwnd_, nullptr, FALSE);
}

bool SetupWindow::Pick(const char* title, bool folder, const std::string& filter_name, const std::string& filter,
                       const fs::path& start, fs::path* out) {
  ComPtr<IFileOpenDialog> dialog;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
    return false;
  }
  const std::wstring name_w = Wide(filter_name), filter_w = Wide(filter);
  FILEOPENDIALOGOPTIONS flags = 0;
  dialog->GetOptions(&flags);
  dialog->SetOptions(flags | FOS_FORCEFILESYSTEM | (folder ? FOS_PICKFOLDERS : 0));
  dialog->SetTitle(Wide(title).c_str());
  if (!folder) {
    const COMDLG_FILTERSPEC filters[] = {{name_w.c_str(), filter_w.c_str()}, {L"All files", L"*.*"}};
    dialog->SetFileTypes(2, filters);
  }
  ComPtr<IShellItem> item;
  if (!start.empty() && SUCCEEDED(SHCreateItemFromParsingName(start.c_str(), nullptr, IID_PPV_ARGS(&item)))) {
    dialog->SetFolder(item.Get());
  }
  PWSTR raw = nullptr;
  item.Reset();
  if (FAILED(dialog->Show(hwnd_)) || FAILED(dialog->GetResult(&item)) ||
      FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw))) {
    return false;
  }
  *out = raw;
  CoTaskMemFree(raw);
  return true;
}

void SetupWindow::PickLook(bool folder, int slot) {
  const DiscSlot* s = slot < 0 ? nullptr : &options_.discs[size_t(slot)];
  const fs::path& now = slot < 0 ? looked_in_ : choices_.discs[size_t(slot)].empty() ? looked_in_ : choices_.discs[size_t(slot)];
  fs::path picked;
  const std::string title = s ? "Select " + s->label : std::string("Select the folder with your files");
  if (Pick(title.c_str(), folder, s ? s->filter_name : options_.look_filter_name, s ? s->filter : options_.look_filter,
           now.parent_path(), &picked)) {
    StartLook(picked, slot);
  }
}

// "Change...": a folder or a file, asked with a small menu at the button where both can be right.
void SetupWindow::ChangeSlot(size_t slot) {
  const DiscSlot& s = options_.discs[slot];
  int what = s.folder_ok ? 1 : 2;
  if (s.folder_ok && s.file_ok) {
    POINT at{};
    for (const auto& h : hot_) {
      if (h.id == kChange + int(slot)) {
        at = {LONG(h.r.left * dpi_ / 96.0f), LONG(h.r.bottom * dpi_ / 96.0f)};
      }
    }
    ClientToScreen(hwnd_, &at);
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 1, L"Choose a folder...");
    AppendMenuW(menu, MF_STRING, 2, Wide("Choose a file: " + s.filter_name + "...").c_str());
    const auto& alike = alike_[slot];
    for (size_t k = 4; k < alike.size() && k < 20; ++k) {
      AppendMenuW(menu, MF_STRING, 10 + k, alike[k].c_str());
    }
    what = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_NONOTIFY, at.x, at.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
  }
  if (what >= 10) {
    OnClick(kOther + int(slot) * 20 + what - 10);
  } else if (what) {
    PickLook(what == 1, int(slot));
  }
}

// The player has dropped or chosen a folder with an installed version in it: that one is brought up to date then. True: nothing else is to be done.
bool SetupWindow::Installation(const fs::path& where, bool below) {
  const fs::path at = options_.installation && !options_.in_place ? options_.installation(where, below) : fs::path();
  if (at.empty()) {
    return false;
  }
  std::error_code ec;
  if (!options_.installed_at.empty() && fs::equivalent(at, options_.installed_at, ec)) {
    choices_.install_dir = options_.installed_at;
    dir_by_hand_ = false;
    UpdateSpace();
    InvalidateRect(hwnd_, nullptr, FALSE);
    return true;
  }
  REXLOG_INFO("Setup: an installed version is in {}", rex::path_to_utf8(at));
  choices_.install_dir = at;
  Close(Outcome::kOther);
  return true;
}

void SetupWindow::StartLook(const fs::path& where, int slot) {
  if (slot < 0 && !looking_ && Installation(where, true)) {
    return;
  }
  if (looking_ || page_ != Page::kChoose) {
    return;
  }
  if (look_thread_.joinable()) {
    look_thread_.join();
  }
  REXLOG_INFO("Setup: looking through {}{}", rex::path_to_utf8(where),
              slot < 0 ? "" : " for " + options_.discs[size_t(slot)].label);
  looking_ = true;
  look_slot_ = slot;
  look_at_ = where;
  look_note_.clear();
  look_context_.cancel = false;
  look_context_.count = 0;
  look_context_.Detail(rex::path_to_show(where));
  look_thread_ = std::thread([this, where, slot]() {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    look_answer_ = options_.look(where, slot, look_context_);
    CoUninitialize();
    PostMessageW(hwnd_, kMsgLooked, 0, 0);
  });
  SetTimer(hwnd_, kLookTimerId, 33, nullptr);
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void SetupWindow::StopLook() {
  look_context_.cancel = true;
}

// What the search brought. A line that is right stays when the new folder has nothing better: the game may
// lie in one folder and the update in another.
void SetupWindow::Looked() {
  if (look_thread_.joinable()) {
    look_thread_.join();
  }
  KillTimer(hwnd_, kLookTimerId);
  looking_ = false;
  if (UseSkin()) {  // the player's copy has been found, and it has brought pictures
    CreateFormats();
  }
  if (look_slot_ < 0) {
    looked_in_ = look_at_;
    shown_in_ = look_answer_.in;
  }
  get_error_.clear();
  look_note_ = look_answer_.note;
  std::string kept;
  for (size_t i = 0; i < options_.discs.size() && i < look_answer_.slots.size(); ++i) {
    const Answer& a = look_answer_.slots[i];
    REXLOG_INFO("Setup: {}: {} {}", options_.discs[i].label, a.check.message,
                rex::path_to_utf8(a.path.empty() ? a.seen : a.path));
    if (look_slot_ >= 0 && look_slot_ != int(i)) {
      continue;
    }
    if (look_slot_ < 0 && (a.path.empty() || a.outside) && checked_[i] && checks_[i].ok && !choices_.discs[i].empty()) {
      checks_[i] = options_.check_disc ? options_.check_disc(i, choices_.discs[i]) : checks_[i];  // still there?
      if (checks_[i].ok) {
        if (a.path.empty()) {
          kept += (kept.empty() ? "" : ", ") + options_.discs[i].label;
        }
        continue;
      }
    }
    choices_.discs[i] = a.path;
    checks_[i] = a.check;
    checked_[i] = true;
    seen_[i] = a.seen;
    alike_[i] = a.others;
    if (!a.others.empty()) {
      alike_[i].insert(alike_[i].begin(), a.path);
    }
  }
  if (!kept.empty()) {
    look_note_ += (look_note_.empty() ? "" : " ") + ("Not found in this folder, so it stays as it was: " + kept + ".");
  }
  if (!look_note_.empty()) {
    REXLOG_INFO("Setup: {}", look_note_);
  }
  TakeArt(look_answer_.art);
  UpdateSpace();
  InvalidateRect(hwnd_, nullptr, FALSE);
  if (!script_.empty()) {
    PostMessageW(hwnd_, kMsgScript, 0, 0);
  }
}

// Tests: the next commands of setup::test.script.
void SetupWindow::Script() {
  while (script_at_ < script_.size()) {
    const std::string line = script_[script_at_++];
    const size_t blank = line.find(' ');
    const std::string word = line.substr(0, blank), rest = blank == std::string::npos ? "" : line.substr(blank + 1);
    if (word == "look" || word == "begin") {
      StartLook(fs::u8path(rest), -1);
      if (outcome_ == Outcome::kOther) {
        return;  // the window comes again, for that installation
      }
      if (word == "look" && looking_) {
        return;  // Looked() goes on
      }
    } else if (word == "dir") {
      SetDir(fs::u8path(rest));
      if (outcome_ == Outcome::kOther) {
        return;
      }
    } else if (word == "slot") {
      const size_t cut = rest.find(' ');
      StartLook(fs::u8path(rest.substr(cut + 1)), atoi(rest.c_str()));
      if (looking_) {
        return;
      }
    } else if (word == "say") {
      for (size_t i = 0; i < choices_.discs.size(); ++i) {
        REXLOG_INFO("Setup: choice {}: {} {}", i, !checked_[i] ? "none" : checks_[i].ok ? "right" : "wrong",
                    rex::path_to_utf8(choices_.discs[i].lexically_normal().generic_wstring()));
        if (checked_[i] && checks_[i].ok && checks_[i].warn) {
          REXLOG_INFO("Setup: choice {}: warning: {}", i, checks_[i].message);
        }
        if (choices_.without[i] && !checks_[i].ok) {
          REXLOG_INFO("Setup: choice {}: goes on without it: {}", i, checks_[i].message);
        }
      }
      for (size_t i = 0; i < choices_.discs.size(); ++i) {
        if (!State(i).empty()) {
          REXLOG_INFO("Setup: line {}: {}: {} | {} | {}", i, options_.discs[i].label, State(i), checks_[i].message, checks_[i].ok ? std::string() : checks_[i].more);
        }
      }
      for (const auto& i : get_items_) {
        REXLOG_INFO("Setup: offered: {}, {}, {}{}", i.name, FormatBytes(i.bytes), i.from, !i.optional ? "" : choices_.get_optional ? ", optional, on" : ", optional, off");
      }
      if (!get_error_.empty()) {
        REXLOG_INFO("Setup: getting: {}", get_error_);
      }
      REXLOG_INFO("Setup: into {}: {}", rex::path_to_utf8(choices_.install_dir), SpaceLine());
      if (!options_.installed_at.empty()) {
        REXLOG_INFO("Setup: button {}: {}", Beside() ? options_.beside_label : options_.install_label, Beside() ? options_.beside_intro : options_.intro);
      }
      if (page_ == Page::kAsk) {
        REXLOG_INFO("Setup: asks: {}", AskText());
      }
      REXLOG_INFO("Setup: install is {}{}", CanInstall() && !CanInstall(false) ? "on, after a download" : CanInstall() ? "on" : "off", together_.empty() ? "" : ": " + together_);
    } else if (word == "drop") {
      const std::wstring w = fs::u8path(rest).make_preferred().wstring();
      HGLOBAL g = GlobalAlloc(GHND, sizeof(DROPFILES) + (w.size() + 2) * sizeof(wchar_t));
      auto* d = static_cast<DROPFILES*>(GlobalLock(g));
      d->pFiles = sizeof(DROPFILES);
      d->fWide = TRUE;
      memcpy(d + 1, w.c_str(), w.size() * sizeof(wchar_t));
      GlobalUnlock(g);
      SendMessageW(hwnd_, WM_DROPFILES, reinterpret_cast<WPARAM>(g), 0);
      if (looking_) {
        return;
      }
    } else if (word == "press") {
      int id = kNone, a = 0, b = 0;
      sscanf(rest.c_str(), "%*s %d %d", &a, &b);
      id = rest == "again" ? int(kLookAgain) : rest == "stop" ? int(kLookStop) : rest == "install" ? int(kPrimary)
           : rest == "cancel" ? int(kSecondary) : rest == "extra" ? int(kToggleExtra) : rest == "controls" ? int(kToggleControls)
           : rest.starts_with("other") ? kOther + a * 20 + b : rest == "get" ? int(kGet) : rest == "optional" ? int(kGetOptional)
           : rest == "options" ? int(kOptions) : rest == "yes" ? int(kPrimary) : rest == "back" ? int(kSecondary) : rest.starts_with("getone") ? kGetOne + a : rest.starts_with("link") ? kLink + a : int(kNone);
      ComPtr<IWICImagingFactory> wic;  // the page as it is now, so that everything lies where it is drawn
      ComPtr<IWICBitmap> probe;
      ComPtr<ID2D1RenderTarget> rt;
      CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&wic));
      wic->CreateBitmap(8, 8, GUID_WICPixelFormat32bppPBGRA, WICBitmapCacheOnLoad, &probe);
      d2d_->CreateWicBitmapRenderTarget(probe.Get(), D2D1::RenderTargetProperties(), &rt);
      Draw(rt.Get(), true);
      bool there = false;
      const auto hot = hot_;
      for (const auto& h : hot) {
        if (h.id == id) {
          there = h.enabled;
          const LPARAM at = MAKELPARAM(int((h.r.left + h.r.right) / 2 * dpi_ / 96), int((h.r.top + h.r.bottom) / 2 * dpi_ / 96));
          SendMessageW(hwnd_, WM_LBUTTONDOWN, MK_LBUTTON, at);
          SendMessageW(hwnd_, WM_LBUTTONUP, 0, at);
          break;
        }
      }
      REXLOG_INFO("Setup: script pressed {}{}", rest, there ? "" : ": it is not there or off");
      if (looking_ && rest == "again") {
        return;
      }
      if (looking_ && rest == "stop") {
        return;
      }
    } else if (word == "snap") {
      Snap(rest);
    } else if (word == "wait") {
      Sleep(DWORD(atoi(rest.c_str())));
    } else if (word == "end") {  // the search that was begun may end now
      if (looking_) {
        return;
      }
    } else if (word == "close") {
      Close(Outcome::kClosed);
      return;
    }
    if ((page_ != Page::kChoose && page_ != Page::kAsk) || !IsWindow(hwnd_)) {
      return;
    }
  }
}

void SetupWindow::PickFolder() {
  ComPtr<IFileOpenDialog> dialog;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
    return;
  }
  DWORD flags = 0;
  dialog->GetOptions(&flags);
  dialog->SetOptions(flags | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
  dialog->SetTitle(L"Install location");
  if (FAILED(dialog->Show(hwnd_))) {
    return;
  }
  ComPtr<IShellItem> item;
  PWSTR raw = nullptr;
  if (FAILED(dialog->GetResult(&item)) || FAILED(item->GetDisplayName(SIGDN_FILESYSPATH, &raw))) {
    return;
  }
  const fs::path picked(raw);
  CoTaskMemFree(raw);
  SetDir(picked);
}

void SetupWindow::SetDir(fs::path picked) {
  if (Installation(picked, false)) {
    return;
  }
  // A folder of its own for the game unless the picked one already is (empty or named so).
  std::error_code ec;
  const bool empty = fs::is_directory(picked, ec) && fs::directory_iterator(picked, ec) == fs::directory_iterator();
  // Its name is the one of the suggested folder: a game's title may hold a colon, a folder's name may not.
  const fs::path own = FolderName(options_);
  if (!empty && picked.filename() != own &&
      (options_.installed_at.empty() || !fs::equivalent(picked, options_.installed_at, ec))) {
    picked /= own;
  }
  choices_.install_dir = picked;
  dir_by_hand_ = true;
  UpdateSpace();
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void SetupWindow::SetPage(Page page) {
  page_ = page;
  hover_ = pressed_ = kNone;
  KillTimer(hwnd_, kTimerId);
  if (page == Page::kInstalling) {
    SetTimer(hwnd_, kTimerId, 50, nullptr);
  }
  InvalidateRect(hwnd_, nullptr, FALSE);
  switch (page) {
    case Page::kChoose:
      Snap("choose");
      break;
    case Page::kAsk:
      Snap("ask");
      break;
    case Page::kDone:
      Snap("done");
      break;
    case Page::kFailed:
      Snap("failed");
      break;
    case Page::kInstalling:
      break;
  }
}

void SetupWindow::StartInstall() {
  if (worker_.joinable()) {
    worker_.join();
  }
  cancel_ = false;
  past_.clear();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    steps_ = options_.make_steps ? options_.make_steps(choices_) : std::vector<Step>{};
    step_index_ = 0;
    step_fraction_ = 0;
    detail_.clear();
    error_.clear();
    finished_ = false;
    snapped_step_ = size_t(-1);
  }
  getting_ = false;
  SetPage(Page::kInstalling);
  worker_ = std::thread([this]() { InstallThread(); });
}

// "Get what is missing": the same page with its bar, and then back to the lines.
void SetupWindow::StartGet() {
  if ((page_ != Page::kChoose && page_ != Page::kAsk) || looking_ || get_items_.empty()) {
    return;
  }
  if (worker_.joinable()) {
    worker_.join();
  }
  cancel_ = false;
  past_.clear();
  get_error_.clear();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    steps_ = options_.get_steps(choices_);
    step_index_ = 0;
    step_fraction_ = 0;
    detail_.clear();
    error_.clear();
    finished_ = false;
    snapped_step_ = size_t(-1);
  }
  getting_ = true;
  SetPage(Page::kInstalling);
  worker_ = std::thread([this]() { InstallThread(); });
}

void SetupWindow::InstallThread() {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  std::string error;
  // The folder first: a place the player can't write to is said at once.
  std::error_code ec;
  if (!getting_) {
    fs::create_directories(choices_.install_dir, ec);
  }
  const fs::path probe = choices_.install_dir / ".setup_write_test";
  if (getting_) {  // its steps say themselves where they write
  } else if (FILE* f = _wfopen(probe.c_str(), L"wb")) {
    fclose(f);
    fs::remove(probe, ec);
  } else {
    error = fmt::format("Can't write to {}. Pick another install location (for example one in your user "
                        "folder).",
                        rex::path_to_utf8(choices_.install_dir));
  }
  const auto start = std::chrono::steady_clock::now();
  for (size_t i = 0; error.empty(); ++i) {
    Step* step = nullptr;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      if (i >= steps_.size()) {
        break;
      }
      step_index_ = i;
      step_fraction_ = 0;
      detail_.clear();
      step = &steps_[i];
    }
    const auto step_start = std::chrono::steady_clock::now();
    REXLOG_INFO("Setup: {}", step->label);
    error = step->run ? step->run(*this) : std::string();
    if (error.empty() && cancel_) {
      error = "Stopped.";
    }
    REXLOG_INFO("Setup: {} - {} ({:.1f} s)", step->label, error.empty() ? std::string("done") : error,
                std::chrono::duration<double>(std::chrono::steady_clock::now() - step_start).count());
  }
  REXLOG_INFO("Setup: {} after {:.1f} s", !error.empty() ? "stopped" : getting_ ? "everything is there" : "installed",
              std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count());
  {
    std::lock_guard<std::mutex> lock(mutex_);
    error_ = error;
    finished_ = true;
    step_index_ = steps_.size();
  }
  CoUninitialize();
  PostMessageW(hwnd_, kMsgFinished, 0, 0);
}

bool SetupWindow::ConfirmStop() {
  if (page_ != Page::kInstalling) {
    return true;
  }
  if (test_) {
    cancel_ = true;
    return true;
  }
  const int answer = MessageBoxW(hwnd_,
                                 L"Stop now? What was done so far stays, so it can go on "
                                 L"from there next time.",
                                 Wide(options_.window_title.empty() ? options_.game_name + " Setup"
                                                                    : options_.window_title)
                                     .c_str(),
                                 MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2);
  if (answer != IDYES) {
    return false;
  }
  cancel_ = true;
  return true;
}

void SetupWindow::Close(Outcome outcome) {
  outcome_ = outcome;
  DestroyWindow(hwnd_);
}

void SetupWindow::OnClick(int id) {
  if (id >= kBrowse && id < kBrowse + int(options_.discs.size())) {
    PickDisc(size_t(id - kBrowse));
    return;
  }
  if (id >= kBrowseFolder && id < kBrowseFolder + int(options_.discs.size())) {
    PickDisc(size_t(id - kBrowseFolder), true);
    return;
  }
  if (id >= kOther && id < kOther + int(options_.discs.size()) * 20) {
    const size_t slot = size_t(id - kOther) / 20, k = size_t(id - kOther) % 20;
    if (!looking_ && k < alike_[slot].size()) {
      choices_.discs[slot] = alike_[slot][k];
      CheckSlot(slot);
      UpdateSpace();
      InvalidateRect(hwnd_, nullptr, FALSE);
    }
    return;
  }
  if (id >= kLink && id < kLink + int(options_.get_links.size())) {
    const std::string& page = options_.get_links[size_t(id - kLink)].second;
    REXLOG_INFO("Setup: opens {}", page);
    if (!test_ && setup::test.script.empty()) {  // a test only says it
      ShellExecuteW(hwnd_, L"open", fs::u8path(page).wstring().c_str(), nullptr, nullptr, SW_SHOWNORMAL);
    }
    return;
  }
  if (id >= kChange && id < kChange + int(options_.discs.size())) {
    ChangeSlot(size_t(id - kChange));
    return;
  }
  if (id >= kGetOne && id < kGetOne + int(options_.discs.size())) {
    Ask(id - kGetOne);
    return;
  }
  if (options_.in_place && (id == kChangeDir || id == kToggleDesktop || id == kToggleStartMenu)) {
    return;
  }
  switch (id) {
    case kChangeDir:
      PickFolder();
      break;
    case kLookFolder:
      PickLook(true, -1);
      break;
    case kGet:
      then_install_ = false;
      choices_.get_only = -1;
      StartGet();
      break;
    case kGetOptional:
      choices_.get_optional = !choices_.get_optional;
      InvalidateRect(hwnd_, nullptr, FALSE);
      break;
    case kOptions:
      unfolded_ = true;
      InvalidateRect(hwnd_, nullptr, FALSE);
      break;
    case kLookStop:
      StopLook();
      break;
    case kLookAgain:
      if (!looked_in_.empty()) {
        StartLook(looked_in_, -1);
      }
      break;
    case kToggleExtra:
      choices_.extra = !choices_.extra;
      UpdateSpace();
      InvalidateRect(hwnd_, nullptr, FALSE);
      break;
    case kToggleControls:
      choices_.modern = !choices_.modern;
      InvalidateRect(hwnd_, nullptr, FALSE);
      break;
    case kToggleDesktop:
      choices_.desktop_shortcut = !choices_.desktop_shortcut;
      InvalidateRect(hwnd_, nullptr, FALSE);
      break;
    case kToggleStartMenu:
      choices_.start_menu_shortcut = !choices_.start_menu_shortcut;
      InvalidateRect(hwnd_, nullptr, FALSE);
      break;
    case kPrimary:
      if (page_ == Page::kChoose && CanInstall()) {
        if (CanInstall(false)) {
          StartInstall();
        } else {
          Ask(-1);
        }
      } else if (page_ == Page::kAsk) {
        then_install_ = ask_slot_ < 0;
        choices_.get_only = ask_slot_;
        StartGet();
      } else if (page_ == Page::kDone) {
        Close(Outcome::kPlay);
      } else if (page_ == Page::kFailed) {
        if (options_.run_at_once) {
          StartInstall();
        } else {
          SetPage(Page::kChoose);
        }
      }
      break;
    case kSecondary:
      if (page_ == Page::kInstalling) {
        ConfirmStop();  // the thread ends, then the failed page shows "stopped"
      } else if (page_ == Page::kAsk) {
        SetPage(Page::kChoose);
      } else {
        Close(Outcome::kClosed);
      }
      break;
    default:
      break;
  }
}

LRESULT CALLBACK SetupWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCCREATE) {
    auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
    SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
    static_cast<SetupWindow*>(cs->lpCreateParams)->hwnd_ = hwnd;
  }
  auto* self = reinterpret_cast<SetupWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
  if (!self) {
    return DefWindowProcW(hwnd, msg, wp, lp);
  }
  return self->Handle(msg, wp, lp);
}

LRESULT SetupWindow::Handle(UINT msg, WPARAM wp, LPARAM lp) {
  auto hit = [&](LPARAM l) {
    const float x = float(short(LOWORD(l))) * 96.0f / float(dpi_);
    const float y = float(short(HIWORD(l))) * 96.0f / float(dpi_);
    for (const auto& h : hot_) {
      if (h.enabled && x >= h.r.left && x < h.r.right && y >= h.r.top && y < h.r.bottom) {
        return h.id;
      }
    }
    return int(kNone);
  };
  switch (msg) {
    case WM_PAINT:
      Paint();
      return 0;
    case WM_ERASEBKGND:
      return 1;
    case WM_SIZE:
      if (target_) {
        target_->Resize(D2D1::SizeU(LOWORD(lp), HIWORD(lp)));
      }
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    case WM_DPICHANGED: {
      dpi_ = screen_dpi_ = HIWORD(wp);
      target_.Reset();
      brush_.Reset();
      const RECT* r = reinterpret_cast<const RECT*>(lp);
      SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
      FitWindow();
      return 0;
    }
    case WM_SETTINGCHANGE:
    case WM_THEMECHANGED:
      if (setup::test.theme.empty()) {
        if (skin_) {
          break;  // it has its own colours, light or dark
        }
        theme_ = MakeTheme(SystemDark(), options_.accent);
        BOOL dark = theme_.dark;
        DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
        InvalidateRect(hwnd_, nullptr, FALSE);
      }
      break;
    case WM_MOUSEMOVE: {
      const int h = hit(lp);
      if (h != hover_) {
        hover_ = h;
        InvalidateRect(hwnd_, nullptr, FALSE);
      }
      TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd_, 0};
      TrackMouseEvent(&tme);
      SetCursor(LoadCursorW(nullptr, MAKEINTRESOURCEW(h != kNone ? 32649 /* IDC_HAND */ : 32512 /* IDC_ARROW */)));
      return 0;
    }
    case WM_MOUSELEAVE:
      hover_ = pressed_ = kNone;
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    case WM_SETCURSOR:
      if (LOWORD(lp) == HTCLIENT) {
        return TRUE;  // set in WM_MOUSEMOVE
      }
      break;
    case WM_LBUTTONDOWN:
      pressed_ = hit(lp);
      SetCapture(hwnd_);
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    case WM_LBUTTONUP: {
      ReleaseCapture();
      const int id = hit(lp);
      const int was = pressed_;
      pressed_ = kNone;
      InvalidateRect(hwnd_, nullptr, FALSE);
      if (id != kNone && id == was) {
        OnClick(id);
      }
      return 0;
    }
    case WM_KEYDOWN:
      if (wp == VK_RETURN) {
        OnClick(page_ == Page::kInstalling ? int(kNone) : int(kPrimary));
        return 0;
      }
      if (wp == VK_ESCAPE) {
        OnClick(kSecondary);
        return 0;
      }
      break;
    case WM_DROPFILES: {
      HDROP drop = reinterpret_cast<HDROP>(wp);
      const UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
      std::wstring name(DragQueryFileW(drop, 0, nullptr, 0) + 1, L'\0');
      DragQueryFileW(drop, 0, name.data(), UINT(name.size()));
      name.resize(wcslen(name.c_str()));
      DragFinish(drop);
      const fs::path p(name);
      StartLook(n > 1 ? p.parent_path() : p, -1);  // several at once lie beside each other
      return 0;
    }
    case kMsgLooked:
      Looked();
      return 0;
    case kMsgScript:
      Script();
      return 0;
    case WM_TIMER: {
      InvalidateRect(hwnd_, nullptr, FALSE);
      if (wp == kLookTimerId) {
        return 0;
      }
      size_t index;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        index = step_index_;
      }
      if (index != snapped_step_ && index < steps_.size()) {
        snapped_step_ = index;
        Snap(fmt::format("installing_{}", index + 1));
      }
      if (setup::test.snap_at) {  // a window that is not shown is never painted, so it is worked out here
        std::lock_guard<std::mutex> lock(mutex_);
        double total = 0, done = 0;
        for (size_t i = 0; i < steps_.size(); ++i) {
          total += steps_[i].weight;
          done += i < step_index_ ? steps_[i].weight : i == step_index_ ? steps_[i].weight * step_fraction_ : 0;
        }
        fraction_ = total > 0 ? done / total : 0;
        TimeLeft(fraction_);  // so that the picture can say how long it still takes
      }
      if (setup::test.snap_at && fraction_ * 100 >= setup::test.snap_at) {
        setup::test.snap_at = 0;
        Snap("progress");
      }
      return 0;
    }
    case kMsgFinished: {
      if (worker_.joinable()) {
        worker_.join();
      }
      std::string error;
      {
        std::lock_guard<std::mutex> lock(mutex_);
        error = error_;
      }
      if (getting_) {
        getting_ = false;
        get_error_ = error;
        if (error.empty() && options_.got) {
          options_.got(choices_);
          for (size_t i = 0; i < options_.discs.size(); ++i) {
            seen_[i].clear();
            alike_[i].clear();
            CheckSlot(i);
          }
        }
        choices_.get_only = -1;
        UpdateSpace();
        const bool on = then_install_ && error.empty();
        then_install_ = false;
        if (on && CanInstall(false)) {  // the yes was for both
          StartInstall();
          return 0;
        }
        SetPage(Page::kChoose);
        if (!script_.empty()) {
          PostMessageW(hwnd_, kMsgScript, 0, 0);
        }
        return 0;
      }
      if (error.empty() && options_.play_when_done) {
        Close(Outcome::kPlay);  // straight on, no Done page
        return 0;
      }
      SetPage(error.empty() ? Page::kDone : Page::kFailed);
      if (test_) {
        Close(error.empty() && setup::test.play ? Outcome::kPlay : Outcome::kClosed);
      } else if (error.empty()) {
        SetForegroundWindow(hwnd_);
        FlashWindow(hwnd_, TRUE);
      }
      return 0;
    }
    case WM_CLOSE:
      if (page_ == Page::kInstalling) {
        if (ConfirmStop()) {
          if (worker_.joinable()) {
            worker_.join();
          }
          Close(Outcome::kClosed);
        }
        return 0;
      }
      Close(Outcome::kClosed);
      return 0;
    case WM_DESTROY:
      KillTimer(hwnd_, kTimerId);
      PostQuitMessage(0);
      return 0;
    default:
      break;
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}

Outcome SetupWindow::Run(Choices* chosen) {
  const std::string theme = setup::test.theme;
  theme_ = MakeTheme(theme == "dark" ? true : theme == "light" ? false : SystemDark(), options_.accent);
  choices_ = options_.preset;
  choices_.discs.resize(options_.discs.size());
  checks_.assign(options_.discs.size(), DiscCheck{});
  checked_.assign(options_.discs.size(), false);
  choices_.without.resize(options_.discs.size(), false);
  alike_.assign(options_.discs.size(), {});
  seen_.assign(options_.discs.size(), {});
  if (options_.in_place) {
    choices_.desktop_shortcut = false;
    choices_.start_menu_shortcut = false;
  }
  if (choices_.install_dir.empty()) {
    choices_.install_dir = options_.default_install_dir.empty()
                               ? DefaultDir(options_.game_name)
                               : options_.default_install_dir;
  }
  // Tests: "disc1|disc2|folder". "-": on without this one.
  const std::string test = setup::test.choices;
  test_ = !test.empty();
  if (test_) {
    size_t at = 0;
    std::vector<std::string> parts;
    while (true) {
      const size_t bar = test.find('|', at);
      parts.push_back(test.substr(at, bar == std::string::npos ? std::string::npos : bar - at));
      if (bar == std::string::npos) {
        break;
      }
      at = bar + 1;
    }
    const bool with_dir = parts.size() > 1;  // the last one is always the folder
    for (size_t i = 0; i < options_.discs.size() && i + with_dir < parts.size(); ++i) {
      if (parts[i] == "-") {
        choices_.discs[i].clear();
        choices_.without[i] = true;
      } else if (parts[i] != "=") {  // "=": what is chosen anyway
        choices_.discs[i] = fs::u8path(parts[i]);
      }
    }
    if (with_dir && !parts.back().empty() && !options_.in_place) {
      choices_.install_dir = fs::u8path(parts.back());
      dir_by_hand_ = true;
    }
  }
  for (size_t i = 0; i < options_.discs.size(); ++i) {
    CheckSlot(i);
  }
  UpdateSpace();

  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf())) ||
      FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                 reinterpret_cast<IUnknown**>(dwrite_.GetAddressOf())))) {
    return Outcome::kUnavailable;
  }
  UseSkin();
  CreateFormats();

  const HINSTANCE instance = GetModuleHandleW(nullptr);
  WNDCLASSEXW wc{};
  wc.cbSize = sizeof(wc);
  wc.style = CS_HREDRAW | CS_VREDRAW;
  wc.lpfnWndProc = WndProc;
  wc.hInstance = instance;
  wc.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512) /* IDC_ARROW */);
  wc.lpszClassName = L"GamePortSetup";
  wc.hIcon = LoadIconW(instance, MAKEINTRESOURCEW(1));
  RegisterClassExW(&wc);

  // Centred on the screen with the mouse, sized for its DPI.
  POINT cursor{};
  GetCursorPos(&cursor);
  HMONITOR monitor = MonitorFromPoint(cursor, MONITOR_DEFAULTTOPRIMARY);
  MONITORINFO mi{sizeof(mi)};
  GetMonitorInfoW(monitor, &mi);
  UINT mdpi_x = 96, mdpi_y = 96;
  using GetDpiForMonitorFn = HRESULT(WINAPI*)(HMONITOR, int, UINT*, UINT*);
  if (HMODULE shcore = LoadLibraryW(L"shcore.dll")) {
    if (auto fn = reinterpret_cast<GetDpiForMonitorFn>(GetProcAddress(shcore, "GetDpiForMonitor"))) {
      fn(monitor, 0, &mdpi_x, &mdpi_y);
    }
  }
  dpi_ = setup::test.screen_dpi ? UINT(setup::test.screen_dpi) : mdpi_x;
  content_h_ = 560.0f;  // a first height: the window is resized to its contents when drawn
  const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  RECT r{0, 0, LONG(kWidth * dpi_ / 96.0f), LONG(content_h_ * dpi_ / 96.0f)};
  AdjustWindowRectExForDpi(&r, style, FALSE, 0, dpi_);
  const int w = r.right - r.left, h = r.bottom - r.top;
  const int x = mi.rcWork.left + ((mi.rcWork.right - mi.rcWork.left) - w) / 2;
  const int y = mi.rcWork.top + ((mi.rcWork.bottom - mi.rcWork.top) - h) / 2;
  const std::wstring title =
      Wide(options_.window_title.empty() ? options_.game_name + " Setup" : options_.window_title);
  hwnd_ = CreateWindowExW(test_ ? WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE : 0, wc.lpszClassName, title.c_str(), style, test_ ? -20000 : x, y, w, h, nullptr, nullptr, instance, this);
  if (!hwnd_) {
    return Outcome::kUnavailable;
  }
  screen_dpi_ = dpi_ = setup::test.screen_dpi ? UINT(setup::test.screen_dpi) : GetDpiForWindow(hwnd_);
  if (art_bytes_.empty()) {
    art_bytes_ = options_.art;
  }
  ApplyArt();
  BOOL dark = theme_.dark;
  DwmSetWindowAttribute(hwnd_, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
  const COLORREF caption = RGB(BYTE(theme_.bg.r * 255), BYTE(theme_.bg.g * 255), BYTE(theme_.bg.b * 255));
  DwmSetWindowAttribute(hwnd_, 35 /* DWMWA_CAPTION_COLOR */, &caption, sizeof(caption));
  if (!test_) {  // a test's window is never shown, not even beside the screen: the pictures (Snap) are drawn without it
    ShowWindow(hwnd_, SW_SHOW);
    UpdateWindow(hwnd_);
    SetForegroundWindow(hwnd_);
  }
  if (options_.look && !test_) {
    DragAcceptFiles(hwnd_, TRUE);
  }
  if (options_.run_at_once) {
    StartInstall();
  } else {
    const fs::path first = options_.look ? options_.look_first : fs::path();
    if (first.empty() || !test_) {
      SetPage(Page::kChoose);
    }
    if (!setup::test.script.empty()) {
      const std::string& all = setup::test.script;
      for (size_t a = 0; a <= all.size();) {
        const size_t b = std::min(all.find(';', a), all.size()), x = all.find_first_not_of(' ', a);
        if (x < b) {
          script_.push_back(all.substr(x, all.find_last_not_of(' ', b - 1) - x + 1));
        }
        a = b + 1;
      }
    }
    if (!first.empty()) {
      StartLook(first, -1);
    }
    if (!first.empty() && test_) {
      // The page is seen, and Install pressed, when the search has ended: see Looked().
      if (script_.empty()) {
        script_ = {"snap choose"};
        script_.push_back(setup::test.stay_on_choices ? "close" : "press install");
        script_.push_back("close");
      }
    } else if (!script_.empty()) {
      if (first.empty()) {
        PostMessageW(hwnd_, kMsgScript, 0, 0);
      }
    } else if (test_ && setup::test.stay_on_choices) {
      Close(Outcome::kClosed);
    } else if (test_) {
      if (CanInstall()) {
        StartInstall();
      } else {
        REXLOG_WARN("Setup: test choices can't be installed");
        Close(Outcome::kClosed);
      }
    }
  }

  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0) {
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
  if (look_thread_.joinable()) {
    look_context_.cancel = true;
    look_thread_.join();
  }
  if (worker_.joinable()) {
    cancel_ = true;
    worker_.join();
  }
  target_.Reset();
  brush_.Reset();
  if (art_icon_big_) {
    DestroyIcon(art_icon_big_);
  }
  if (art_icon_small_) {
    DestroyIcon(art_icon_small_);
  }
  UnregisterClassW(wc.lpszClassName, instance);
  if (chosen) {
    *chosen = choices_;
  }
  return outcome_;
}

}  // namespace

Outcome Run(const Options& options, Choices* chosen) {
  const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  const DPI_AWARENESS_CONTEXT previous = SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
  Outcome outcome;
  {
    SetupWindow window(options);
    outcome = window.Run(chosen);
  }
  if (previous) {
    SetThreadDpiAwarenessContext(previous);
  }
  if (SUCCEEDED(init)) {
    CoUninitialize();
  }
  return outcome;
}


}  // namespace rex::ui::setup

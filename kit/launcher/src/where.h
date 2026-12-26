// Where an installation keeps its data, and the name under which its game runs. The game (app.cpp) and the Configuration program (config/config.cpp) must mean the same folder and the same name:
// whoever holds the mutex of this name may write settings.ini, nobody else.
#pragma once
#include <cwctype>
#include <filesystem>
#include <format>
#include <string>
namespace tmx::ui {
// Where an installation in this folder keeps everything that was made: recompdata, the name that RecompLauncher uses too (player standard 9.5); "data" where an earlier version has made one
inline std::filesystem::path data_in(const std::filesystem::path& home) { std::error_code e; return std::filesystem::exists(home / "data/user/setup.ini", e) ? home / "data" : home / "recompdata"; }
// said: --data or RecompLauncher's variable, an absolute path, else empty. A folder that has "user" beside the program and nothing of the above is one of an older layout or of a test version
inline std::filesystem::path data_of(const std::filesystem::path& home, const std::filesystem::path& said) { std::error_code e; if (!said.empty()) return said; const std::filesystem::path d = data_in(home); return std::filesystem::is_directory(home / "user", e) && !std::filesystem::exists(d, e) ? home : d; }
// The same folder has the same name whichever way it was reached (short names, links, another drive letter). TMX_USER: tests may run beside each other
inline std::wstring installation_name(const std::filesystem::path& data) {
    std::error_code e; std::filesystem::path p = std::filesystem::weakly_canonical(data, e); if (e) p = data; const wchar_t* u = _wgetenv(L"TMX_USER"); const std::wstring n = p.wstring() + L"|" + (u ? u : L""); uint64_t h = 5381; for (wchar_t c : n) h = h * 33 + std::towlower(c == L'/' ? L'\\' : c); return std::format(L"{:016x}", h);
}
inline const std::wstring kGameLock = L"TMX.PCPort.";        // and the name behind it
}

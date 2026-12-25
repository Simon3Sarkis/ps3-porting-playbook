// Where an installation keeps its data, and the name under which its game runs. The game (app.cpp) and the Configuration program (config/config.cpp) must mean the same folder and the same name:
// whoever holds the mutex of this name may write settings.ini, nobody else.
#pragma once
#include <cwctype>
#include <filesystem>
#include <format>
#include <string>
namespace tmx::ui {
// said: --data or RecompLauncher's variable, an absolute path, else empty. An older version of the port had everything beside the program
inline std::filesystem::path data_of(const std::filesystem::path& home, const std::filesystem::path& said) { std::error_code e; return !said.empty() ? said : std::filesystem::exists(home / "exe/v106", e) || std::filesystem::exists(home / "user/launcher.ini", e) ? home : home / "data"; }
// The same folder has the same name whichever way it was reached (short names, links, another drive letter). TMX_USER: tests may run beside each other
inline std::wstring installation_name(const std::filesystem::path& data) {
    std::error_code e; std::filesystem::path p = std::filesystem::weakly_canonical(data, e); if (e) p = data; const wchar_t* u = _wgetenv(L"TMX_USER"); const std::wstring n = p.wstring() + L"|" + (u ? u : L""); uint64_t h = 5381; for (wchar_t c : n) h = h * 33 + std::towlower(c == L'/' ? L'\\' : c); return std::format(L"{:016x}", h);
}
inline const std::wstring kGameLock = L"TwistedMetal.PCPort.";        // and the name behind it
}

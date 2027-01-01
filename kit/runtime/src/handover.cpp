// From one program of the game to another. On the console sys_game_process_exitspawn ends a program for good; the next one begins in empty memory and finds a block of data from the old one at the top of its first stack.
// Here it is the same, with processes: a game of several programs has a small process that plays nothing (supervise). It starts the program that is wanted as a child, waits for its end, and if the child
// has handed over, starts the next one. So nothing of the old program can be left anywhere: no thread, no lock, no memory. The small process stays from the first moment to the last; Steam and everybody who waits for the game knows only it.
//   TMX_HANDOVER = the file for the block (its presence makes a process a child), TMX_ROUND = the number of the child, TMX_STARTED = the time at which the first one began, for the times of the log and of tests
//   TMX_CURTAIN = two events and, for the second child on, the curtain's window
// The curtain: each program has a window of its own, and between the old one and the new one the desktop would show for a second or two. So the small process lays a window with the last picture exactly over the old one before that goes,
// and takes it away when the new window, which appears behind it, has drawn its first pictures. For the player it is one window that stands still for a moment.
#include "game_file.h"
#include "handover.h"
#include "curtain.h"
#include "rt.h"
#pragma comment(lib, "gdi32")
namespace tmx::rt { namespace gpu { std::string window_where(); HWND window(); bool window_asked(); } }
#ifndef _WIN32
#include "../linux/handover.inl"
#else
namespace tmx::rt {
static const u32 MARK = 0x4F584D54;                                   // "TMXO", then { number of the program, bytes of the block }, the block
static std::wstring wide(const std::string& s) { std::wstring w(MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0), 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), w.data(), (int)w.size()); return w; }
static const char* child() { const char* f = getenv("TMX_HANDOVER"); return f && *f ? f : nullptr; }
static bool read(const std::string& file, u32& next, std::vector<u8>& block) {
    FILE* f = _wfopen(wide(file).c_str(), L"rb"); if (!f) return false; u32 h[3]{}; bool ok = fread(h, 4, 3, f) == 3 && h[0] == MARK && h[1] < game_file().programs.size() && h[2] < 1u << 20; if (ok) { next = h[1]; block.resize(h[2]); ok = fread(block.data(), 1, h[2], f) == h[2]; } fclose(f); return ok;
}
namespace {
constexpr UINT_PTR kGone = 1, kLate = 2;      // the curtain's timers: the new one stands in front of it, nothing came
struct { HWND window; HBITMAP picture; int width, height; bool full, away, closed; HANDLE ask, done; } curtain;
void draw_back() { if (curtain.window) DestroyWindow(curtain.window); if (curtain.picture) DeleteObject(curtain.picture); curtain.window = nullptr; curtain.picture = nullptr; }
LRESULT CALLBACK curtain_events(HWND h, UINT m, WPARAM a, LPARAM b) {
    switch (m) {
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: { PAINTSTRUCT p; RECT r; HDC d = BeginPaint(h, &p); GetClientRect(h, &r); FillRect(d, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); if (curtain.picture) { HDC f = CreateCompatibleDC(d); HGDIOBJ was = SelectObject(f, curtain.picture); BitBlt(d, 0, 0, curtain.width, curtain.height, f, 0, 0, SRCCOPY); SelectObject(f, was); DeleteDC(f); } EndPaint(h, &p); return 0; }
    case WM_SETCURSOR: if (LOWORD(b) == HTCLIENT && curtain.full) { SetCursor(nullptr); return TRUE; } break;
    case WM_CLOSE: curtain.closed = true; return 0;                   // the game's own window hears it as soon as it is there
    case kCurtainNew: if (curtain.closed) { curtain.closed = false; PostMessageW((HWND)a, WM_CLOSE, 0, 0); } if (GetForegroundWindow() == h) SetForegroundWindow((HWND)a); SetTimer(h, kGone, 120, nullptr); return 0;      // only who is in front may bring another one there: this process, as long as the player has not gone to another window
    case WM_TIMER: KillTimer(h, a); draw_back(); return 0;
    }
    return DefWindowProcW(h, m, a, b);
}
void lay_over(HWND old) {
    draw_back(); curtain.closed = false; curtain.away = IsWindow(old) && IsIconic(old); RECT r, c; if (!IsWindow(old) || !IsWindowVisible(old) || IsIconic(old) || !GetWindowRect(old, &r) || !GetClientRect(old, &c)) return; SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); GetWindowRect(old, &r); GetClientRect(old, &c); HINSTANCE me = GetModuleHandleW(nullptr);
    static const ATOM kind = [&] { WNDCLASSW k{}; k.lpfnWndProc = curtain_events; k.hInstance = me; k.lpszClassName = L"tmx curtain"; k.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW); return RegisterClassW(&k); }(); if (!kind) return;
    wchar_t title[256] = L""; GetWindowTextW(old, title, 256); const DWORD style = (DWORD)GetWindowLongW(old, GWL_STYLE) & ~(DWORD)(WS_VISIBLE | WS_MAXIMIZE | WS_MINIMIZE); curtain.full = (style & WS_CAPTION) != WS_CAPTION; curtain.width = c.right; curtain.height = c.bottom;
    if (HDC s = GetDC(nullptr)) { HDC d = CreateCompatibleDC(s); curtain.picture = CreateCompatibleBitmap(s, c.right, c.bottom); if (d && curtain.picture) { HGDIOBJ was = SelectObject(d, curtain.picture); if (!PrintWindow(old, d, PW_CLIENTONLY | 2 /* PW_RENDERFULLCONTENT */)) FillRect(d, &c, (HBRUSH)GetStockObject(BLACK_BRUSH)); SelectObject(d, was); } if (d) DeleteDC(d); ReleaseDC(nullptr, s); }
    HWND h = curtain.window = CreateWindowExW(0, L"tmx curtain", title, style, r.left, r.top, r.right - r.left, r.bottom - r.top, nullptr, nullptr, me, nullptr); if (!h) return draw_back(); window_calm(h); const bool front = GetForegroundWindow() == old;
    SetWindowPos(h, front ? HWND_TOP : old, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW | (front ? 0 : SWP_NOACTIVATE)); if (front) SetForegroundWindow(h); UpdateWindow(h); SetTimer(h, kLate, 20000, nullptr);
}
void curtain_wish() {                                                 // in the program that goes: the curtain is there before its window is not
    unsigned long long ask = 0, done = 0; const char* e = getenv("TMX_CURTAIN"); if (!e || sscanf(e, "%llu,%llu", &ask, &done) != 2) return; AllowSetForegroundWindow(ASFW_ANY); if (SetEvent((HANDLE)ask)) WaitForSingleObject((HANDLE)done, 1500);
}
HWND old_window(const std::string& file) { char at[120]; unsigned long long h = 0; if (FILE* w = _wfopen(wide(file + ".window").c_str(), L"rb")) { at[fread(at, 1, sizeof at - 1, w)] = 0; fclose(w); if (const char* x = strchr(at, ';')) sscanf(x + 1, "%llu", &h); } return (HWND)h; }
void wait_for(HANDLE process, const std::string& file) {              // until its end; the curtain lives meanwhile
    HANDLE on[2] = { process, curtain.ask }; const DWORD n = curtain.ask ? 2 : 1; for (;;) {
        const DWORD x = MsgWaitForMultipleObjects(n, on, FALSE, INFINITE, QS_ALLINPUT); if (x == WAIT_OBJECT_0 || x == WAIT_FAILED) break; if (n == 2 && x == WAIT_OBJECT_0 + 1) { lay_over(old_window(file)); SetEvent(curtain.done); }
        MSG g; while (PeekMessageW(&g, nullptr, 0, 0, PM_REMOVE)) { TranslateMessage(&g); DispatchMessageW(&g); }
    }
    WaitForSingleObject(process, INFINITE);
}
}
std::vector<u8> handed_over() { u32 n; std::vector<u8> b; const char* f = child(); if (char last[8]; f && GetEnvironmentVariableA("TMX_LAST_USED", last, sizeof last)) log("the program before this one was played with the %s", *last == 'k' ? "keyboard and mouse" : "controller"); if (!f || !read(f, n, b)) b.clear(); if (f) DeleteFileW(wide(f).c_str()); return b; }
void hand_over(const std::string& path, const void* data, u32 size) {
    const auto& all = game_file().programs; u32 n = 0; while (n < all.size() && all[n].start != path) n++; if (n == all.size()) stop("the game wants to start %s, which is none of its programs in game.txt", path.c_str());
    const char* file = child(); if (!file) finish(0, "the game handed over to another program, and nobody is there to start it"); FILE* f = _wfopen(wide(file).c_str(), L"wb"); const u32 h[3] = { MARK, n, size }; bool ok = f && fwrite(h, 4, 3, f) == 3 && fwrite(data, 1, size, f) == size; if (f) ok &= !fclose(f); if (!ok) stop("the next program of the game cannot be started: %s cannot be written", file);
    if (gpu::window_asked()) finish(0, "the window was closed while the game changed to another program");
    if (FILE* w = _wfopen(wide(std::string(file) + ".window").c_str(), L"wb")) { const std::string at = gpu::window_where(); fwrite(at.data(), 1, at.size(), w); fprintf(w, ";%llu", (unsigned long long)gpu::window()); fclose(w); }      // the next program's window comes to the same place
    if (char last[8]; GetEnvironmentVariableA("TMX_LAST_USED", last, sizeof last)) if (FILE* w = _wfopen(wide(std::string(file) + ".last").c_str(), L"wb")) { fputs(last, w); fclose(w); }      // keys or pad (input.cpp): the next program shows the right signs from its first card on, before anything is pressed
    if (const char* x = getenv("TMX_EXTRAS_NOW")) if (FILE* w = _wfopen(wide(std::string(file) + ".extras").c_str(), L"wb")) { fputs(x, w); fclose(w); }      // tricks.cpp: all programs of one start have the same answer
    curtain_wish();
    log("the game goes on with its program %s, %u bytes are handed over", all[n].name.c_str(), size); finish(HANDED_OVER, "the game goes on with another program");
}
// The words of the small process go on to everything that its children start, and a program that finds them without being such a child would play without anybody who starts the next program: it ends for good at the first change. So a child looks whether the process that the file is named after
// has really started it. If not, the words are taken away and it begins as everybody does. TMX_SMALL_ONE, the number of a process that has done so: its own children believe the words in any case, so that this can never go round in a circle
static bool watched() {
    const char* f = child(); if (!f) return false; const char* n = strrchr(f, '/'); if (n) n = strstr(n, "handover-"); const unsigned long by = n ? strtoul(n + 9, nullptr, 10) : 0, before = getenv("TMX_SMALL_ONE") ? strtoul(getenv("TMX_SMALL_ONE"), nullptr, 10) : 0; if (!by || by == before) return true;
    struct { LONG_PTR status; void* block; ULONG_PTR more[2], me, parent; } i{}; using Ask = LONG(NTAPI*)(HANDLE, int, void*, ULONG, ULONG*); HMODULE dll = GetModuleHandleW(L"ntdll.dll"); const Ask ask = dll ? (Ask)GetProcAddress(dll, "NtQueryInformationProcess") : nullptr; if (!ask || ask(GetCurrentProcess(), 0, &i, sizeof i, nullptr) || i.parent == by) return true;
    const char* r = getenv("TMX_ROUND"); if (r && atoi(r) > 1) for (const char* x : { "TMX_PROGRAM", "TMX_WINDOW_AT", "TMX_LAST_USED" }) _putenv_s(x, ""); for (const char* x : { "TMX_HANDOVER", "TMX_ROUND", "TMX_STARTED", "TMX_CURTAIN" }) _putenv_s(x, ""); _putenv_s("TMX_SMALL_ONE", std::to_string(GetCurrentProcessId()).c_str()); return false;
}
int supervise(const std::string& folder) {
    if (game_file().programs.size() < 2 || watched()) return -1; wchar_t exe[1024]; if (!GetModuleFileNameW(nullptr, exe, 1024)) return -1;
    char full[1024]; if (!GetFullPathNameA(folder.c_str(), sizeof full, full, nullptr)) return -1; std::string file = std::string(full) + "/handover-" + std::to_string(GetCurrentProcessId()) + ".bin"; for (char& c : file) if (c == '\\') c = '/'; for (size_t i = file.find('/', 3); i != file.npos; i = file.find('/', i + 1)) CreateDirectoryW(wide(file.substr(0, i)).c_str(), nullptr); DeleteFileW(wide(file).c_str());
    HANDLE job = CreateJobObjectW(nullptr, nullptr); JOBOBJECT_EXTENDED_LIMIT_INFORMATION limit{}; limit.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK; if (job) SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limit, sizeof limit);      // who ends this process ends the game; what the game itself starts (a web page) lives on
    SetEnvironmentVariableW(L"TMX_HANDOVER", wide(file).c_str()); SetEnvironmentVariableW(L"TMX_STARTED", std::to_wstring(micros()).c_str());
    SECURITY_ATTRIBUTES heir{ sizeof heir, nullptr, TRUE }; curtain.ask = CreateEventW(&heir, FALSE, FALSE, nullptr); curtain.done = CreateEventW(&heir, FALSE, FALSE, nullptr);
    for (u32 round = 1;; round++) {
        if (curtain.ask && curtain.done) { char e[100]; ResetEvent(curtain.done); snprintf(e, sizeof e, "%llu,%llu,%llu,%d", (unsigned long long)curtain.ask, (unsigned long long)curtain.done, (unsigned long long)curtain.window, curtain.away); SetEnvironmentVariableA("TMX_CURTAIN", e); }
        SetEnvironmentVariableW(L"TMX_ROUND", std::to_wstring(round).c_str()); std::wstring line = GetCommandLineW(); STARTUPINFOW s{}; GetStartupInfoW(&s); s.lpReserved = nullptr; s.lpReserved2 = nullptr; s.cbReserved2 = 0; s.lpTitle = nullptr; s.dwFlags &= ~(DWORD)(STARTF_TITLEISAPPID | STARTF_TITLEISLINKNAME); PROCESS_INFORMATION p{};      // how this one was started, but for what belongs to it alone. With the title goes the name for the taskbar that this process has given itself: a child that got it that way and then sets its own ends with a damaged heap (Windows 11, 26 December 2026)
       
        if (!CreateProcessW(exe, line.data(), nullptr, nullptr, TRUE, CREATE_SUSPENDED, nullptr, nullptr, &s, &p)) { if (round > 1) return 1; SetEnvironmentVariableW(L"TMX_HANDOVER", nullptr); return -1; }      // then this process plays itself, until the first change
        if (job) AssignProcessToJobObject(job, p.hProcess); AllowSetForegroundWindow(p.dwProcessId); ResumeThread(p.hThread); CloseHandle(p.hThread); DWORD code = 1; wait_for(p.hProcess, file); GetExitCodeProcess(p.hProcess, &code); CloseHandle(p.hProcess); u32 next = 0; std::vector<u8> block;
        if (code != HANDED_OVER || !read(file, next, block)) { draw_back(); DeleteFileW(wide(file).c_str()); return code == HANDED_OVER ? 1 : (int)(code & 0x7FFFFFFF); } SetEnvironmentVariableW(L"TMX_PROGRAM", wide(game_file().programs[next].name).c_str()); { char last[8]{}; const std::wstring f = wide(file + ".last"); if (FILE* w = _wfopen(f.c_str(), L"rb")) { last[fread(last, 1, sizeof last - 1, w)] = 0; fclose(w); DeleteFileW(f.c_str()); } SetEnvironmentVariableA("TMX_LAST_USED", *last ? last : nullptr); }
        { char x[8]{}; const std::wstring f = wide(file + ".extras"); if (FILE* w = _wfopen(f.c_str(), L"rb")) { x[fread(x, 1, sizeof x - 1, w)] = 0; fclose(w); DeleteFileW(f.c_str()); } SetEnvironmentVariableA("TMX_EXTRAS_NOW", *x ? x : nullptr); }
        if (FILE* w = _wfopen(wide(file + ".window").c_str(), L"rb")) { char at[120]; at[fread(at, 1, sizeof at - 1, w)] = 0; fclose(w); if (char* x = strchr(at, ';')) *x = 0; if (*at) SetEnvironmentVariableA("TMX_WINDOW_AT", at); } DeleteFileW(wide(file + ".window").c_str());
    }
}
}
#endif

"""Makes the changes in the runtime that the launcher needs:  python launcher/connect.py RUNTIME_FOLDER [split] [overlay]     (RUNTIME_FOLDER holds src and include; all parts when none is named)
Every place must be there exactly once, else nothing is written and the place is named. A part that is there already is left alone.
  split     the game's translated code may come from tmx_code.dll (-DTMX_SPLIT); without -DTMX_SPLIT nothing changes for the developer's own build, but launcher/code/parts.cpp has to be compiled with the runtime. TMX_DISC and TMX_UPDATE name the player's folders
  overlay   the menu over the game (F1) and the performance overlay (F2); needs player.cpp and window.h, and launcher/overlay/connect.cpp with launcher/src/pc_settings.cpp in the build
  program   setup and game are one program (launcher/src/app.cpp): the window can be there before the renderer, somebody is told when the program ends or cannot go on, and with
            -DTMX_ONE_PROGRAM main() has another name. Without that nothing changes for the developer's own build
  closing   once the player has closed the window it is hidden, no further pipeline is begun (also not for a draw), and the program ends when nothing of it is inside the graphics driver any more; the step that makes
            the shaders can be asked to stop (TMX_SHADER_STOP: name of an event). Needs pipes.cpp and prepare.cpp"""
import re, sys
from pathlib import Path
R = Path(sys.argv[1]); want = sys.argv[2:] or ['split', 'overlay', 'program', 'closing']; new = {}
def text(f): p = R / f; return new.setdefault(p, p.read_text(encoding='utf-8'))
def swap(f, a, b, n=1):
    t = text(f); assert t.count(a) == n, f'{f}: {t.count(a)} times instead of {n}: {a[:120]}'; new[R / f] = t.replace(a, b)
if 'split' in want:                                                   # each file by itself: one may have been replaced since
    if 'TMX_MODULE' not in text('include/tmx/ppu.h'):
        swap('include/tmx/ppu.h', 'inline u32 g_line[0x10000];', '\n#ifdef TMX_MODULE\nextern u32* g_line;                                                   // in tmx_code.dll: the runtime\'s\n#else\ninline u32 g_line[0x10000];\n#endif\n')
    if 'TMX_SPLIT' not in text('include/tmx/spu.h'):
        swap('include/tmx/spu.h', 'extern const SpuProgram* const kSpuList[]; extern const u32 kSpuProgramCount;', '\n#ifdef TMX_SPLIT\nextern const SpuProgram* const* kSpuList; extern u32 kSpuProgramCount;       // filled when tmx_code.dll has been loaded\n#else\nextern const SpuProgram* const kSpuList[]; extern const u32 kSpuProgramCount;\n#endif\n')
    if 'code/parts.h' not in text('src/main.cpp'):
        swap('src/main.cpp', '#include "rt.h"\n', '#include "../../launcher/code/parts.h"\n#include "rt.h"\n'); swap('src/main.cpp', 'struct CodeEntry { u32 at; Fn* f; }; struct ImportEntry { const char* library; u32 nid, slot; };\n', '')
        swap('src/main.cpp', 'extern const CodeEntry kCode[]; extern const u32 kCodeCount, kText, kTextEnd, kEntry; extern const ImportEntry kImports[]; extern const u32 kImportCount;\n', 'void code_table_changed();\n' + ''.join(f'#define {a} part(0).{b}\n' for a, b in (('kCode', 'code'), ('kCodeCount', 'count'), ('kText', 'text'), ('kTextEnd', 'end'), ('kEntry', 'entry'), ('kImports', 'imports'), ('kImportCount', 'import_count'))))
        swap('src/main.cpp', 'if (kCode[i].f) g_code[(kCode[i].at - kText) / 4] = kCode[i].f;', 'if (kCode[i].f) g_code[(kCode[i].at - kText) / 4] = kCode[i].f; code_table_changed();')
        swap('src/main.cpp', '    clock_init();', '    clock_init(); if (const char* d = getenv("TMX_DISC"); d && *d) paths.disc = d; if (const char* d = getenv("TMX_UPDATE"); d && *d) paths.update = d;')      # before everything that reads the player's files, also before prepare_shaders
    if 'code/parts.h' not in text('src/modules.cpp'):
        t = text('src/modules.cpp'); a = t.index('namespace tmx {'); b = t.index('MODULE(libsre) MODULE(libspurs_jq)'); b = t.index('}', b) + 1; t = t[:a] + t[b:]; assert t.count('#include "rt.h"\n') == 1; t = t.replace('#include "rt.h"\n', '#include "../../launcher/code/parts.h"\n#include "rt.h"\n')
        a = t.index('#define M(name, base)'); b = t.index('};', a) + 2; t = t[:a] + 'static Module module(const char* name, u32 base, const Part& p) { return { name, p.code, p.count, p.text, p.end, p.imports, p.import_count, base, 0, {}, {}, 0 }; }\nstatic Module modules[] = { module("libsre", 1000, part(1)), module("libspurs_jq", 1100, part(2)) };' + t[b:]; new[R / 'src/modules.cpp'] = t
if 'overlay' in want:
    if '(*shown)' not in text('src/window.h'):
        m = re.search(r'    bool \(\*may_close\)\(\);[^\n]*\n', text('src/window.h')); assert m, 'src/window.h: may_close is not there'; new[R / 'src/window.h'] = text('src/window.h').replace(m[0], m[0] + '    void (*shown)() = nullptr;                                               // the graphics thread, after every new picture of the game (not when the last one is shown again)\n')
    if 'window_hooks.shown' not in text('src/surfaces.cpp'):
        swap('src/surfaces.cpp', 'if (Surface* x = screen(s, r)) present(x, r); }', 'if (Surface* x = screen(s, r)) { present(x, r); if (window_hooks.shown) window_hooks.shown(); } }')
    if '(*held)' not in text('src/window.h'):                         # the game stands still while the menu is open: the reader of the graphics commands waits at a finished picture and only shows it again; the sound fades out
        m = re.search(r'    void \(\*shown\)\(\)[^\n]*\n', text('src/window.h')); assert m, 'src/window.h: shown is not there'; new[R / 'src/window.h'] = text('src/window.h').replace(m[0], m[0] + '    bool (*held)() = nullptr;                                                // true: the game is to stand still behind the menu\n')
    if 'window_hooks.held' not in text('src/surfaces.cpp'):
        swap('src/surfaces.cpp', 'if (surface && present_time() - presented >= 30) {', 'if (surface && present_time() - presented >= (window_hooks.held && window_hooks.held() ? 6 : 30)) {')
    if 'window_hooks.held' not in text('src/gcm.cpp'):
        swap('src/gcm.cpp', 'capture_flip(x); flip(x); close_when_asked(); break;', 'capture_flip(x); while (gpu::window_hooks.held && gpu::window_hooks.held()) { close_when_asked(); Sleep(2); } flip(x); close_when_asked(); break;')
        swap('src/gcm.cpp', 'LIB(cellGcmGetFlipStatus) { return flip_status; }', 'LIB(cellGcmGetFlipStatus) { while (gpu::window_hooks.held && gpu::window_hooks.held()) Sleep(2); return flip_status; }   // held here too: the game asks 250000 times (688398) and then believes that the chip hangs')
        if '#include "window.h"' not in text('src/gcm.cpp'): swap('src/gcm.cpp', '#include "rt.h"\n', '#include "rt.h"\n#include "window.h"\n')
    if 'sound_quiet' not in text('src/audio.cpp'):
        swap('src/audio.cpp', 'static void play(Com<IMMDeviceEnumerator>& all, Watch& watch) {', 'std::atomic<bool> sound_quiet; static float loud = 1;                  // the menu over the game is open: fades out within 20 ms, and in again\nstatic void play(Com<IMMDeviceEnumerator>& all, Watch& watch) {')
        swap('src/audio.cpp', 'for (u32 i = 0; i < want; i++, in += SOUND_CHANNELS) for (u32 c = 0; c < n; c++) { float x = 0;', 'for (u32 i = 0; i < want; i++, in += SOUND_CHANNELS, loud = std::clamp(loud + (sound_quiet ? -1.0f : 1.0f) / 960, 0.0f, 1.0f)) for (u32 c = 0; c < n; c++) { float x = 0;')
        swap('src/audio.cpp', '*out++ = std::clamp(x, -1.0f, 1.0f); }', '*out++ = std::clamp(x * loud, -1.0f, 1.0f); }')
    if 'overlay_start' not in text('src/main.cpp'):
        swap('src/main.cpp', 'void player_start(bool window);', 'void player_start(bool window); void overlay_start(bool window);')
        swap('src/main.cpp', 'player_start(on("TMX_WINDOW", true) && !on("TMX_NULL_GPU", false));', 'player_start(on("TMX_WINDOW", true) && !on("TMX_NULL_GPU", false)); overlay_start(on("TMX_WINDOW", true) && !on("TMX_NULL_GPU", false));')
    if (R / 'src/settings.cpp').exists() and '"overlay"' not in text('src/settings.cpp'):
        m = re.search(r'    \{ "sound", "on", "TMX_SOUND"', text('src/settings.cpp')); assert m, 'src/settings.cpp: the row of [sound] on is not there'
        new[R / 'src/settings.cpp'] = text('src/settings.cpp')[:m.start()] + '    { "picture", "overlay", "TMX_OVERLAY", "off", "numbers in a corner, F2 changes them: off, basic, advanced", 3, 0, 0 },\n' + text('src/settings.cpp')[m.start():]
if 'program' in want:
    if 'window_open' not in text('src/window.h'):
        swap('src/window.h', 'bool window_is_full();\n', 'bool window_is_full();\n// The window may be there before the renderer: window_open makes it, device_start takes it over. Until the first picture (window_drawn) window_paint paints it, on the window\'s thread. window_asked: the player wants it closed\nbool window_open(bool full, u32 width, u32 height); bool window_drawn(); bool window_asked(); extern void (*window_paint)(HWND, HDC, int width, int height);\n')
    if 'window_open' not in text('src/surfaces.cpp'):
        swap('src/surfaces.cpp', 'std::atomic<bool> full; RECT before; } win;', 'std::atomic<bool> full; RECT before; std::atomic<bool> drawn; bool first_full; u32 first_width, first_height; } win;')
        swap('src/surfaces.cpp', 'bool window_is_full() { return win.full; }', 'bool window_is_full() { return win.full; } bool window_drawn() { return win.drawn; } bool window_asked() { return win.closed; } void (*window_paint)(HWND, HDC, int, int);')
        swap('src/surfaces.cpp', 'case WM_PAINT: ValidateRect(h, nullptr); return 0;', 'case WM_PAINT: if (window_paint && !win.drawn) { PAINTSTRUCT p; RECT r; HDC d = BeginPaint(h, &p); GetClientRect(h, &r); window_paint(h, d, r.right, r.bottom); EndPaint(h, &p); return 0; } ValidateRect(h, nullptr); return 0;')
        swap('src/surfaces.cpp', 'u32 width = device.settings.window_width, height = device.settings.window_height; if (const char* x = getenv("TMX_WINDOW_SIZE"))', 'u32 width = win.first_width, height = win.first_height; if (const char* x = getenv("TMX_WINDOW_SIZE"))')
        swap('src/surfaces.cpp', 'if (device.settings.fullscreen) toggle_full(h);', 'if (win.first_full) toggle_full(h);')
        swap('src/surfaces.cpp', 'bool device_start(const Settings& settings) {', 'bool window_open(bool full, u32 width, u32 height) { if (win.thread) return win.handle != nullptr; win.first_full = full; win.first_width = width; win.first_height = height; win.ready = CreateEventW(nullptr, TRUE, FALSE, nullptr); win.closed = win.drawn = false; win.thread = CreateThread(nullptr, 0, window_thread, nullptr, 0, nullptr); WaitForSingleObject(win.ready, INFINITE); return win.handle != nullptr; }\nbool device_start(const Settings& settings) {')
        swap('src/surfaces.cpp', 'win.ready = CreateEventW(nullptr, TRUE, FALSE, nullptr); win.closed = false; win.thread = CreateThread(nullptr, 0, window_thread, nullptr, 0, nullptr); WaitForSingleObject(win.ready, INFINITE); if (!win.handle) {', 'if (!window_open(settings.fullscreen, settings.window_width, settings.window_height)) {')
        swap('src/surfaces.cpp', 'if (a == VK_SUCCESS) statistics.presents++; else if (a == VK_SUBOPTIMAL_KHR) {', 'if (a == VK_SUCCESS || a == VK_SUBOPTIMAL_KHR) win.drawn = true; if (a == VK_SUCCESS) statistics.presents++; else if (a == VK_SUBOPTIMAL_KHR) {')
    if 'program_ends' not in text('src/core.cpp'):
        swap('src/core.cpp', 'void finish(int code, const char* why) { log("== %s", why); pads_quiet();', 'void (*program_ends)(int code); bool (*program_stopped)(const char* why);      // launcher/overlay/program.h: Calls\nvoid finish(int code, const char* why) { log("== %s", why); pads_quiet(); if (program_ends) program_ends(code);')
        swap('src/core.cpp', 'if (tell_player) {', 'if (tell_player && !(program_stopped && program_stopped(b))) {')
    if 'static Module modules[] = {' in text('src/modules.cpp'):        # not before main(): tmx_code.dll may have to be made first, and its place is told in a variable
        t = text('src/modules.cpp'); m = re.search(r'static Module modules\[\] = (\{.*?\});\n', t); assert m, 'src/modules.cpp: the list of modules looks different'; rest = t[m.end():]; k = len(re.findall(r'\bmodules\b(?=\)|\[i\])', rest)); assert k == len(re.findall(r'\bmodules\b', rest)) >= 5, 'src/modules.cpp: modules is used in another way'
        new[R / 'src/modules.cpp'] = t[:m.start()] + f'static auto& modules() {{ static Module m[] = {m[1]}; return m; }}\n' + re.sub(r'\bmodules\b(?=\)|\[i\])', 'modules()', rest)
    if 'TMX_ONE_PROGRAM' not in text('src/main.cpp'):
        swap('src/main.cpp', 'int main(int argc, char** argv) {', '#ifdef TMX_ONE_PROGRAM\n#define main tmx_game_main                                            // launcher/src/app.cpp starts it\n#endif\nint main(int argc, char** argv) {')
    if (R / 'src/input_devices.cpp').exists() and 'TMX_CONTROLLERS' not in text('src/input_devices.cpp'):
        swap('src/input_devices.cpp', 'std::wstring f(p, n); f += L"gamecontrollerdb.txt";', 'std::wstring f(p, n); f += L"gamecontrollerdb.txt"; if (const wchar_t* x = _wgetenv(L"TMX_CONTROLLERS")) f = x;')
if 'closing' in want:
    if 'pipes_halt' not in text('src/pipes.h'):
        swap('src/pipes.h', 'void pipes_flip(); ', 'void pipes_halt();                                                    // any thread, at once: nothing new is begun from now on, the program is about to end. What is being made is finished, a draw whose pipeline is not there is left out. pipes_stop waits for the threads\nvoid pipes_flip(); ')
    if 'pipes_halt' not in text('src/pipes.cpp'):
        swap('src/pipes.cpp', 'std::atomic<bool> ending, saving;', 'std::atomic<bool> ending, saving, halted;')
        swap('src/pipes.cpp', 'VkShaderModule v = module(p.vs->module), f = module(p.fs->module); VkPipeline x = v && f ? make_pipeline(', 'VkShaderModule v = ending ? VK_NULL_HANDLE : module(p.vs->module), f = ending ? VK_NULL_HANDLE : module(p.fs->module); const bool enough = ending; VkPipeline x = v && f && !enough ? make_pipeline(')      # each of the three takes long
        swap('src/pipes.cpp', 'p.exact = x ? Pipe::THERE : Pipe::IMPOSSIBLE;', 'p.exact = x ? Pipe::THERE : enough ? Pipe::NOTHING : Pipe::IMPOSSIBLE;')
        swap('src/pipes.cpp', '    if (VkShaderModule x = module(m)) { g.made = make_pipeline(', '    if (ending) return VK_NULL_HANDLE; if (VkShaderModule x = module(m)) { if (!ending) g.made = make_pipeline(')
        swap('src/pipes.cpp', 'if (p->now || p->exact == Pipe::IMPOSSIBLE) return p; Ticks', 'if (p->now || p->exact == Pipe::IMPOSSIBLE || ending) return p; Ticks')
        swap('src/pipes.cpp', 'made_by_draws(); began = Clock::now(); ending = filled = false;', 'made_by_draws(); began = Clock::now(); filled = false; ending = false; if (halted) ending = true;')      # closed before it began
        swap('src/pipes.cpp', 'work_there.wait(l, [] { return filled && jobs.empty() && !busy; });', 'work_there.wait(l, [] { return ending || (filled && jobs.empty() && !busy); });')
        swap('src/pipes.cpp', 'static void finish() {\n', 'void pipes_halt() { halted = true; SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS); { std::lock_guard l(work_lock); ending = true; } work_there.notify_all(); }      // the threads here have a low priority: on a busy PC the last pipelines would take seconds\nstatic void finish() {\n')
        swap('src/pipes.cpp', 'save_now(); drop(); clears = VK_NULL_HANDLE; }\n', 'save_now(); drop(); clears = VK_NULL_HANDLE; halted = false; }\n')
    if 'TMX_SHADER_STOP' not in text('src/prepare.cpp'):
        swap('src/prepare.cpp', 'SetConsoleCtrlHandler(stop_it, TRUE);', 'SetConsoleCtrlHandler(stop_it, TRUE); if (const char* n = getenv("TMX_SHADER_STOP")) if (HANDLE e = OpenEventA(SYNCHRONIZE, FALSE, n)) CloseHandle(CreateThread(nullptr, 0, [](void* e) -> DWORD { WaitForSingleObject(e, INFINITE); SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS); stopped = true; return 0; }, e, 0, nullptr));')
        swap('src/prepare.cpp', '//   tmx [EBOOT.elf] --check_shaders=true', '//     TMX_SHADER_STOP=NAME: ends with 2 as soon as the event of this name is set; what is being made is finished and written first\n//   tmx [EBOOT.elf] --check_shaders=true')
    if 'window_closes' not in text('src/window.h'):
        swap('src/window.h', 'extern void (*window_paint)(HWND, HDC, int width, int height);', 'extern void (*window_paint)(HWND, HDC, int width, int height);\nextern void (*window_closes)();                                       // once closing was asked and the window is hidden, on its thread: gcm.cpp stops the preparation of the shaders')
    if 'window_closes' not in text('src/surfaces.cpp'):
        swap('src/surfaces.cpp', 'case WM_CLOSE: win.closed = true; return 0;', 'case WM_CLOSE: win.closed = true; SetPropW(h, L"tmx.closing", (HANDLE)1); ShowWindow(h, SW_HIDE); if (window_closes) window_closes(); return 0;')      # the property: launcher/src/app.cpp, alone
        swap('src/surfaces.cpp', 'WindowHooks window_hooks{};\n', 'WindowHooks window_hooks{}; void (*window_closes)();\n')
    if 'card_quiet' not in text('src/core.cpp'):
        swap('src/core.cpp', 'void finish(int code, const char* why) { log("== %s", why); pads_quiet();', 'void (*card_quiet)();                                                 // gcm.cpp: comes back when nothing of this program is inside the graphics driver any more\nvoid finish(int code, const char* why) {                              // the first one ends the program, whoever comes later waits for that; the first one again: something failed on the way\n    static std::atomic<DWORD> first; DWORD me = GetCurrentThreadId(), none = 0; if (!first.compare_exchange_strong(none, me)) { if (none == me) TerminateProcess(GetCurrentProcess(), (UINT)code); for (;;) Sleep(1000); }\n    log("== %s", why); pads_quiet(); if (card_quiet && !code) card_quiet();')
    if 'window_asked' not in text('src/core.cpp'):
        swap('src/core.cpp', 'void stop(const char* format, ...) {\n', 'namespace gpu { bool window_asked(); } bool saves_running();\nvoid stop(const char* format, ...) {\n')
        swap('src/core.cpp', 'if (tell_player && !(program_stopped && program_stopped(b))) {', 'if (gpu::window_asked()) { for (int i = 0; i < 40 && saves_running(); i++) Sleep(100); finish(0, "the game failed while it was ending"); }      // closed while it loads, the game takes down what its other threads still use, and reads from address 0. Nobody has to be told: the player has left\n    if (!(program_stopped && program_stopped(b)) && tell_player) {')      # the program is asked first and always: it may have to be told before the renderer is there, which sets tell_player
    for f, a in (('src/threads.cpp', 'static DWORD WINAPI thread_main(void* p) {'), ('src/spu_threads.cpp', 'static DWORD WINAPI spu_main(void* p) {')):
        if 'SetThreadStackGuarantee' not in text(f): swap(f, a, a + ' ULONG keep = 1 << 16; SetThreadStackGuarantee(&keep);      // so that a stack that is used up can still be told (main.cpp: crash)\n   ')
    if 'program_stopped(' not in text('src/main.cpp'):
        swap('src/main.cpp', 'printf("host stack overflow\\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 4);', 'if (program_stopped) { program_stopped("a thread of the port needed more stack than it has"); if (program_ends) program_ends(4); } printf("host stack overflow\\n"); fflush(stdout); TerminateProcess(GetCurrentProcess(), 4);')      # another thread does the telling
        swap('src/main.cpp', 'static LONG CALLBACK crash(EXCEPTION_POINTERS* e) {', 'namespace tmx::rt { extern void (*program_ends)(int code); extern bool (*program_stopped)(const char* why); }\nstatic LONG CALLBACK crash(EXCEPTION_POINTERS* e) {')
    if 'card_unused' not in text('src/gcm.cpp'):
        swap('src/gcm.cpp', 'static void close_when_asked() { if (drawing && gpu::window_closed()) { gpu::chip_stop(); gpu::device_stop(); finish(0, "the window was closed"); } }\n',
            """// The end. Whoever is inside the graphics driver when a program ends can leave it hanging there, so the thread "graphics" gives everything back first. WM_QUIT for the caller: it is the window's thread, and device_stop is waiting for it, the card is done with
namespace gpu { void pipes_halt(); } bool saves_running(); extern void (*card_quiet)();
enum { UNUSED, USED, GIVEN_BACK, NEVER }; static std::atomic<int> card{ UNUSED }; static std::atomic<bool> over; static DWORD card_thread;      // over: another thread ends the program
bool card_unused() { int x = UNUSED; return card.compare_exchange_strong(x, NEVER) || x == NEVER; }      // true: and it stays so
static void quiet() { if (card_unused() || card == GIVEN_BACK || GetCurrentThreadId() == card_thread) return; over = true; gpu::pipes_halt(); MSG quit; for (int i = 0; i < 500 && card != GIVEN_BACK; i++) { if (PeekMessageW(&quit, nullptr, WM_QUIT, WM_QUIT, PM_NOREMOVE | PM_QS_POSTMESSAGE)) return; Sleep(10); } if (card != GIVEN_BACK) log("the graphics card is still busy after 5 seconds"); }
static void close_when_asked() {                                      // before the first picture there is nothing the game would have to end
    if (!drawing || !(over || gpu::window_closed() || (gpu::window_asked() && !gpu::window_drawn() && !saves_running()))) return; bool others = over; gpu::pipes_halt(); gpu::chip_stop(); gpu::device_stop(); drawing = false; card = GIVEN_BACK; if (others) for (;;) Sleep(1000); finish(0, "the window was closed");
}
""")
        swap('src/gcm.cpp', '    gpu::chip_start(chip, s); drawing = gpu::device.device != nullptr;', '    card_thread = GetCurrentThreadId(); card_quiet = quiet; gpu::window_closes = gpu::pipes_halt; if (gpu::window_asked()) gpu::pipes_halt(); { int x = UNUSED; if (!card.compare_exchange_strong(x, USED)) for (;;) Sleep(1000); } gpu::chip_start(chip, s); drawing = gpu::device.device != nullptr;')
for p, t in new.items(): 
    if p.read_text(encoding='utf-8') != t: p.write_text(t, encoding='utf-8', newline='\n'); print('changed', p)

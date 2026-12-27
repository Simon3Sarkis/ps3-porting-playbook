// By hand, not in run.py: it sends key 0xE8, which no keyboard has, to Windows (6,000 presses and releases, half a minute) and counts what the loop of input_devices.cpp loses. clang-cl -std:c++20 -O2 lost_keys.cpp user32.lib winmm.lib
#include <windows.h>
#include <cstdio>
#include <atomic>
static int down, up; static bool cure; static std::atomic<bool> end{ false };
static void raw(const RAWINPUT& r) { if (r.header.dwType == RIM_TYPEKEYBOARD && r.data.keyboard.VKey == 0xE8) (r.data.keyboard.Flags & RI_KEY_BREAK ? up : down)++; }
static LRESULT CALLBACK window(HWND w, UINT m, WPARAM a, LPARAM b) { if (m == WM_INPUT && cure) { alignas(8) BYTE x[1024]; UINT n = sizeof x; if (GetRawInputData((HRAWINPUT)b, RID_INPUT, x, &n, sizeof(RAWINPUTHEADER)) != (UINT)-1) raw(*(RAWINPUT*)x); } return DefWindowProcW(w, m, a, b); }
static void read() { alignas(8) static BYTE b[16384]; for (;;) { UINT size = sizeof b, n = GetRawInputBuffer((RAWINPUT*)b, &size, sizeof(RAWINPUTHEADER)); if (!n || n == (UINT)-1) break; auto* r = (RAWINPUT*)b; for (UINT i = 0; i < n; i++, r = (RAWINPUT*)(((ULONG_PTR)r + r->header.dwSize + 7) & ~(ULONG_PTR)7)) raw(*r); } }
int main() {
    WNDCLASSW c{}; c.lpfnWndProc = window; c.hInstance = GetModuleHandleW(nullptr); c.lpszClassName = L"rawkey_test"; RegisterClassW(&c); HWND w = CreateWindowExW(0, c.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, c.hInstance, nullptr); RAWINPUTDEVICE d{ 1, 6, RIDEV_INPUTSINK, w }; if (!RegisterRawInputDevices(&d, 1, sizeof d)) return 1; timeBeginPeriod(1);
    for (int v = 0; v < 2; v++) { cure = v; down = up = 0; end = false; const int N = 3000; HANDLE t = CreateThread(nullptr, 0, [](void* n) -> DWORD { for (int i = 0; i < (int)(INT_PTR)n; i++) { INPUT k{}; k.type = INPUT_KEYBOARD; k.ki.wVk = 0xE8; SendInput(1, &k, sizeof k); Sleep(1); k.ki.dwFlags = KEYEVENTF_KEYUP; SendInput(1, &k, sizeof k); Sleep(1); } end = true; return 0; }, (void*)(INT_PTR)N, 0, nullptr);
        for (int rest = 0; rest < 50; rest += end) { read(); MSG m; while (PeekMessageW(&m, w, 0, 0, PM_REMOVE)) DispatchMessageW(&m); Sleep(4); } WaitForSingleObject(t, INFINITE); printf("%s: %d sent, presses that came %d, releases %d: lost %d and %d\n", v ? "cured" : "as it is", N, down, up, N - down, N - up); }
}

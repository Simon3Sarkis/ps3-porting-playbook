"""desk.py: RPCS3 on a desktop that nobody sees, photographed window by window. python desk.py OUT STEP ...   (an own portable copy in t/rp; no internet: proxies lead nowhere)"""
import ctypes as C, os, subprocess, sys, time
from ctypes import wintypes as T
from pathlib import Path
from PIL import Image
U = C.WinDLL('user32', use_last_error=True); G = C.WinDLL('gdi32'); K = C.WinDLL('kernel32', use_last_error=True); U.CreateDesktopW.restype = C.c_void_p; U.CreateDesktopW.argtypes = [C.c_wchar_p, C.c_void_p, C.c_void_p, T.DWORD, T.DWORD, C.c_void_p]; U.SetThreadDesktop.argtypes = [C.c_void_p]
for f in ('GetWindowDC',): getattr(U, f).restype = C.c_void_p; getattr(U, f).argtypes = [T.HWND]
for f in ('CreateCompatibleDC', 'CreateCompatibleBitmap', 'SelectObject'): getattr(G, f).restype = C.c_void_p
G.CreateCompatibleDC.argtypes = [C.c_void_p]; G.CreateCompatibleBitmap.argtypes = [C.c_void_p, C.c_int, C.c_int]; G.SelectObject.argtypes = [C.c_void_p, C.c_void_p]; G.GetDIBits.argtypes = [C.c_void_p, C.c_void_p, T.UINT, T.UINT, C.c_void_p, C.c_void_p, T.UINT]; U.PrintWindow.argtypes = [T.HWND, C.c_void_p, T.UINT]; U.PostMessageW.argtypes = U.SendMessageW.argtypes = [T.HWND, T.UINT, C.c_size_t, C.c_ssize_t]
U.SetProcessDpiAwarenessContext(C.c_void_p(-4))
NAME = f'pics_{os.getpid()}'; DESK = U.CreateDesktopW(NAME, None, None, 0, 0x10000000, None); assert U.SetThreadDesktop(DESK), C.get_last_error()
ENUM = C.WINFUNCTYPE(C.c_int, T.HWND, T.LPARAM)
def windows(pid=None):
    v = []
    def one(h, _):
        p = T.DWORD(); U.GetWindowThreadProcessId(h, C.byref(p)); t = C.create_unicode_buffer(300); U.GetWindowTextW(h, t, 300); r = T.RECT(); U.GetWindowRect(h, C.byref(r)); c = C.create_unicode_buffer(100); U.GetClassNameW(h, c, 100)
        if U.IsWindowVisible(h) and (pid is None or p.value == pid): v.append((h, t.value, (r.left, r.top, r.right, r.bottom), c.value))
        return 1
    U.EnumDesktopWindows(C.c_void_p(DESK), ENUM(one), 0); return v
def shot(h, flags=2):
    r = T.RECT(); U.GetWindowRect(h, C.byref(r)); w, z = r.right - r.left, r.bottom - r.top; d = U.GetWindowDC(h); m = G.CreateCompatibleDC(d); b = G.CreateCompatibleBitmap(d, w, z); old = G.SelectObject(m, b); U.PrintWindow(h, m, flags)
    head = (C.c_uint32 * 10)(40, w, C.c_uint32(-z).value, 1 | 32 << 16, 0, 0, 0, 0, 0, 0); data = C.create_string_buffer(w * z * 4); G.GetDIBits(m, b, 0, z, data, head, 0); return Image.frombuffer('RGB', (w, z), data, 'raw', 'BGRX', 0, 1).copy()
def key(h, vk, up=True): U.PostMessageW(h, 0x100, vk, 1); up and U.PostMessageW(h, 0x101, vk, 0xC0000001 - (1 << 32))
def click(h, x, y, right=False):
    at = y << 16 | x; a, b = (0x204, 0x205) if right else (0x201, 0x202); U.PostMessageW(h, 0x200, 0, at); time.sleep(.1); U.PostMessageW(h, a, 2 if right else 1, at); time.sleep(.1); U.PostMessageW(h, b, 0, at)
class STARTUP(C.Structure): _fields_ = [('cb', T.DWORD), ('r', C.c_wchar_p), ('desk', C.c_wchar_p), ('title', C.c_wchar_p), ('x', T.DWORD * 7), ('flags', T.DWORD), ('show', T.WORD), ('cb2', T.WORD), ('r2', C.c_void_p), ('h', C.c_void_p * 3)]
class INFO(C.Structure): _fields_ = [('p', C.c_void_p), ('t', C.c_void_p), ('pid', T.DWORD), ('tid', T.DWORD)]
def start(line, cwd, env):
    s = STARTUP(); s.cb = C.sizeof(s); s.desk = NAME; i = INFO(); e = C.create_unicode_buffer('\0'.join(f'{k}={v}' for k, v in sorted(env.items(), key=lambda x: x[0].upper())) + '\0\0'); l = C.create_unicode_buffer(line)
    assert K.CreateProcessW(None, l, None, None, False, 0x400 | 0x4000, C.cast(e, C.c_void_p), str(cwd), C.byref(s), C.byref(i)), C.get_last_error(); return i
def stop(i): K.TerminateProcess(C.c_void_p(i.p), 0)

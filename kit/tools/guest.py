"""guest.py: reads the memory of the console inside a running port. Only reads. Windows: ReadProcessMemory; Linux (Steam Deck): /proc/PID/mem, only for a parent of the game.
g = Guest(pid); g.u32(a) g.f32(a) g.floats(a, n) g.words(a, n) g.read(a, n)"""
import os, struct, sys
SPACE = 0x100010000                                                    # what the port reserves for the console's memory
class Gone(Exception): pass                                            # the game has ended
class _Windows:
    def __init__(s, pid):
        import ctypes as C; from ctypes import wintypes as W; s.C = C
        class MBI(C.Structure): _fields_ = [('base', C.c_uint64), ('alloc', C.c_uint64), ('ap', W.DWORD), ('part', W.DWORD), ('size', C.c_uint64), ('state', W.DWORD), ('prot', W.DWORD), ('type', W.DWORD)]
        s.k = k = C.WinDLL('kernel32', use_last_error=True); k.OpenProcess.restype = W.HANDLE; k.VirtualQueryEx.argtypes = [W.HANDLE, C.c_uint64, C.POINTER(MBI), C.c_size_t]; k.ReadProcessMemory.argtypes = [W.HANDLE, C.c_uint64, C.c_void_p, C.c_size_t, C.POINTER(C.c_size_t)]
        s.h = k.OpenProcess(0x400 | 0x10, False, pid)                  # query, read: no right to write is asked for
        if not s.h: raise Gone(f'process {pid} cannot be read')
        m = MBI(); at = 0; size = {}; s.regions = []; r = []
        while k.VirtualQueryEx(s.h, at, C.byref(m), C.sizeof(m)): r.append((m.base, m.alloc, m.size, m.state, m.prot)); size[m.alloc] = size.get(m.alloc, 0) + (m.size if m.state != 0x10000 else 0); at = m.base + m.size
        s.base = next((a for a, n in size.items() if n == SPACE), None)
        if s.base is None: raise Gone('the console\'s memory is not there (yet)')
        s.regions = [(b - s.base, n) for b, a, n, st, p in r if a == s.base and st == 0x1000 and not p & 0x101]
    def read(s, a, n):
        b = s.C.create_string_buffer(n); d = s.C.c_size_t(); s.k.ReadProcessMemory(s.h, s.base + a, b, n, s.C.byref(d)); return b.raw[:d.value]
class _Linux:                                                          # needs ptrace_scope 0, or the game below the pilot
    def __init__(s, pid):
        s.f = os.open(f'/proc/{pid}/mem', os.O_RDONLY); s.base = None; s.regions = []
        with open(f'/proc/{pid}/maps') as f: rows = [(*(int(x, 16) for x in l.split()[0].split('-')), l.split()[1]) for l in f]
        for a, b, p in rows:                                           # the game's program (big-endian, PowerPC) lies at 10000 of the console's memory
            if p[0] != 'r': continue
            try: h = os.pread(s.f, 20, a)
            except OSError: continue
            if h[:6] == b'\x7fELF\x02\x02' and h[18:20] == b'\0\x15' and any(x <= a - 0x10000 < y and q[0] != 'r' for x, y, q in rows): s.base = a - 0x10000; break
        if s.base is None: os.close(s.f); raise Gone('the console\'s memory is not there (yet)')
        s.regions = [(a - s.base, b - a) for a, b, p in rows if s.base <= a and b <= s.base + SPACE and p[0] == 'r']
    def read(s, a, n):
        try: return os.pread(s.f, n, s.base + a)
        except OSError: return b''
class Guest:
    def __init__(s, pid): s.pid = pid; s.o = (_Windows if os.name == 'nt' else _Linux)(pid); s.regions = s.o.regions
    def read(s, a, n):
        b = s.o.read(a, n)
        if len(b) != n: raise ValueError(f'{a:X}: {n} bytes are not readable')
        return b
    def u32(s, a): return struct.unpack('>I', s.read(a, 4))[0]
    def f32(s, a): return struct.unpack('>f', s.read(a, 4))[0]
    def words(s, a, n): return struct.unpack(f'>{n}I', s.read(a, 4 * n))
    def floats(s, a, n): return struct.unpack(f'>{n}f', s.read(a, 4 * n))
    def dump(s, file):                                                 # everything there is, for looking at it later: u32 address, u32 size, bytes
        with open(file, 'wb') as f:
            for a, n in s.regions:
                if a >= 0x10000 and a < 0xC0000000:
                    for o in range(0, n, 1 << 24):
                        b = s.o.read(a + o, min(1 << 24, n - o))
                        if b: f.write(struct.pack('<II', a + o, len(b))); f.write(b)

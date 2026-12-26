"""The setup is ended from outside (task manager, Windows shuts down) at the moment when it starts its compilers: none of them may stay behind.
  python launcher/tests/killed_test.py RELEASE DATA OUT DISC UPDATE DECRYPT [ROUNDS]      DATA: a finished data folder, it is only read. OUT/killed_data is made anew. Hidden. 32 compilers at once, but all of it on ONE core of the processor: little load, and the threads that start them hinder each other, so that the moment between a compiler's birth and what is done with it afterwards is long enough to be hit. Each round ends a moment after the first of them is there. Ends only what runs out of RELEASE"""
import ctypes, os, shutil, subprocess, sys, time
from ctypes import wintypes as w
from pathlib import Path
R, D, O, disc, update, plain = (Path(x).resolve() for x in sys.argv[1:7]); rounds = int(sys.argv[7]) if len(sys.argv) > 7 else 12; k = ctypes.WinDLL('kernel32', use_last_error=True); k.CreateToolhelp32Snapshot.restype = k.OpenProcess.restype = w.HANDLE
class Entry(ctypes.Structure): _fields_ = [('size', w.DWORD), ('usage', w.DWORD), ('pid', w.DWORD), ('heap', ctypes.c_size_t), ('module', w.DWORD), ('threads', w.DWORD), ('parent', w.DWORD), ('priority', w.LONG), ('flags', w.DWORD), ('name', ctypes.c_wchar * 260)]
def path(pid):
    h = k.OpenProcess(0x1000, False, pid)
    if not h: return ''
    b = ctypes.create_unicode_buffer(32768); n = w.DWORD(32768); ok = k.QueryFullProcessImageNameW(w.HANDLE(h), 0, b, ctypes.byref(n)); k.CloseHandle(w.HANDLE(h)); return b.value if ok else ''
def compilers():                                                       # only those of this release
    s = k.CreateToolhelp32Snapshot(2, 0); e = Entry(); e.size = ctypes.sizeof(e); v = []; ok = k.Process32FirstW(w.HANDLE(s), ctypes.byref(e))
    while ok:
        if e.name.lower() == 'clang-cl.exe' and path(e.pid).lower().startswith(str(R).lower() + '\\'): v.append(e.pid)
        ok = k.Process32NextW(w.HANDLE(s), ctypes.byref(e))
    k.CloseHandle(w.HANDLE(s)); return v
if compilers(): sys.exit('compilers of this release are at work already')
d = O / 'killed_data'; shutil.rmtree(d, ignore_errors=True); d.mkdir(parents=True); [shutil.copytree(D / n, d / n) for n in ('exe', 'generated', 'tools') if (D / n).exists()]; env = dict({a: b for a, b in os.environ.items() if not a.startswith('TMX_')}, TMX_JOBS='32', TMX_SOUND='0', TMX_HIDDEN_WINDOW='1', TMX_YES='1'); left = seen = 0
for i in range(rounds):
    p = subprocess.Popen([str(R / 'Twisted Metal.exe'), '--prepare', '--hidden', '--game', str(disc), '--update', str(update), '--decrypt', str(plain), '--data', str(d)], env=env, cwd=os.environ['SystemRoot'], stdout=open(O / f'{i}.txt', 'wb'), stderr=subprocess.STDOUT); t = time.time(); core = k.SetProcessAffinityMask(w.HANDLE(int(p._handle)), ctypes.c_size_t(1 << 5))
    while p.poll() is None and time.time() - t < 240 and not compilers(): time.sleep(.0005)
    there = bool(core) and p.poll() is None and bool(compilers()); time.sleep(i % 6 * .02); p.kill(); p.wait(); seen += there; took = time.time() - t; time.sleep(1.5); v = compilers(); left += len(v); print(f'{i}: {took:.0f} s, ended while it started compilers: {there}, left behind: {len(v)}', flush=True)
    for x in v: subprocess.run(['taskkill', '/F', '/PID', str(x)], capture_output=True)
print(f'{seen} of {rounds} times at the right moment, {left} left behind'); sys.exit(left > 0 or seen < rounds // 2)

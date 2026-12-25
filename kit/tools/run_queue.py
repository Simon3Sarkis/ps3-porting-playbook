"""One queue for everything that uses the graphics card or measures time, so that several helpers (people or AI agents) do not disturb each other. Windows and Linux.
    python run_queue.py [--minutes N] COMMAND ...     waits for its turn, runs the command, passes its exit code on
    python run_queue.py --build COMMAND ...           a build: no turn needed, runs at low priority
After N minutes (8 unless given) the command and everything it started is ended: exit code 124, which is NOT a result. While the file `stop` lies in the queue's folder nothing new starts: put it there when you
want the PC for yourself. The turn is an open file handle, so it is free again when this program ends, however it ends; the command it started is ended with it (Windows: everything the command started too; Linux: only the command itself).
Whoever asks first when the turn is free gets it: waiting longer gives no right to be next. Folder: PORT_QUEUE, else .port-queue in your home folder: the same for all projects on a PC."""
import os, signal, subprocess, sys, time
from pathlib import Path
WINDOWS = os.name == 'nt'; HOME = Path(os.environ.get('PORT_QUEUE') or Path.home() / '.port-queue')
def take(path):
    f = open(path, 'a+')
    try:
        if WINDOWS: import msvcrt; f.seek(0); msvcrt.locking(f.fileno(), msvcrt.LK_NBLCK, 1)
        else: import fcntl; fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
        return f
    except OSError: f.close(); return None
def end(p):                                                             # only what we started, by its number
    if WINDOWS: subprocess.run(['taskkill', '/T', '/F', '/PID', str(p.pid)], capture_output=True)
    else: os.killpg(p.pid, signal.SIGKILL)
def tie(p):                                                             # Windows: a job object that ends its members when its last handle closes, also when this program is killed
    import ctypes; from ctypes import wintypes as w; k = ctypes.WinDLL('kernel32', use_last_error=True); k.CreateJobObjectW.restype = w.HANDLE; k.CreateJobObjectW.argtypes = [w.LPVOID, w.LPCWSTR]
    k.SetInformationJobObject.argtypes = [w.HANDLE, ctypes.c_int, w.LPVOID, w.DWORD]; k.AssignProcessToJobObject.argtypes = [w.HANDLE, w.HANDLE]
    class Basic(ctypes.Structure): _fields_ = [('a', ctypes.c_int64), ('b', ctypes.c_int64), ('flags', w.DWORD), ('c', ctypes.c_size_t), ('d', ctypes.c_size_t), ('e', w.DWORD), ('f', ctypes.c_size_t), ('g', w.DWORD), ('h', w.DWORD)]
    class More(ctypes.Structure): _fields_ = [('basic', Basic), ('io', ctypes.c_uint64 * 6), ('m', ctypes.c_size_t * 4)]
    j = k.CreateJobObjectW(None, None); i = More(); i.basic.flags = 0x2000
    if not j or not k.SetInformationJobObject(j, 9, ctypes.byref(i), ctypes.sizeof(i)) or not k.AssignProcessToJobObject(j, int(p._handle)): print('(queue: the run cannot be tied to the queue; do not kill the queue while it runs)', flush=True)
    return j
def leave():                                                            # Linux: the same for the command itself
    import ctypes; ctypes.CDLL(None).prctl(1, signal.SIGKILL)
def main():
    a = sys.argv[1:]; minutes = 8.0; build = False
    while a and a[0].startswith('--'):
        if a[0] == '--build': build = True; a = a[1:]
        elif a[0] == '--minutes' and len(a) > 1: minutes = float(a[1]); a = a[2:]
        else: sys.exit(f'run_queue.py: unknown option {a[0]}')
    if not a: sys.exit(__doc__)
    if build: return subprocess.call(a, **({'creationflags': subprocess.IDLE_PRIORITY_CLASS} if WINDOWS else {'preexec_fn': lambda: os.nice(19)}))
    HOME.mkdir(parents=True, exist_ok=True); stop = HOME / 'stop'; said = False
    while True:
        turn = None if stop.exists() else take(HOME / 'turn.lock')
        if turn: break
        if not said: print('(queue: waiting' + (', the file "stop" is there)' if stop.exists() else ' for the run before)'), flush=True); said = True
        time.sleep(0.5)
    p = subprocess.Popen(a, **({} if WINDOWS else {'start_new_session': True, 'preexec_fn': leave})); job = tie(p) if WINDOWS else None; limit = time.monotonic() + minutes * 60
    try:
        while p.poll() is None:
            if time.monotonic() > limit: end(p); p.wait(); print(f'(queue: ended after {minutes:g} minutes. This run is not a result)', flush=True); return 124
            time.sleep(0.1)
        return p.returncode
    except KeyboardInterrupt: end(p); return 130
    finally: turn.close()
if __name__ == '__main__': sys.exit(main())

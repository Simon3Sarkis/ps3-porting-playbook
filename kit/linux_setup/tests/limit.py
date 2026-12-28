"""The tests' own limits: a test runs in a child, and its folder is measured while it works. Too big or too long: the child is ended, the folder deleted, and it is said why"""
import os, shutil, signal, subprocess, sys, time
STOPPED = 3
def size(d):                                                           # bytes of the files below d; links are not followed, a file with two names counts once
    n, seen, todo = 0, set(), [os.fspath(d)]
    while todo:
        try:
            with os.scandir(todo.pop()) as it:
                for e in it:
                    try:
                        if e.is_dir(follow_symlinks=False): todo.append(e.path); continue
                        s = os.lstat(e.path)
                    except OSError: continue
                    if s.st_nlink < 2 or (s.st_dev, s.st_ino) not in seen: seen.add((s.st_dev, s.st_ino)); n += s.st_size
        except OSError: pass                                           # gone, closed or too deep
    return n
def end(p):                                                            # the child and everything it started
    if os.name == 'posix':
        try: os.killpg(p.pid, signal.SIGKILL)
        except OSError: pass
    else: subprocess.run(['taskkill', '/F', '/T', '/PID', str(p.pid)], capture_output=True)
    p.wait()
def remove(d):
    shutil.rmtree(d, ignore_errors=True)
    if os.path.exists(d): print('NOT DELETED, do it by hand:', d, flush=True)
def run(argv, folder, bytes_, seconds, env=None, every=1.0, keep=False):
    p = subprocess.Popen(argv, env=env, start_new_session=os.name == 'posix'); t0 = time.monotonic(); why = None
    try:
        while p.poll() is None and not why:
            time.sleep(every); n = size(folder)
            if n > bytes_: why = f'the folder of the test passed {bytes_ / 1e9:g} GB ({n / 1e9:.3g} GB)'
            elif time.monotonic() - t0 > seconds: why = f'the test ran longer than {seconds:g} s'
    finally:
        if p.poll() is None: end(p)
        if why or not keep: remove(folder)
    if why: print('STOPPED:', why + '; the test was ended and its folder deleted', flush=True); return STOPPED
    return p.returncode

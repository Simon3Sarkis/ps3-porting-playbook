"""Programs that end with us: run(command, folder, stop) gives (code, what it said). stop() is asked often; if it says yes, the program and everything it has started is ended, and Ended is raised.
Each runs in a session of its own at low priority, and the kernel ends it when we are gone (PR_SET_PDEATHSIG)."""
import ctypes, os, signal, subprocess, tempfile, time
class Ended(Exception): pass
_c = ctypes.CDLL(None, use_errno=True)
def _born(): os.nice(int(os.environ.get('PORT_NICE', '10'))); _c.prctl(1, signal.SIGKILL, 0, 0, 0)
def kill(p):
    try: os.killpg(p.pid, signal.SIGKILL)
    except (ProcessLookupError, PermissionError): pass
    p.wait()
def run(command, folder, stop=lambda: False, env=None, every=.1, most=1 << 20, give=None):      # give: what it reads as if it was typed
    with tempfile.TemporaryFile() as out:                              # a file, no pipe: a grandchild that lives on cannot hold us
        p = subprocess.Popen([str(x) for x in command], cwd=folder, env=env, stdin=subprocess.DEVNULL if give is None else subprocess.PIPE, stdout=out, stderr=subprocess.STDOUT, preexec_fn=_born, start_new_session=True); wait = .005
        if give is not None:
            try: p.stdin.write(give); p.stdin.close()
            except OSError: pass
        try:
            while True:
                try: p.wait(wait); break
                except subprocess.TimeoutExpired: wait = min(every, wait * 1.5)
                if stop(): raise Ended
        finally:
            if p.poll() is None: kill(p)
        size = out.seek(0, 2); out.seek(max(0, size - most)); return p.returncode, out.read().decode('utf8', 'replace')

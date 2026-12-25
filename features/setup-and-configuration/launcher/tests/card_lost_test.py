"""What happens when the graphics card is lost: python launcher/tests/card_lost_test.py RELEASE_FOLDER DATA_FOLDER OUT [early,twice,tested,hangs,match]        (behind the queue for the graphics card; about 5 minutes)
The card is NOT lost and nothing is done to it: TMX_LOSS_AT makes the program behave as if the driver had said so (runtime/src/surfaces.cpp: pretend_loss). DATA_FOLDER: prepared with this release, a copy that may be used: the test writes there. Nothing is seen or heard.
  early    lost before the first match: the program starts itself once more, its window at the same place, plays; the log of the loss is kept as log_card_lost.txt; no question, no message
  twice    lost again: the usual message and no third start; also over the whole screen; the next start by hand plays
  tested   started by a test (TMX_LOG or TMX_SECONDS): no second start, a test must not hide a loss
  hangs    the first one does not end: the second one says so after 15 s; a start by hand meanwhile makes no third
  match    lost in a match: the usual message and no second start"""
import ctypes, os, re, shutil, subprocess, sys, time
from ctypes import wintypes as w
from pathlib import Path
if len(sys.argv) < 4: sys.exit(__doc__)
exe, D, W = Path(sys.argv[1]).resolve() / 'Twisted Metal.exe', Path(sys.argv[2]).resolve(), Path(sys.argv[3]).resolve(); W.mkdir(parents=True, exist_ok=True); only = (sys.argv[4] if len(sys.argv) > 4 else 'early,twice,tested,hangs,match').split(','); LOG = D / 'build/run/log.txt'; KEPT = D / 'build/run/log_card_lost.txt'; root = os.environ['SystemRoot']; bad = []; u = ctypes.windll.user32; k = ctypes.windll.kernel32; k.OpenProcess.restype = w.HANDLE; T0 = time.time()
def right(ok, what): print(f'{time.time() - T0:6.1f}', ' right: ' if ok else ' WRONG: ', what, flush=True); bad.extend([] if ok else [what]); return ok
class Entry(ctypes.Structure): _fields_ = [('size', w.DWORD), ('use', w.DWORD), ('pid', w.DWORD), ('heap', ctypes.c_size_t), ('module', w.DWORD), ('threads', w.DWORD), ('parent', w.DWORD), ('priority', w.LONG), ('flags', w.DWORD), ('name', w.WCHAR * 260)]
def file_of(pid):
    h = k.OpenProcess(0x1000, False, pid); b = ctypes.create_unicode_buffer(1024); n = w.DWORD(1024)
    if not h: return ''
    ok = k.QueryFullProcessImageNameW(w.HANDLE(h), 0, b, ctypes.byref(n)); k.CloseHandle(w.HANDLE(h)); return b.value if ok else ''
def running():                                                        # only the copy under test
    k.CreateToolhelp32Snapshot.restype = w.HANDLE; s = w.HANDLE(k.CreateToolhelp32Snapshot(2, 0)); e = Entry(); e.size = ctypes.sizeof(e); v = set(); more = k.Process32FirstW(s, ctypes.byref(e))
    while more: v |= {e.pid} if e.name.lower() == 'twisted metal.exe' else set(); more = k.Process32NextW(s, ctypes.byref(e))
    k.CloseHandle(s); return {p for p in v if os.path.normcase(file_of(p)) == os.path.normcase(str(exe))}
def window(pid):
    v = []; kind = ctypes.WINFUNCTYPE(ctypes.c_bool, w.HWND, w.LPARAM)
    def one(h, _):
        p = w.DWORD(); u.GetWindowThreadProcessId(w.HWND(h), ctypes.byref(p)); c = ctypes.create_unicode_buffer(99); u.GetClassNameW(w.HWND(h), c, 99)
        if p.value == pid and c.value == 'tmx': v.append(h)
        return True
    u.EnumWindows(kind(one), 0); return v[0] if v else 0
def rect(h): r = w.RECT(); u.GetWindowRect(w.HWND(h), ctypes.byref(r)); return r.left, r.top, r.right, r.bottom
def whole(h): return bool(u.GetWindowLongW(w.HWND(h), -16) & 0x80000000)      # over the whole screen: a window without a frame
def want(h, full):
    if whole(h) != full: u.SendMessageW(w.HWND(h), 0x104, 0x0D, 0x20000000); time.sleep(.2)      # Alt+Enter
    return whole(h) == full
def text(p): return p.read_text('utf8', errors='replace') if p.exists() else ''
def until(f, secs):
    t = time.time()
    while time.time() - t < secs:
        if x := f(): return x
        time.sleep(.05)
    return None
def handle(pid): return w.HANDLE(k.OpenProcess(0x101000, False, pid))
def ended(h, secs): r = k.WaitForSingleObject(h, int(secs * 1000)); c = w.DWORD(); k.GetExitCodeProcess(h, ctypes.byref(c)); return c.value if r == 0 else None
def begin(**more):
    KEPT.unlink(missing_ok=True); LOG.unlink(missing_ok=True); e = {a: b for a, b in os.environ.items() if not a.startswith(('TMX_', 'RECOMP'))} | dict(TMX_SOUND='0', TMX_HIDDEN_WINDOW='1', TMX_YES='1', TMX_GPU='4090', TMX_DIRECT='0', TEMP=str(W), TMP=str(W)) | more
    p = subprocess.Popen([str(exe), '--play', '--hidden', '--data', str(D)], cwd=root, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL); return p, until(lambda: window(p.pid), 30)
def close(pid): u.PostMessageW(w.HWND(window(pid)), 0x10, 0, 0)
said = lambda: text(D / 'logs/setup.txt'); ALL = []
def sweep():                                                          # whatever happens, nothing of ours goes on
    for _ in range(20):
        v = running()
        if not v: return True
        for p in v: h = w.HANDLE(k.OpenProcess(1, False, p)); k.TerminateProcess(h, 9); k.CloseHandle(h)
        time.sleep(.3)
    return False
def keep(n): d = W / 'kept' / n; d.mkdir(parents=True, exist_ok=True); [shutil.copy2(f, d) for f in (LOG, KEPT, D / 'logs/setup.txt', D / 'logs/setup_before.txt') if f.exists()]
if running(): sys.exit('the copy under test runs already')
try:
    if 'early' in only:
        p, h = begin(TMX_LOSS_AT='300'); right(want(h, False), 'a window with a frame'); u.SetWindowPos(w.HWND(h), None, 210, 160, 1010, 640, 0x14); time.sleep(.2); at = rect(h); r = p.wait(90); right(r != 0, f'the first lost the card and ended with code {r}'); y = until(running, 10); y = y and min(y); right(y, 'another one started by itself')
        right(until(lambda: re.search(r'flip (?!1,|2,|3,)\d+,', text(LOG)), 90), 'and it plays: ' + ' '.join(re.findall(r'flip \d+', text(LOG))[-1:])); right(rect(window(y)) == at and not whole(window(y)), f'its window is where the first one was: {at} {rect(window(y))}, with a frame: {not whole(window(y))}'); right(not u.IsWindowVisible(w.HWND(window(y))), 'hidden, as the first')
        right('TMX_LOSS_AT wants it' in text(KEPT) and 'TMX_LOSS_AT wants it' not in text(LOG), 'the log of the loss is kept beside the new one'); right('once more after a lost graphics card' in said() and 'message:' not in said(), 'no question and no message'); right(len(running()) == 1, 'one program, not two'); q = handle(y); close(y); c = ended(q, 40); right(c == 0, f'closed: code {c}'); time.sleep(1); right(not running(), 'nothing is left'); keep('early')
    if 'twice' in only:
        p, h = begin(TMX_LOSS_AT='300,400'); right(want(h, True), 'over the whole screen'); at = rect(h); r = p.wait(90); y = until(running, 10); y = y and min(y); q = handle(y or 0); right(y, f'the first: code {r}, window over the whole screen {at}; another one started'); h2 = until(lambda: window(y), 30); time.sleep(.3); right(rect(h2) == at and whole(h2), f'over the whole screen again: {rect(h2)}')
        c = ended(q, 120); right(c not in (0, None), f'the second lost the card too: code {c}'); time.sleep(3); right(not running(), 'no third one'); right('message:' in said(), 'the player is told: ' + ''.join(re.findall('message: (.*)', said())[:1])[:170]); keep('twice')
        p, h = begin(); right(until(lambda: 'flip 300,' in text(LOG), 90), 'the next start by hand plays'); print('        said at its start:', re.findall('message: (.*)', said())[:1]); close(p.pid); right(p.wait(40) == 0, 'closed')
    if 'tested' in only:
        for n, more in (('TMX_LOG', dict(TMX_LOG=str(W / 'own_log.txt'))), ('TMX_SECONDS', dict(TMX_SECONDS='60'))): p, h = begin(TMX_LOSS_AT='300', **more); r = p.wait(120); time.sleep(3); right(r != 0 and not running(), f'with {n}: code {r}, no second start'); keep('tested_' + n)
    if 'hangs' in only:                                           # A stands for the one that lost the card and does not end; B is what it would start at its end; C is a start by hand
        A, h = begin(); right(until(lambda: 'flip 300,' in text(LOG), 90), 'A plays'); e = {a: b for a, b in os.environ.items() if not a.startswith(('TMX_', 'RECOMP'))} | dict(TMX_SOUND='0', TMX_HIDDEN_WINDOW='1', TMX_YES='1', TMX_GPU='4090', TMX_DIRECT='0', TEMP=str(W), TMP=str(W)); go = lambda *x: subprocess.Popen([str(exe), '--hidden', '--data', str(D), *x], cwd=root, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        t = time.time(); B = go('--play', '--once-more', '--after', str(A.pid)); time.sleep(4); C = go('--play'); c = C.wait(60); right(c == 0 and B.poll() is None and A.poll() is None, f'started by hand while B waits: it ends by itself after {time.time() - t - 4:.1f} s, code {c}'); b = B.wait(60); right(b == 5 and 14 < time.time() - t < 18, f'B gives up after {time.time() - t:.1f} s, code {b}'); right('has not let go of the game yet' in said(), 'and says: ' + (said().strip().splitlines() or [''])[-1][:260]); right(running() == {A.pid}, 'only A is there'); keep('hangs')
        B = go('--play', '--once-more', '--after', str(A.pid)); time.sleep(3); close(A.pid); a = A.wait(40); C = go('--play'); right(until(lambda: B.poll() is not None or C.poll() is not None, 60), f'A ended (code {a}) while B waited, C was started by hand at the same moment: one of the two gave way'); time.sleep(8); v = running(); right(len(v) == 1 and until(lambda: 'flip 300,' in text(LOG), 90), f'one plays: {"B" if B.pid in v else "C"}, codes {B.poll()} {C.poll()}; {(said().strip().splitlines() or [""])[-1][:120]}'); y = min(v); q = handle(y); close(y); c = ended(q, 40); right(c == 0, f'closed: {c}'); keep('byhand')
    if 'match' in only:
        # the presses count from the menu's music: challenge, 2 opponents, no traffic, nobody on foot
        M = '38.0:cross 40.0:down 41.0:cross 45.0:down 45.4:down 45.8:down 46.2:left 46.6:left 47.0:left 47.4:left 47.8:down 48.2:down 48.6:down 49.0:down 50.4:cross 55.9:cross'; n = '14000'
        f = W / 'press.txt'; f.write_text(''); p, h = begin(TMX_LOSS_AT=n, TMX_FPS='30', TMX_PRESS='@' + str(f).replace('\\', '/')); right(until(lambda: 'shell_mc2' in text(LOG), 90), 'the menu is there'); f.write_text(''.join(f'{float(x.split(":")[0]) - 35.24:.2f}:{x.split(":")[1]}\n' for x in M.split())); r = p.wait(300); time.sleep(3); x = text(LOG); m = re.search(r'([\d.]+) .*the first match begins to load', x); s = [float(v) for v in re.findall(r'(?m)^\s*([\d.]+) .*open \S*shell_into_game', x)]; e = re.search(r'([\d.]+) .*STOPPED', x); right(s and m and e, f'a match: sound {s}, sign {m and m[1]}, loss {e and e[1]}'); right(m and s and float(m[1]) > s[0], 'the sign comes after the sound of the way into the match, not in the menus'); right(r != 0 and not running() and not KEPT.exists(), f'a loss in the match: code {r}, no second start'); right('message:' in said(), 'the player is told: ' + ''.join(re.findall('message: (.*)', said())[:1])[:170]); keep('match')
finally: sweep()
print('ALL RIGHT' if not bad else f'{len(bad)} WRONG'); sys.exit(bool(bad))

"""rows.py: every row of the settings is changed in the RUNNING game, from the place where the game stands now (rule 3.4: also in a level, from its pause menu).
    sweep(FOLDER, settings_ini, alive)      FOLDER: where the game was started with TMX_ROWS=@FOLDER/rows.txt TMX_SHOT=FOLDER TMX_SHOT_ASK=1 TMX_SHOT_AT=99999s; alive(): is the game still there
    python rows.py --self-test
Where: in the RUNNING game, standing still, not behind a pause menu that shows a still picture (the first try, 26 December 2026: 21 rows "changed nothing" there). From the pause menu: once more, with only=.. for a few rows, and a look after it has closed.
Three things are measured before and after, three times each: the picture, how sharp it is, and the pictures in a second; also its size. `silent` = {row: why nothing can be seen}, `place()`: is the game still where it should be (alive, in the level); both from the game. `first` = {row: value} is set before, for rows that need another one. Without place() the second try judged a still end screen for three minutes.
Of each row up to three other choices are taken. Asked is: was it taken, does it stand in settings.ini after saving, is it read again as the same, and does the picture change (two pictures before it say how much it changes by itself).
The game draws the same thing while it is asked: stand still or pause. A row of sound, controls or trophies changes no picture: it stands under "no picture", and its own test has to be named. A row that says it works at once and changes nothing at all in the picture is a finding."""
import json, os, re, sys, time; from pathlib import Path
import numpy as np
LEAVE = {'screen_mode', 'window_size', 'sound_device', 'language', 'hdr'}      # the window of a hidden run, this PC's devices, the display: tried by hand
NO_PICTURE = re.compile(r'(?i)audio|sound|control|keys|buttons|mouse|system')
def far(a, b): return float(np.abs(a.astype(np.int16) - b.astype(np.int16)).mean()) if a.shape == b.shape else 255.
class Game:
    def __init__(s, folder): s.D = Path(folder); s.f = s.D / 'rows.txt'; s.o = s.D / 'rows.txt.out'; s.at = 0; s.n = 0
    def say(s, line, end, wait=10):
        with open(s.f, 'ab') as f: f.write((line + '\n').encode())
        t = time.time(); got = []
        while time.time() - t < wait:
            if s.o.exists():
                with open(s.o, 'rb') as f: f.seek(s.at); new = f.read()
                if b'\n' in new: k = new.rindex(b'\n') + 1; s.at += k; got += new[:k].decode('utf8', 'replace').split('\n')[:-1]
            if got and got[-1].startswith(end): return got
            time.sleep(.05)
        raise TimeoutError(f'no answer to "{line}"')
    def picture(s, wait=8):
        from PIL import Image; s.n += 1; name = f'row_{s.n:04d}'; q = s.D / f'{name}.png'; tmp = s.D / 'ask.tmp'; tmp.write_text(name); os.replace(tmp, s.D / 'ask.txt'); t = time.time()
        while time.time() - t < wait:
            if q.exists():
                try: i = Image.open(q).convert('RGB'); full = np.asarray(i); a = np.asarray(i.resize((480, 270), Image.BOX)); g = full[..., 1].astype(np.int16); q.unlink(); return a, float(np.abs(np.diff(g[::2], axis=1)).mean()), i.size
                except Exception: pass
            time.sleep(.05)
        raise TimeoutError('no picture')
    def rate(s, over=1.0):                                              # pictures in a second, from the game's own count
        a = s.say('flips', 'flips ')[-1].split(); time.sleep(over); b = s.say('flips', 'flips ')[-1].split(); return (int(b[1]) - int(a[1])) / max(.01, float(b[2]) - float(a[2]))
    def look(s, n=3):
        P = []
        for i in range(n): P.append(s.picture()); time.sleep(.15)
        return P, s.rate()
numbers = ['']                                                         # of the last comparison, for a row that seems to do nothing
def seen(A, B):                                                        # A, B: ([(picture, sharpness, size), ..], rate). '' = nothing has changed that is more than what changes by itself
    (P, f), (Q, g) = A, B; S = [x[1] for x in P]; T = [x[1] for x in Q]; W = []
    own = max([far(x[0], y[0]) for x in P for y in P] + [far(x[0], y[0]) for x in Q for y in Q]); new = min(far(x[0], y[0]) for x in P for y in Q)
    numbers[0] = f'picture {new:.2f}, by itself {own:.2f}; sharpness {np.mean(S):.2f} to {np.mean(T):.2f}; rate {f:.0f} to {g:.0f}'
    if P[-1][2] != Q[-1][2]: W.append('size {}x{} to {}x{}'.format(*P[-1][2], *Q[-1][2]))
    if new > 1.5 * own + .05: W.append(f'picture {new:.2f}, by itself {own:.2f}')
    gap = max(min(T) - max(S), min(S) - max(T)); spread = max(max(S) - min(S), max(T) - min(T))
    if gap > max(spread, .005 * max(S)): W.append(f'sharpness {np.mean(S):.2f} to {np.mean(T):.2f}')
    if abs(g - f) > max(3, .12 * f): W.append(f'rate {f:.0f} to {g:.0f}')
    return ', '.join(W)
def in_file(ini, value): return any(re.match(rf'\s*[\w.]+\s*=\s*{re.escape(value)}\s*(?:;.*)?$', l) for l in Path(ini).read_text('utf8', 'replace').split('\n'))
def judge(ok, now, want, saved, change, page, why=''):                    # what is said about one choice
    if not ok: return 'REFUSED although it was offered'
    if now != want: return f'ANOTHER VALUE: {now} instead of {want}'
    if not saved: return 'NOT IN THE FILE after saving'
    if NO_PICTURE.search(page): return 'taken, saved (no picture: which test shows it?)'
    return 'seen: ' + change if change else 'nothing to see: ' + why if why else 'NOTHING CHANGES in picture, sharpness, size and rate'
def sweep(folder, ini, alive=lambda: True, settle=1.0, only=None, silent={}, place=lambda: True, first={}):
    g = Game(folder); [g.say(f'set {k} {v}', f'set {k} ') for k, v in first.items()]; g.say('save', 'save'); time.sleep(2 if first else 0); R = [json.loads(l) for l in g.say('rows', 'rows 1') if l.startswith('{')]; out = []; print(f'{len(R)} rows')
    for r in R:
        k, v = r['key'], r['value']
        if r['is_key'] or k in LEAVE or only and k not in only: continue
        if r['grey']: out.append((k, '', 'grey: ' + r['grey'][:80])); continue
        others = [x for x in r['values'] if x != v]; others = others if len(others) < 4 else [others[0], others[len(others) // 2], others[-1]]
        for x in others:
            if not alive(): out.append((k, x, 'THE GAME HAS ENDED')); return out
            sight = r['live'] and not NO_PICTURE.search(r['page'])
            if not place(): out.append((k, x, 'NOT TRIED: the game is not at the planned place any more')); continue
            for again in range(3):                                     # an explosion in the picture hides a small change
                if again: g.say(f'set {k} {v}', f'set {k} '); time.sleep(settle)
                a = g.look() if sight else None; l = g.say(f'set {k} {x}', f'set {k} ')[-1]; m = re.match(r'set \S+ (\d) now "(.*)"', l); g.say('save', 'save'); saved = in_file(ini, x)
                if not r['live']: what = 'counts from the next start' if m[1] == '1' and saved else judge(m[1] == '1', m[2], x, saved, '', r['page'])
                else: time.sleep(settle if sight else 0); what = judge(m[1] == '1', m[2], x, saved, seen(a, g.look()) if sight else '', r['page'], silent.get(k, '')); what = what if place() else 'NOT TRIED: the game has left the planned place meanwhile'
                if not what.startswith('NOTHING'): break
            if what.startswith('NOTHING'): what += f', 3 times ({numbers[0]})'
            out.append((k, x, what)); g.say(f'set {k} {v}', f'set {k} '); g.say('save', 'save'); time.sleep(.3)
    return out
def report(out):
    bad = [o for o in out if o[2].split(' ')[0].isupper()]; [print(f'  {k:22s} {x:16s} {w}') for k, x, w in out]; print(f'{len(out)} choices of {len({o[0] for o in out})} rows, {len(bad)} to look at'); [print('LOOK AT', *b, sep=' | ') for b in bad]; return len(bad)
def self_test():
    import tempfile; f = Path(tempfile.mkdtemp()) / 's.ini'; f.write_text('[picture]\nscale = 75   ; x\nfps=60\n'); z = np.zeros((4, 4, 3), np.uint8)
    A = ([(z, 5., (4, 4)), (z + 1, 5.02, (4, 4))], 60.); B = lambda d, s, w, f: ([(z + d, s, (w, 4)), (z + d + 1, s, (w, 4))], f); J = lambda *a: judge(*a).split(' ')[0]
    ok = [in_file(f, '75'), in_file(f, '60'), not in_file(f, '7'), J(False, '1', '2', True, 'x', 'Graphics') == 'REFUSED', J(True, '1', '2', True, 'x', 'Graphics') == 'ANOTHER', J(True, '2', '2', False, 'x', 'Graphics') == 'NOT', J(True, '2', '2', True, '', 'Graphics') == 'NOTHING', J(True, '2', '2', True, '', 'Graphics', 'next start') == 'nothing', J(True, '2', '2', True, 'x', 'Graphics') == 'seen:', J(True, '2', '2', True, '', 'Audio') == 'taken,',
          seen(A, B(0, 5., 4, 60.)) == '', seen(A, B(9, 5., 4, 60.)).startswith('picture'), seen(A, B(0, 4., 4, 60.)).startswith('sharp'), seen(A, B(0, 5., 8, 60.)).startswith('size'), seen(A, B(0, 5., 4, 30.)).startswith('rate')]; print(f'{sum(ok)} of {len(ok)} right'); return not all(ok)
if __name__ == '__main__': sys.exit(self_test() if '--self-test' in sys.argv else print(__doc__) or 2)

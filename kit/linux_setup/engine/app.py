"""The setup: what the pages say and what the buttons do. The window (../window, a program of its own) only draws what stands in the page and says which line or button was pressed.
  setup.sh                         the window
  setup.sh --install --folder F [--to T] [--update-no] [--download] [--no-shaders] [--no-steam] [--jobs N] [--here]       all of it as text; --here: looks only into F, not at the rest of this device
  --game P, --rpcs3 P, --system P, --update P, --extra F       in place of --folder, or for what is not in it. An empty one counts as not given
  setup.sh --prepare ..            the same as --install for RecompLauncher: "progress 0.40 text" lines, no entries in menu and Steam, only what was given
  setup.sh --look --folder F       what is there and what is missing, as JSON
  setup.sh --repair [T]            the window, or with --install as text: every file is read, and what is wrong is made again
  setup.sh --new-version raw | get [--text]      asks for a newer version of the port and installs it (newer.py)
  setup.sh --where                 the folder of the installed game (play.sh). 3: there is none
  setup.sh --ours DIR              is it this game that lies there? (play.sh, for a list of files without a name) 3: another one
  setup.sh --first-save USER PACK  the saved game of a PC version, when there is none yet (start.sh)
Ends with 0: done, 1: something did not work, 2: stopped, 3: something is missing"""
import json, os, re, shutil, subprocess, sys, threading, time, traceback
from pathlib import Path
HERE = Path(__file__).resolve().parent; BIN = HERE.parent; sys.path[:0] = [str(HERE), str(BIN / 'game')]
import build, desk, fetch, find, game, newer, ps3, rpcs3, whose, words
from words import _, size
words.load([HERE, BIN / 'game'], game.TITLE)
ps3.BESIDE = {n.split('/')[0] for _b, n in getattr(game, 'INSTEAD', {}).values()}
try: import saves
except ImportError: saves = None
class Log:                                                             # setup.txt: for a report. Without the names of folders of the player's
    def __init__(self): self.at = None; self.lines = []
    def open(self, to):
        d = Path(to) / 'player'; d.mkdir(parents=True, exist_ok=True); p = d / 'setup.txt'
        if p.is_file(): os.replace(p, d / 'setup.before.txt')
        self.at = p; self.write()
    def __call__(self, t):
        t = str(t)
        for a, b in ((str(getattr(self, 'to', '')), 'GAME'), (str(BIN), 'SETUP'), (str(desk.HOME), '~'), (os.environ.get('USER', ''), 'you')):
            if len(a) > 2: t = t.replace(a, b)
        self.lines.append(time.strftime('%H:%M:%S ') + t); self.at and self.write()
    def write(self):
        try: self.at.write_text('\n'.join(self.lines[-4000:]) + '\n', 'utf8')
        except OSError: pass
log = Log(); D = desk.Desk(game)
def about_device():
    m = re.search(r'model name\s*:\s*(.*)', c := Path('/proc/cpuinfo').read_text()); r = {}
    try: r = dict(l.split('=', 1) for l in Path('/etc/os-release').read_text().splitlines() if '=' in l)
    except OSError: pass
    return f'{r.get("PRETTY_NAME", "Linux").strip(chr(34))}, {m[1] if m else "?"}, {os.cpu_count()} threads, {size(build.memory())} memory free' + (', Steam Deck' if desk.deck() else ''), set(re.search(r'(?m)^flags\s*:(.*)$', c)[1].split()) if re.search(r'(?m)^flags\s*:(.*)$', c) else set()
def cannot():                                                          # why this device cannot play it; '' = it can
    _t, flags = about_device(); lacks = {'avx2', 'fma', 'bmi1', 'bmi2'} - flags; return _('This processor is too old: it lacks AVX2. The game needs an Intel processor from 2013 or an AMD from 2015, or newer.') if flags and lacks else ''
def folder_first():                                                    # where the player has put everything: beside our download, or the folder above it
    if (BIN.parent / 'start.sh').is_file(): return desk.HOME / 'Downloads' if (desk.HOME / 'Downloads').is_dir() else desk.HOME      # started from an installation
    d = BIN.parent.parent; return d if d != Path('/') and d != desk.HOME.parent else BIN.parent
class Setup:
    """Everything the player has chosen, and what follows from it"""
    def __init__(self, folder, to=None, only_here=False, repair=False): self.folder, self.to_chosen, self.only_here, self.repair, self.found, self.with_update, self.shaders, self.hand = Path(folder).absolute(), Path(to).absolute() if to else None, only_here, repair, None, True, True, {}; self.old = []
    def look(self, tell=lambda *a: None, stop=lambda: False):
        self.old = [] if self.only_here and not self.to_chosen else D.found(); not_in = [BIN, *self.old, *([self.to_chosen] if self.to_chosen else [])]; self.found = find.Finder(game, self.folder, desk.HOME, tell, stop, only_here=self.only_here, not_in=not_in).look()
        for d in {*self.old, *([self.to_chosen] if self.to_chosen else []), *([] if self.only_here else D.remembered())}: build.unlocking_over(d, game)      # what a setup that was ended by force had unlocked
        for d in self.found.get('installed', []):
            if d not in self.old and D.installed_at(d): self.old.append(d)
        for k, p in self.hand.items():                                 # what the player has chosen themself stays chosen
            if p.exists(): self.found[k] = one(k, p)
        return self.found
    def to(self):
        if self.to_chosen: return self.to_chosen
        if self.old: return self.old[0]
        need = (self.found['game'].bytes if self.found and self.found['game'] else 13_200_000_000) + game.WORK_ROOM; P = [p for p in D.places() if build.free(p) > need] or [desk.HOME]; return D.place(P[0])
    def install(self, tell=lambda *a: None, stop=lambda: False, jobs=None):
        f = self.found or {}; parts = {k: (f.get(k) or None) for k in ('game', 'rpcs3', 'system')} | dict(update=(f.get('update') or None) if self.with_update else None, extra=f.get('extra') or None, open={**f.get('open', {}), **getattr(f.get('system'), 'open', {})}); i = build.Install(game, BIN, self.to(), parts, tell, stop, log, jobs, self.shaders); i.repair = self.repair; return i
    def lacks(self): return self.install().lacks()
    def is_update(self): return bool(self.install().had)
    def missing(self):                                                 # what "Get what is missing" would bring
        l = self.lacks(); r = [k for k in ('rpcs3', 'system') if k in l]; p = self.found['rpcs3']
        if 'rpcs3' not in r and p and self.found['system'] and getattr(self.found['system'], 'pup', False) and p.build and p.build < rpcs3.NEW_ENOUGH: r.append('rpcs3')
        if game.UPDATE and self.with_update and not self.found['update'] and not self.install().have('data/game/update/') and (build.needs_update(game) or not (self.is_update() and self.install().had.get('game') != game.UPDATE)): r.append('update')
        return r
    def get(self, what, tell, stop):
        L = [p for k in what for p in game.PARCELS[k]]; all_ = sum(p['bytes'] for p in L); done = 0; to = self.folder / 'Downloaded'
        try:
            for p in L:
                fetch.fetch(p, to, lambda have, speed, p=p, done=done: tell('get', (done + have) / all_, f'{p["what"]}: {size(have)} / {size(p["bytes"])}, {speed / 1e6:.1f} MB/s', (all_ - done - have) / max(1e4, speed)), stop); done += p['bytes']; log(f'{p["what"]}: downloaded, size and sum are right')
        except fetch.Failed as e: by_hand = ' ' + _('By hand: {u}, put into the folder with your game, as it is.', u=p['url']); raise build.No({'no_net': _('{w} could not be brought: the server was not reached. Is this device connected to the internet? Try again later: it goes on where it stopped.', w=p['what']) + by_hand, 'gone': _('{w} is not at its known address any more. Get it yourself and put it into the folder.', w=p['what']), 'other': _('There is another file at the known address of {w}. It was not taken. Get it yourself and put it into the folder.', w=p['what']), 'full': _('The drive is full. Make room and press INSTALL again: it goes on where it was.'), 'wrong': _('What came is not the known file: its sum is wrong. It was thrown away. Try again later.')}.get(str(e), _('The connection broke off. Press the button again: it goes on where it was.') + by_hand)) from e
    # ---- saved games of the player's RPCS3
    def saves_there(self):
        if not saves or self.only_here: return None
        best = None
        for c in rpcs3.config_of(desk.HOME):
            for u in sorted((rpcs3.drive(c, 'dev_hdd0') / 'home').glob('*')) if c.is_dir() else ():
                s = saves.look(u / 'savedata' / game.SAVE['name'])
                if s and (best is None or s.when > best[0].when): best = (s, u)
        return best if best and saves.of(self.to() / 'player') is None and saves.waiting(self.to() / 'player') is None and not (self.to() / 'player' / saves.HOME / 'savedata' / saves.NAME).exists() else None
    def bring(self, s, user):
        t = user / 'trophy' / game.SAVE['trophies'] / 'TROPUSR.DAT'; saves.bring(s, ps3.won_trophies(t.read_bytes()) if t.is_file() else {}, self.to() / 'player'); log('the saved game of RPCS3 lies ready')
def say_lines(f, s):                                                   # for --look and the text way
    r = {}
    for k in ('game', 'rpcs3', 'system', 'update', 'extra'):
        l = f.get(k)
        if l is not None: r[k] = dict(state=l.state, text=l.text, more=l.more, at=str(l.at) if l.at else None)
    return r | dict(note=f.get('note', ''), folders=f.get('folders', 0), to=str(s.to()), over=s.install().had.get('version'), lacks=s.lacks(), could_get=s.missing())
STEPS = dict(get='Getting the new version', rpcs3='Getting RPCS3 ready', update='Unpacking the update', decrypt='Decrypting', translate='Translating the game', compile='Compiling the game for this device', disc='Copying the game', finish='Putting everything in its place', shaders='Preparing the graphics')
def one(k, p):                                                         # the line for a single thing that was chosen by hand
    p = Path(p); f = find.Finder(game, p if p.is_dir() else p.parent, only_here=True, deep=3)
    if k == 'game': l = f.disc(p) if p.is_file() or (p / 'PS3_GAME').is_dir() else f.look()['game']
    elif k == 'rpcs3': l = f.program(p)
    elif k == 'system' and p.name.lower() in f.open_names:               # the library itself, unlocked already
        import opened; S = [x for x in opened.all_of(game) if x[0][0] == 'system']; here = f.loose(p, p.name.lower())
        for q in sorted(p.parent.iterdir()) if here else (): q != p and q.name.lower() in f.open_names and q.is_file() and f.loose(q, q.name.lower())      # the others lie beside it, as RPCS3 or another setup has laid them
        have = f.open_other | f.open; gone = [x[1] for x in S if x[4] not in have]; other = any(x[4] not in f.open for x in S); names = ', '.join(x[1] for x in S)
        if not here: l = find.Line(find.BAD, _('"{n}" is not the one that the game needs, or it is still locked. Choose PS3UPDAT.PUP.', n=p.name), p)
        elif gone: l = find.Line(find.BAD, _('One file of the PS3 system software is missing: {l}.', l=gone[0]) if len(gone) == 1 else _('Some files of the PS3 system software are missing: {l}.', l=', '.join(gone)), p)
        elif other: l = find.Line(find.WARN, _('{l}: unlocked already, but not as tested: from another version than {t}, or changed. It may not work.', l=names, t=game.SYSTEMS_TEXT), p, pup=False, version='', open=have)
        else: l = find.Line(find.OK, _('{l}: unlocked already. Nothing else of it is needed.', l=names), p, pup=False, version='', open=f.open)
    elif k == 'system': l = f.system(p)
    else: l = f.look()[k]
    return l if l.text else find.Line(find.BAD, _('This is not {GAME}.'), p)
def given(s, G):
    for k, p in G.items():
        if p and (k in s.found): s.found[k] = one(k, Path(p).absolute()) if Path(p).exists() else find.Line(find.BAD, _('This folder is not there any more.'), p)
def text(a):
    has = lambda n: n in a; after = lambda n, o=None: a[a.index(n) + 1] if n in a and a.index(n) + 1 < len(a) else o; to = after('--to') or (after('--repair') if has('--repair') and not str(after('--repair', '--')).startswith('--') else None)
    s = Setup(after('--folder') or (Path(to) if has('--prepare') and to else folder_first()), to, has('--here') or has('--prepare'), has('--repair')); s.with_update = build.needs_update(game) or not has('--update-no'); s.shaders = not has('--no-shaders'); flag = after('--stop-file'); stop = (lambda: os.path.exists(flag)) if flag else (lambda: False); s.look(stop=stop); said = {k: after('--' + k) or next((x.partition('=')[2] for x in a if x.startswith(f'--{k}=')), '') for k in ('game', 'rpcs3', 'system', 'update', 'extra')}; given(s, said)
    if has('--look'): print(json.dumps(say_lines(s.found, s), ensure_ascii=False, indent=1)); return 0
    last = [None]; launcher = has('--prepare')
    def tell(step, share, detail, left):
        if launcher:
            if last[0] != (k := (step, int(share * 500))): last[0] = k; print(f'progress {share:.3f} {_(STEPS.get(step, ""))}' + (f': {detail}' if detail else ''), flush=True)
            return
        if last[0] != (k := (step, int(share * 50))): last[0] = k; print(f'{share * 100:5.1f} %  {step:9} {detail}' + ('' if left is None else f'   {left:.0f} s left'), flush=True)
    try:
        if w := cannot(): raise build.No(w)
        if w := desk.another_game(s.to(), game): raise build.No(w)     # before anything is brought
        if has('--download') and (m := s.missing()): s.get(m, tell, stop); s.look(stop=stop); given(s, {k: p for k, p in said.items() if k not in m})      # the look forgets what was said; what was just brought counts
        lacks = s.lacks()
        if lacks: print(json.dumps(say_lines(s.found, s), ensure_ascii=False, indent=1)); print('missing:', ', '.join(lacks)); return 3
        to = s.to_chosen = s.to()
        if w := desk.usable(to) or (desk.another_game(to, game) if launcher else desk.others_things(to, game)): raise build.No(w)
        if D.running(): raise build.No(_('{GAME} is running. Close it first.'))
        log.to = to; D.remember(to); log.open(to); log(about_device()[0]); t = time.time(); i = s.install(tell, stop, int(after('--jobs', 0)) or None); i.run(); log(f'installed in {time.time() - t:.0f} s')
        if has('--no-steam') or launcher: D.write_entry(to)
        elif 1: D.menu(to); print(D.steam(to) or 'in Steam')
        if i.left: print(i.left_words())
        print(f'installed into {to} in {time.time() - t:.0f} s'); return 0
    except build.No as e: log(f'No: {e}'); print(e); return 1
    except (ps3.Stopped, KeyboardInterrupt): log('stopped'); print('stopped'); return 2
def new_version_as_text(a):
    to = Path(a[a.index('--to') + 1]) if '--to' in a else BIN.parent
    try: s = newer.bring(to, lambda step, share, detail, left: print(f'{share * 100:5.1f} %  {detail}', flush=True), lambda: False)
    except build.No as e: print(e); return 1
    os.execve(str(s), [str(s), '--install', '--here', '--folder', str(s.parent.parent), '--to', str(to), '--no-steam'], desk.outside())
def main():
    a = sys.argv[1:]; os.umask(0o022)
    if a[:1] == ['--help']: print(__doc__); return 0
    if a[:1] == ['--where']:
        for d in D.finished()[:1]: sys.stdout.buffer.write(os.fsencode(str(d)) + b'\n'); return 0
        return 3
    if a[:1] == ['--ours']: return 3 if whose.whose(a[1], game) == whose.OTHER else 0      # for play.sh: is it this game that lies there?
    if a[:1] == ['--first-save']: saves and saves.first(a[1], a[2]); return 0
    if a[:2] == ['--new-version', 'raw']: code, b = newer.raw(); sys.stdout.buffer.write(b); sys.stdout.flush(); return code
    if a[:2] == ['--new-version', 'maker']: return newer.maker(*a[2:5])
    if BIN.parent.parent.name == 'unpacked' and '--to' in a and (w := desk.another_game(a[a.index('--to') + 1], game)): print(w); return 1
    if BIN.parent.parent.name == 'unpacked' and '--to' in a and not newer.hold(a[a.index('--to') + 1]): print(_('A setup is working on a new version already.')); return 1      # this is the setup of a new version, started by the one before
    if a[:1] == ['--new-version'] and '--text' in a: return new_version_as_text(a)
    if '--install' in a or '--look' in a or '--prepare' in a: return text(a)
    import pages; return pages.main(a)
def ended(*_): raise KeyboardInterrupt                                 # ended from outside (a launcher, the end of the session): the same as Ctrl+C, so that everything is put away
if __name__ == '__main__':
    import signal
    for k in (signal.SIGTERM, signal.SIGHUP): signal.signal(k, ended)
    try: sys.exit(main())
    except Exception: log(traceback.format_exc()); traceback.print_exc(); sys.exit(1)

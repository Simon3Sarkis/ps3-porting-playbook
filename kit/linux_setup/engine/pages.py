"""The pages of the setup and what their buttons do. The window (../window/main.cpp) draws them; long work runs on a thread of its own and is asked to stop.
  app.py [--folder F] [--to T] [--repair]
For tests: PORT_SCRIPT=FILE, a line each: page NAME (waits for it), press ID, key NAME, pad NAME, click ID, snap FILE, size W H, point X Y, wait SECONDS, close"""
import json, os, queue, shutil, signal, subprocess, sys, threading, time, traceback
from pathlib import Path
import app, build, desk, find, game, newer, picker, ps3, rpcs3
from app import BIN, D, Setup, log
from words import _, size
def minutes(s):
    if s is None: return ''
    if s < 60: return _('less than a minute left')
    m = round(s / 60); return _('about {m} minutes left', m=m) if m > 1 else _('about a minute left')
from app import STEPS
class Window:
    def __init__(self):
        env = desk.outside(); base = BIN / 'files'
        if desk.gaming_mode(): env['PORT_FULL'] = '1'
        self.p = subprocess.Popen([str(BIN / 'window'), _('{GAME} Setup'), str(base / 'gamecontrollerdb.txt'), game.PROGRAM + '-setup', str(base / 'icon.png')], stdin=subprocess.PIPE, stdout=subprocess.PIPE, env=env); self.q = queue.Queue(); self.size = None; threading.Thread(target=self.read, daemon=True).start()
    def read(self):
        for l in self.p.stdout:
            try: self.q.put(json.loads(l))
            except ValueError: pass
        self.q.put(dict(gone=1))
    def send(self, d):
        try: self.p.stdin.write((json.dumps(d) + '\n').encode()); self.p.stdin.flush()
        except (BrokenPipeError, ValueError, OSError): pass
    def close(self):
        try: self.p.stdin.close(); self.p.wait(3)
        except (OSError, subprocess.TimeoutExpired): self.p.kill()
class Pages:
    def __init__(self, a):
        after = lambda n: a[a.index(n) + 1] if n in a and a.index(n) + 1 < len(a) and not a[a.index(n) + 1].startswith('--') else None; self.installed = (BIN.parent / 'start.sh').is_file(); to = after('--to') or (str(BIN.parent) if self.installed else None)
        self.s = Setup(after('--folder') or app.folder_first(), to, repair='--repair' in a); self.w = Window(); self.page = ''; self.task = None; self.flag = False; self.shown = None; self.to_steam = D.can_steam(); self.modern = True; self.asked = False; self.over = False; self.play = False; self.leave = False; self.hand = ''; self.note = ''; self.awake = None; self.newer = '--new-version' in a; self.now = '--now' in a; self.goes = None; self.go_on = False
    # ---- showing
    def show(self, name, items, buttons=(), back='', sub='', focus='', title=None, **k):
        d = dict(page=name, title=(title or game.TITLE).upper(), sub=sub, items=items, buttons=[dict(id=i, text=t.upper(), main=m, on=o) for i, t, m, o in buttons], back=back, focus=focus, words=dict(choose=_('CHOOSE'), back=_('BACK'))) | k; self.page = name
        if d != self.shown: self.shown = d; self.w.send(d)
    def row(self, i, l, name, act='', ok_text=None):
        where = ''
        if l.at and l.state in (find.OK, find.WARN): p = Path(l.at); where = p.relative_to(self.s.folder).as_posix() if self.s.folder in p.parents else desk.shown(p) if p != self.s.folder else ''
        word = getattr(l, 'word', '') or (_('found') if l.state in (find.OK, find.WARN) else _('cannot be used') if l.state == find.BAD else _('missing')); return dict(t='row', id=i, state=l.state, name=f'{name}: {word}'.upper(), where=where, text=l.text, more=l.more, act=act.upper())
    def main_page(self):
        s, f = self.s, self.s.found; I = s.install(); lacks = I.lacks(); old = I.had; over = old.get('version'); missing = s.missing(); R = []; have = I.have_disc()
        def line(k, name, extra=''):
            l = f[k]
            if k == 'game' and not l and have: l = find.Line(find.OK, _('Already installed.'), None)
            if k in ('rpcs3', 'system') and not l and k not in lacks: l = find.Line(find.OK, _('This part is installed already.') if over or have else _('What it would unlock is unlocked already.'), word=_('not needed'))
            if k == 'update':
                if not s.with_update: l = find.Line(find.NONE, _('Installed without the update, as it came on the disc.'), None, word=_('not wanted'), more= f['update'].text if f['update'].state == find.BAD else game.UPDATE_HELP())
                elif not l and I.have('data/game/update/'): l = find.Line(find.OK, _('Already installed.'), None)
            if k == 'extra' and not l and I.has_kept(): l = find.Line(find.OK, _('Added already.'), None)
            R.append(self.row(k, l, name + extra, _('Get it') if k in ('rpcs3', 'system') and k in lacks and k in missing else _('Change')))
        line('game', _('Game')); line('rpcs3', 'RPCS3'); line('system', _('PS3 system software'))
        if game.UPDATE: line('update', _('Update {v}', v=game.UPDATE), '' if build.needs_update(game) else ' (' + _('optional') + ')')
        else: R.append(self.row('', find.Line(find.OK, _('The game works without one. There is nothing to get.'), word=_('not needed')), _('Update {v}', v='').strip()))      # not _('Update'): that is what the button does
        if getattr(game, 'EXTRA', None): line('extra', game.EXTRA['title'](), ' (' + _('optional') + ')')
        to = s.to(); need, free = I.need(), build.free(to); bad = D.not_here(to) or ('' if free > need else _('There is not enough room: {n} are needed, {f} are free.', n=size(need), f=size(free))); no = app.cannot()
        R.append(dict(t='row', id='to', state='bad' if bad else '', name=(_('Up to date here') if over == game.VERSION else _('Brings version {v} up to date', v=over) if over else _('Installs here')).upper(), where=f'{desk.label(to)[:1].upper() + desk.label(to)[1:]}, {desk.shown(to)}', text=bad or _('Needs {n}, {f} are free.', n=size(need), f=size(free)) + (' ' + _('Saved games and settings stay.') if over else ''), more='', act=_('Change').upper()))
        R.append(dict(t='row', id='folder', state='', name=_('Your files').upper(), where=desk.shown(s.folder), text=f.get('note') or _('Put your copy of the game, RPCS3 and PS3UPDAT.PUP into this folder, in any order. The setup finds them by itself.') if lacks else _('All of them were found by the setup.'), more='', act=_('Other folder').upper()))
        if not over and not s.old and not (to / build.NEW).exists():      # a new installation: up to three other places, one press each; "Change" leads to every other
            for k, p in enumerate(D.places()):
                if sum(str(x.get('id')).startswith('place') for x in R) == 3: break
                q = D.place(p)
                if q != to and not desk.usable(p) and build.free(p) > need: R.insert(next(i for i, x in enumerate(R) if x.get('id') == 'folder'), dict(t='item', id=f'place{k}', text=_('Install into {p} instead', p=desk.shown(q)), right=_('{f} are free', f=size(build.free(p)))))
        self.asked = bool(getattr(game, 'CLASSIC', None)) and not (to / 'player/settings.ini').exists()      # which controls the game begins with: only where no settings are
        if self.asked: R.insert(next(i for i, x in enumerate(R) if x.get('id') == 'to'), dict(t='check', id='modern', on=self.modern, text=_('Modern controls: aim with L2, fire with R2') if self.modern else _('Classic controls: every button as on the console')))      # above the place, so that it is seen without scrolling
        if self.to_steam: R.append(dict(t='check', id='steam', on=self.to_steam == 1, text=_('Add to the Steam library')))
        ready = not lacks and not bad and not no; text = _('Repair') if s.repair and over else _('Go on') if (to / build.NEW / 'done.json').is_file() else _('Update') if over and over != game.VERSION else _('Install again') if over else _('Install'); B = [('close', _('Close'), False, True)]; rest = bool(lacks) and not set(lacks) - set(missing) and not bad and not no      # rest: what is still missing the setup gets by itself
        if rest:
            for x in R:
                if x.get('id') in missing and x['state'] == find.NONE: x |= dict(text=_('Not here yet: the setup gets it by itself.') + (' ' + _('The game works without it.') if x['id'] == 'update' and not build.needs_update(game) else ''), more='')
        if over == game.VERSION and not s.repair: B.append(('repair', _('Repair'), False, True))
        B.append(('look', _('Look again'), False, True))
        if missing and not rest: B.append(('get', _('Get what is missing'), not ready, True))
        if over and self.playable(): B.append(('play', _('Play'), over == game.VERSION, True))
        B.append(('install', text, over != game.VERSION or s.repair, ready or rest)); what = ', '.join(dict(rpcs3='RPCS3', system=_('PS3 system software'), update=_('Update {v}', v=game.UPDATE)).get(k, k) for k in missing); parcels = size(sum(p['bytes'] for k in missing for p in game.PARCELS[k])) if missing else ''
        sub = no or self.note or bad or (_('Everything is here.') if ready else _('Your game was found. The setup gets the rest by itself: {l} ({n}).', l=what, n=parcels) if rest else _('Only your copy of the game is needed (.iso or folder): lay it beside this download, or choose it. The setup gets the rest by itself.') if 'game' in lacks else _('Something is still missing: see the lines without a green sign.')); self.go_on = False; self.show('main', R, B, 'close', sub, 'install' if (ready or rest) and over != game.VERSION else 'play' if over and self.playable() else 'get' if missing else 'look')
    def playable(self): return D.installed_at(self.s.to()) and (self.s.to() / build.LIST).is_file() and (self.s.to() / game.CODE).is_file() and (self.s.to() / 'start.sh').is_file()
    def ask(self, name, text, buttons, back, sub='', items=()): self.show(name, [dict(t='text', text=t, big=i == 0) for i, t in enumerate(text)] + list(items), buttons, back, sub, buttons[-1][0])
    # ---- work on a thread
    def start(self, name, f, then):
        self.flag = False
        def go():
            try: r = ('ok', f())
            except ps3.Stopped: r = ('stopped', None)
            except build.No as e: log(f'No: {e}'); r = ('no', str(e))
            except Exception as e: log(traceback.format_exc()); r = ('no', _('Something went wrong that this setup does not know: {e}', e=f'{type(e).__name__}: {e}'[:300]))
            self.w.q.put(dict(done=name, how=r[0], what=r[1]))
        self.then = then; self.task = threading.Thread(target=go, daemon=True); self.task.start()
    def stop(self): return self.flag
    def look(self, note=''):
        self.note = note; self.show('look', [dict(t='row', id='', state='busy', name=_('Looking through your files').upper(), text=desk.shown(self.s.folder), more='', act='')], [('stop', _('Stop'), False, True)], 'stop'); last = [0]
        def tell(where, n):
            if time.time() - last[0] > .15: last[0] = time.time(); self.w.q.put(dict(tell=1, where=where, n=n))
        def then(how, what):
            if self.s.found is None: self.s.found = dict(game=find.Line(more=game.WHAT_TO_BRING(), text=_('{GAME} was not found here.')), rpcs3=find.Line(text=_('RPCS3 was not found.')), system=find.Line(text=_('The PS3 system software was not found.')), update=find.Line(text=_('Update {v} was not found.', v=game.UPDATE)) if game.UPDATE else None, extra=find.Line(text=_('Not found here. The game is installed without it.')) if getattr(game, 'EXTRA', None) else None, note='')
            if how == 'no': self.note = what
            if self.go_on:
                self.go_on = False
                if how == 'ok' and not self.note and not self.s.lacks() and not D.running() and not D.not_here(self.s.to()) and self.s.install().need() < build.free(self.s.to()): self.install(); return      # the player has pressed INSTALL already
            if self.now and self.s.is_update() and not D.not_here(self.s.to()) and not self.s.lacks() and not D.running(): self.now = False; self.install(); return      # out of "Check for updates": the player has agreed already
            self.main_page()
        self.start('look', lambda: self.s.look(tell, self.stop), then)
    def progress(self, title, m):
        s = m['step']; I = [dict(t='text', text=title, big=1), dict(t='bar', done=m['share'], text=f'{int(m["share"] * 100)} %', right=minutes(m['left'])), dict(t='text', text=(_(STEPS[s]) if s in STEPS else '') + (('  ' if s in STEPS else '') + m['detail'] if m['detail'] else ''))]
        if self.plan:
            names = [n for n in STEPS if self.plan.get(n)]; k = names.index(s) if s in names else -1
            for i, n in enumerate(names): I.append(dict(t='row', id='', state='ok' if i < k else 'busy' if i == k else 'none', name=_(STEPS[n]).upper(), text='', more='', act=''))
        self.show('work', I, [('stop', _('Stop'), False, True)], 'stop', self.sub)
    # ---- a newer version of the port (newer.py). The player has said yes in the game; the new version's own setup goes on from here (--now)
    def bring_newer(self):
        self.title = _('Getting the new version of {GAME}'); self.sub = _('It can be stopped. Saved games and settings stay.'); self.work = None; self.keep_awake(True)
        def then(how, what):
            self.keep_awake(False)
            if how == 'ok': self.goes = what; self.over = True; return
            self.newer = False; T = [_('The update was not installed'), _('Stopped.') if how == 'stopped' else what, _('Your game is as it was.')]; self.ask('done', T, [('close', _('Close'), False, True), ('play', _('Play'), True, True)], 'close')
        self.start('newer', lambda: newer.bring(self.s.to(), self.tell, self.stop), then); self.progress(self.title, dict(step='get', share=0, detail='', left=None))
    def ask_stop(self): self.ask('stop?', [_('Stop now?'), _('What is done stays. The next time it goes on from here.')], [('goon', _('Go on'), False, True), ('stopnow', _('Stop'), True, True)], 'goon')
    def install(self):
        s = self.s; to = s.to_chosen = s.to()                              # from now on this place and no other
        if bad := D.not_here(to): s.to_chosen = None; self.note = bad; self.main_page(); return
        if D.running(): self.main_page(); self.note = _('{GAME} is running. Close it first.'); self.main_page(); return
        log.to = to; log.open(to); log(app.about_device()[0]); I = s.install(self.tell, self.stop); self.plan = None; self.work = I; self.sub = _('It can be stopped and goes on from there. Keep the device on power.') if desk.deck() else _('It can be stopped and goes on from there.'); self.title = _('Repairing {GAME}') if s.repair and build.listed(to) else _('Installing {GAME}'); t = time.time(); self.keep_awake(True)
        D.remember(to)
        def go():
            self.left = ''; I.run(); self.left = I.left_words(); log(f'installed in {time.time() - t:.0f} s')
        def then(how, what):
            self.keep_awake(False); s.repair = False
            if how == 'stopped': self.note = _('Stopped. It goes on from there when you press the button again.'); self.look(self.note); return
            if how == 'no': self.failed(what); return
            self.finished()
        self.start('install', go, then); self.progress(self.title, dict(step='rpcs3', share=0, detail='', left=None))
    def tell(self, step, share, detail, left): self.w.q.put(dict(tell=2, step=step, share=share, detail=detail, left=left))
    def keep_awake(self, on):                                          # a Deck that nobody touches would go to sleep in the middle
        if on and shutil.which('systemd-inhibit') and not self.awake:
            try: self.awake = subprocess.Popen(['systemd-inhibit', '--what=idle:sleep', f'--who={game.TITLE}', '--why=Setup', '--mode=block', 'sleep', '7200'], stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=desk.outside(), start_new_session=True)
            except OSError: pass
        elif not on and self.awake:
            try: os.killpg(self.awake.pid, signal.SIGTERM); self.awake.wait(3)
            except (OSError, subprocess.TimeoutExpired): pass
            self.awake = None
    def failed(self, what): self.ask('failed', [_('It did not work'), what, _('Nothing of your files was changed. What is done stays: the next time it goes on from there.')], [('close', _('Close'), False, True), ('again', _('Back'), True, True)], 'again')
    def finished(self):
        s = self.s; to = s.to(); D.menu(to); hand = ''
        if self.asked and not self.modern: D.classic(to)
        if self.to_steam == 1:
            self.show('work', [dict(t='row', id='', state='busy', name=_('Adding it to Steam').upper(), text='', more='', act='')]); hand = D.steam(to)
        else: D.write_entry(to)
        b = s.saves_there()
        if b:
            x = b[0]; self.save = b; self.hand = hand; story = '' if x.story < 0 else ', ' + _('story {n} %', n=x.story)
            self.ask('save?', [_('Take your saved game along?'), _('Your RPCS3 has a saved game of {GAME}: {d}{s}. It is copied, nothing is changed there.', d=x.day(), s=story)], [('nosave', _('Start fresh'), False, True), ('takesave', _('Take it along'), True, True)], 'nosave'); return
        self.done(hand)
    def done(self, hand):
        to = self.s.to(); T = [_('{GAME} is installed'), _('It is in {p}.', p=desk.shown(to))]
        if self.to_steam == 1 and not hand: T.append(_('It is in your Steam library now, under "Non-Steam".'))
        elif hand: T.append(_('It is in the menu of your desktop, under Games.') + ' ' + hand)
        else: T.append(_('It is in the menu of your desktop, under Games.'))
        if self.left: T.append(self.left)
        T.append(_('What you had put into the folder is not needed for playing. Keep your copy of the game for a repair.')); brought = self.s.folder / 'Downloaded'; B = [('close', _('Close'), False, True), ('play', _('Play'), True, True)]; items = []
        if (brought / 'downloaded by the setup.txt').is_file(): items = [dict(t='item', id='tidy', text=_('Delete what the setup has downloaded'), right=size(sum(p.stat().st_size for p in brought.iterdir() if p.is_file())))]
        self.ask('done', T, B, 'close', items=items)
    # ---- getting what is missing
    only = None                                                       # one part, by GET IT in its line
    def part_page(self, k):
        l = self.s.found[k]; p = game.PARCELS[k][0]; self.only = [k]; self.ask('part', [l.text, l.more or _('from {s}', s=p['source'])], [('main', _('Back'), False, True), ('p:choose', _('Choose a file'), False, True), ('p:get', f"{_('Get it')} ({size(p['bytes'])})", True, True)], 'main')
    def get_page(self):
        what = self.only or self.s.missing(); I = [dict(t='text', text=_('These files come from their makers, only when you press DOWNLOAD:'), big=0)]
        for k in what:
            P = game.PARCELS[k]; n = P[0]['what'] if len(P) == 1 else _('Update {v}', v=game.UPDATE); I.append(dict(t='row', id='', state='', name=n.upper(), text=_('from {s}', s=P[0]['source']) + f', {size(sum(p["bytes"] for p in P))}', more='', act=''))
        I.append(dict(t='text', dim=1, text=_('RPCS3 is free software (GPL). The system software and the update are Sony\'s; Sony\'s terms of use apply to them. The game itself is never downloaded: you need your own copy.'))); self.show('get', I, [('main', _('Back'), False, True), ('download', _('Download and install') if self.go_on else _('Download'), True, bool(what))], 'main', '', 'download')
    def download(self):
        what = self.only or self.s.missing(); self.plan = None; self.title = _('Getting what is missing'); self.sub = ''; self.start('get', lambda: self.s.get(what, self.tell, self.stop), lambda how, w: (setattr(self, 'go_on', self.go_on and how == 'ok'), self.look(w if how == 'no' else _('Stopped. It goes on from there when you press the button again.') if how == 'stopped' else ''))); self.progress(self.title, dict(step='get', share=0, detail='', left=None))
    # ---- choosing
    def words(self, why): return dict(folder=_('In which folder are your files?'), to=_('Where shall the game go?'), game=_('Choose your copy of the game: an .iso, or the folder that holds PS3_GAME'), rpcs3=_('Choose RPCS3 for Linux (.AppImage)'), system=_('Choose the PS3 system software (PS3UPDAT.PUP)'), update=_('Choose the folder with the update'), extra=_('Choose the folder with all of it'))[why]
    def choose(self, at, why, folder=None):                            # with the desktop's own window, where there is one; else the setup's own page
        if not picker.there() or self.no_picker: self.browse(at, why); return
        if why == 'game' and folder is None: self.ask('kind', [_('What is your copy of the game?'), game.WHAT_TO_BRING()], [('main', _('Back'), False, True), ('kind:folder', _('A folder'), False, True), ('kind:image', _('A disc image (.iso)'), True, True)], 'main'); return
        folder = folder if folder is not None else why in ('folder', 'to', 'update', 'extra'); at = Path(at)
        while not at.is_dir(): at = at.parent
        self.at, self.why = at, why; self.show('picking', [dict(t='row', id='', state='busy', name=_('Choose in the other window').upper(), text=self.words(why), more='', act='')], [('main', _('Back'), False, True), ('own', _('Choose here instead'), False, True)], 'main'); self.asked = object(); mine = self.asked
        def go():
            try: r = ('ok', picker.choose(self.words(why), folder, at, '' if folder else dict(game='*.iso', rpcs3='*.AppImage', system='').get(why, '')))
            except picker.Missing: r = ('none', None)
            except Exception as e: log(traceback.format_exc()); r = ('none', None)
            self.w.q.put(dict(picked=r, of=mine))
        threading.Thread(target=go, daemon=True).start()
    def picked(self, r):
        if self.page != 'picking': return                              # the player has gone on without it
        if r[0] == 'none': self.no_picker = True; log('no window of the desktop for files'); self.browse(self.at, self.why)
        elif r[1] is None: self.main_page()
        else:
            self.take(r[1])
            if self.page == 'picking': self.main_page()
    def browse(self, at, why):                                         # why: folder (where the files are), to (where it goes), game, rpcs3, system, update
        at = Path(at)
        while not at.is_dir(): at = at.parent
        self.at, self.why = at, why; I = []; self.places = [desk.HOME, *desk.cards()]; self.list = []
        def add(text, p, right=''): self.list.append(p); I.append(dict(t='item', id=f'go{len(self.list) - 1}', text=text, right=right))
        if at != Path('/'): add('..  ' + _('one folder up'), at.parent)
        for p in self.places:
            if p != at: add('> ' + desk.label(p)[:1].upper() + desk.label(p)[1:], p, desk.shown(p))
        try: E = sorted((e for e in os.scandir(at) if not e.name.startswith('.')), key=lambda e: (not e.is_dir(), e.name.lower()))
        except OSError: E = []
        fits = dict(game=('.iso',), rpcs3=('.appimage',), system=('.pup', '.prx', '.sprx'), update=('.pkg',), extra=('.pkg', '.rap', '.elf')).get(why, ())
        for e in E[:600]:
            try:
                if e.is_dir(): add(e.name + '/', Path(e.path))
                elif e.name.lower().endswith(fits) and fits: add(e.name, Path(e.path), size(e.stat().st_size))
            except OSError: pass
        T = self.words(why)
        self.show('browse:' + str(at), I, [('main', _('Back'), False, True), ('take', _('Install here') if why == 'to' else _('This folder'), True, why not in ('rpcs3', 'system'))], 'main', f'{T}\n{desk.shown(at)}', 'go0' if self.list else 'take')
    def take(self, p):
        s = self.s; p = Path(p); why = self.why
        if why == 'folder': s.folder = p; s.found = None; self.look(); return
        if why == 'to':
            d = p if p.name.startswith(game.FOLDER) or D.installed_at(p) else D.place(p); bad = desk.another_game(p, game) or D.not_here(d)
            if bad and self.page == 'picking': self.note = bad; self.main_page(); self.note = ''; return
            if bad: self.show(self.page, self.shown['items'], [('main', _('Back'), False, True), ('take', _('Install here'), True, True)], 'main', bad, 'go0'); return
            s.to_chosen = d; self.main_page(); return
        l = app.one(why, p)
        if why == 'update': s.with_update = bool(l) or build.needs_update(game)
        s.found[why] = l; s.hand[why] = p; self.note = ''; self.main_page()
    def update_page(self):
        u = self.s.found['update']; self.ask('update', [_('Update {v}', v=game.UPDATE), u.text or '', game.UPDATE_HELP()], [('main', _('Back'), False, True), ('u:choose', _('Choose a folder'), False, True), *([] if build.needs_update(game) or self.s.install().had.get('game') == game.UPDATE else [('u:no', _('Without the update'), False, True)]), ('u:yes', _('With the update'), True, True)], 'main')
    # ---- the player
    def press(self, i):
        s = self.s; page = self.page
        if i in ('goon', 'stopnow') and page != 'stop?': return         # the work has ended while the question stood there
        if i == 'close':
            if self.task and self.task.is_alive():
                if page == 'work': self.ask_stop(); return
                self.flag = self.leave = True; self.show('work', [dict(t='row', id='', state='busy', name=_('Stopping').upper(), text='', more='', act='')]); return      # it ends when the work has ended
            self.over = True
        elif i == 'stop':
            if page == 'work' and getattr(self, 'work', None) is not None: self.ask_stop()
            else: self.flag = True
        elif i == 'stopnow': self.flag = True; self.show('work', [dict(t='row', id='', state='busy', name=_('Stopping').upper(), text='', more='', act='')])
        elif i == 'goon': self.page = 'work'; self.last and self.progress(self.title, self.last)
        elif i in ('main', 'again'): self.go_on = False; self.only = None; self.look() if page == 'failed' else self.main_page()
        elif i == 'look': self.look()
        elif i == 'install':
            if s.lacks(): self.go_on = True; self.only = None; self.get_page()
            elif s.install().had.get('version') == game.VERSION and not s.repair: self.ask('again?', [_('Install once more?'), _('This version is installed already. Repair reads every file and makes only what is damaged; it is quicker.')], [('main', _('Back'), False, True), ('install!', _('Install again'), False, True), ('repair', _('Repair'), True, True)], 'main')
            else: self.install()
        elif i == 'install!': self.install()
        elif i == 'repair': s.repair = True; self.install()
        elif i == 'get': self.only = None; self.go_on = False; self.get_page()
        elif i == 'download': self.download()
        elif i in ('rpcs3', 'system') and i in s.lacks() and i in s.missing(): self.part_page(i)
        elif i == 'p:get': self.go_on = False; self.get_page()
        elif i == 'p:choose' and self.only: k = self.only[0]; self.only = None; self.choose(s.folder, k)
        elif i == 'play': self.play = self.over = True
        elif i == 'modern': self.modern = not self.modern; self.main_page()
        elif i == 'steam': self.to_steam = 2 if self.to_steam == 1 else 1; self.main_page()
        elif i in ('folder', 'to', 'game', 'rpcs3', 'system', 'extra'): self.choose(s.folder if i != 'to' else s.to().parent, i)
        elif i == 'update': self.update_page()
        elif i == 'u:choose': self.choose(s.folder, 'update')
        elif i.startswith('kind:'): self.choose(s.folder, 'game', i == 'kind:folder')
        elif i == 'own': self.browse(self.at, self.why)
        elif i.startswith('place') and i[5:].isdigit(): P = D.places(); k = int(i[5:]); k < len(P) and setattr(s, 'to_chosen', D.place(P[k])); self.main_page()
        elif i == 'u:no': s.with_update = False; self.main_page()
        elif i == 'u:yes': s.with_update = True; self.main_page()
        elif i.startswith('go') and i[2:].isdigit():
            p = self.list[int(i[2:])]; self.browse(p, self.why) if p.is_dir() else self.take(p)
        elif i == 'take': self.take(self.at)
        elif i in ('takesave', 'nosave'):
            if i == 'takesave':
                try: s.bring(*self.save)
                except OSError as e: log(f'saved game: {e}')
            self.done(self.hand)
        elif i == 'tidy':
            import fetch
            fetch.take_away(s.folder / 'Downloaded'); self.done(self.hand)
    def script(self, f):
        def put(d): self.w.q.put(d)
        for l in Path(f).read_text('utf8').splitlines():
            a, _x, b = l.strip().partition(' ')
            if not a or a[0] == '#': continue
            if a == 'page':
                t = time.time()
                while not self.page.startswith(b) and time.time() - t < float(os.environ.get('PORT_SCRIPT_WAIT', '60')): time.sleep(.05)
                print(f'{"page" if self.page.startswith(b) else "NOT THERE:"} {b}' + ('' if self.page.startswith(b) else f', but {self.page}'), flush=True); time.sleep(.2)
            elif a == 'wait': time.sleep(float(b))
            elif a == 'snap': self.snap = None; self.w.send(dict(snap=b)); t = time.time(); [time.sleep(.05) for _i in range(200) if self.snap is None]; print('snap', b, flush=True)
            elif a in ('key', 'pad', 'click', 'family'): self.w.send({a: b}); time.sleep(.25)
            elif a in ('size', 'point'): self.w.send({a: [float(x) for x in b.split()]}); time.sleep(.3)
            elif a == 'press': put(dict(press=b)); time.sleep(.2)
            elif a == 'state': print(json.dumps(self.shown, ensure_ascii=False), flush=True)
            elif a == 'close': put(dict(close=1)); time.sleep(.3)
    def no_window(self):
        t = _('The window cannot be opened: this desktop has neither X11 nor XWayland, and the game needs one of them too. Install XWayland, or use setup.sh --install in a terminal.'); print(t, file=sys.stderr)
        for c in (['kdialog', '--error', t], ['zenity', '--error', '--text', t], ['notify-send', game.TITLE, t]):
            if shutil.which(c[0]): subprocess.run(c, env=desk.outside(), stderr=subprocess.DEVNULL); break
    def run(self):
        self.last = None; self.plan = None; self.work = None; self.no_picker = False; self.asked = None; self.title = self.sub = ''
        if f := os.environ.get('PORT_SCRIPT'): threading.Thread(target=self.script, args=(f,), daemon=True).start()
        if self.newer: self.bring_newer()
        else: self.look()
        while not self.over:
            e = self.w.q.get()
            if 'gone' in e:
                if self.task and self.task.is_alive(): self.flag = True; self.task.join(60)      # the window was ended from outside
                if not self.w.size: self.no_window(); return 1
                break
            if 'ready' in e: self.w.size = e['ready']
            if e.get('tell') == 1 and self.page == 'look': self.show('look', [dict(t='row', id='', state='busy', name=_('Looking through your files').upper(), text=desk.shown(e['where']), more='', act='')], [('stop', _('Stop'), False, True)], 'stop')
            elif e.get('tell') == 2:
                while not self.w.q.empty() and self.w.q.queue[0].get('tell') == 2: e = self.w.q.get()
                self.last = e
                if self.work is not None and self.work.__dict__.get('plan'): self.plan = self.work.plan
                if self.page == 'work' and not self.flag: self.progress(self.title, e)
            elif 'done' in e:
                self.task.join(); then = self.then; self.task = None
                if self.leave: self.over = True; break
                if e['done'] == 'install': self.work = None
                then(e['how'], e['what'])
            elif 'snapped' in e or 'no' in e:
                self.snap = e
                if 'no' in e: print('NO', e['no'], flush=True)
            elif 'picked' in e: e['of'] is self.asked and self.picked(e['picked'])
            elif 'close' in e: self.press('close')
            elif 'press' in e: self.press(e['press'])
        self.keep_awake(False); self.w.close(); return 0
    def ended(self):                                                   # by the session or somebody else (app.ended): the work is stopped as by its button, so that it puts everything away
        for k in (signal.SIGTERM, signal.SIGHUP, signal.SIGINT): signal.signal(k, signal.SIG_IGN)
        self.flag = True; self.task and self.task.join(30); self.w.close()
def main(a):
    p = Pages(a)
    try: r = p.run()
    except KeyboardInterrupt: p.ended(); log('ended from outside'); return 2
    finally: p.keep_awake(False)
    if p.goes: os.execve(str(p.goes), [str(p.goes), '--folder', str(p.goes.parent.parent), '--to', str(p.s.to()), '--now'], desk.outside())
    if p.play:                                                         # the game takes the place of the setup: started from Steam, Steam goes on counting it as the same
        newer.let_go(); s = str(p.s.to() / 'start.sh'); os.execve(s, [s], desk.outside())
    return r

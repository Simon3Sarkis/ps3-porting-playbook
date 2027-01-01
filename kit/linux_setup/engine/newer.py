"""Check for updates (rule 3.12): the port's own page is asked for its newest release; on the player's yes it is brought into the installation's folder "new version", compared with the checksum of the page, unpacked, and its own setup installs it over this one. Nothing about the player or the device is sent.
  setup.sh --new-version raw                 the page's answer as it is, for the game's menu (runtime/src/new_version.cpp reads it). Ends with 0, 10: no way there, 11: no public release, 12: too many questions
  setup.sh --new-version get [--text]        brings and installs it, with the window or as text. The player has said yes before"""
import fcntl, json, os, re, shutil, sys, tarfile, time, urllib.error, urllib.request
from pathlib import Path
import build, fetch, game, ps3, whose
from words import _, size
PAGE = getattr(game, 'PAGE', ''); ENDING = '-Linux-x64.tar.gz'
def folder(to): return Path(to) / 'new version'
_lock = None
def hold(to):                                                          # from the download until the new setup has ended, also through the change from one program to the other: start.sh starts no game meanwhile and tidies nothing away
    global _lock
    if _lock is not None: return True
    d = folder(to); d.mkdir(parents=True, exist_ok=True); n = os.environ.get('PORT_UPDATE_LOCK', '')
    if n.isdigit():
        try:
            if os.path.samestat(os.fstat(int(n)), os.stat(d / 'lock')): _lock = int(n); return True
        except OSError: pass
    f = os.open(d / 'lock', os.O_RDWR | os.O_CREAT, 0o644)
    try: fcntl.flock(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
    except OSError: os.close(f); return False
    os.set_inheritable(f, True); os.environ['PORT_UPDATE_LOCK'] = str(f); _lock = f; return True
def let_go():                                                          # before the game takes the place of the setup
    global _lock
    if _lock is not None: os.close(_lock); _lock = None
    os.environ.pop('PORT_UPDATE_LOCK', None)
def raw():
    if not PAGE: return 11, b''
    u = f'https://api.github.com/repos/{PAGE}/releases/latest'; t = os.environ.get('PORT_FETCH_FROM', ''); t = t if t.startswith('http://127.0.0.1:') else ''
    try:
        with urllib.request.urlopen(urllib.request.Request(t + 'latest.json' if t else u, headers={'User-Agent': 'setup/1.0', 'Accept': 'application/vnd.github+json'}), timeout=10, context=None if t else fetch.context()) as r: return 0, r.read(2_000_001)
    except urllib.error.HTTPError as e: return {404: 11, 403: 12, 429: 12}.get(e.code, 10), b''
    except (OSError, ValueError): return 10, b''
def maker(address, size, part):
    """setup.sh --new-version maker ADDRESS BYTES FILE     one file of a graphics card maker's own project on GitHub, which the player has asked for in the game (runtime/src/upscale_fetch.cpp, which knows the right checksum and looks at it). Says how much has come. Ends with 0, 10: no way there, 13: cannot be written, 14: not that file"""
    t = os.environ.get('PORT_FETCH_FROM', ''); t = t.rstrip('/') + '/' if t.startswith('http://127.0.0.1:') else ''; size = int(size); have = 0; said = 0.0
    if not re.fullmatch(r'[A-Za-z0-9_-]+(?:/[A-Za-z0-9_.-]+)+', address) or '..' in address: return 14
    try: o = open(part, 'wb')
    except OSError: return 13
    with o:
        try:
            with urllib.request.urlopen(urllib.request.Request((t or 'https://raw.githubusercontent.com/') + address, headers={'User-Agent': 'upscaler-files'}), timeout=20, context=None if t else fetch.context()) as r:
                while b := r.read(1 << 16):
                    have += len(b)
                    if have > size: return 14
                    try: o.write(b)
                    except OSError: return 13
                    if time.time() - said > .25: said = time.time(); print(have, flush=True)
        except BrokenPipeError: os._exit(15)                           # the player has stopped it
        except (OSError, ValueError): return 10
    try: print(have, flush=True)
    except BrokenPipeError: os._exit(15)
    return 0 if have == size else 10
number = lambda v: tuple(int(x) for x in v.split('.')) + (0,) * (6 - v.count('.'))
def read(b):                                                           # -> dict(version, url, file, bytes, sha256, what) or None: only what is wholly right counts, as in new_version.cpp
    try:
        j = json.loads(b.decode('utf8')); v = re.fullmatch(r'[vV]?(\d+(?:\.\d+){1,5})', j['tag_name'])[1]
        if j.get('draft') or j.get('prerelease'): return None
        for a in j['assets']:
            if not a['name'].endswith(ENDING) or not re.fullmatch(r'[\w. -]+', a['name']): continue
            s = re.fullmatch(r'sha256:([0-9a-f]{64})', a['digest'])[1]
            if not a['browser_download_url'].startswith(f'https://github.com/{PAGE}/releases/download/') or not 1000 < a['size'] < 4e9: return None
            return dict(version=v, url=a['browser_download_url'], file=a['name'], bytes=int(a['size']), sha256=s, what=_('Version {v}', v=v))
    except (ValueError, KeyError, TypeError, AttributeError, UnicodeDecodeError): pass
    return None
def without_us(b):                                                     # a newer release that has no file for Linux: said so, and nothing else is wrong
    try: j = json.loads(b.decode('utf8')); v = re.fullmatch(r'[vV]?(\d+(?:\.\d+){1,5})', j['tag_name'])[1]; return v if number(v) > number(game.VERSION) and not any(a['name'].endswith(ENDING) for a in j['assets']) else ''
    except (ValueError, KeyError, TypeError, AttributeError, UnicodeDecodeError): return ''
def bring(to, tell, stop):                                             # -> the new setup.sh. tell(step, share, detail, left)
    if whose.whose(to, game) == whose.OTHER: raise build.No(build.another())
    if not hold(to): raise build.No(_('A setup is working on a new version already.'))
    code, b = raw(); r = read(b) if not code else None
    if not code and not r and (v := without_us(b)): raise build.No(_('Version {v} is there, but not for Linux yet. Nothing was changed.', v=v))
    if code or not r: raise build.No({10: _('The page cannot be reached. Is there a connection to the internet?'), 11: _('There is no public release of this port yet.'), 12: _('The page has had too many questions for the moment. Try again in an hour.')}.get(code, _("The page's answer was not understood. Nothing was changed.")))
    if number(r['version']) <= number(game.VERSION): raise build.No(_('This is the newest version.'))
    d = folder(to); room = int(os.environ.get('PORT_TEST_ROOM') or build.free(to))
    if room < r['bytes'] * 6: raise build.No(_('There is not enough room: the update needs {n}. Nothing was changed.', n=size(r['bytes'] * 6)))
    for p in d.glob('*.part') if d.is_dir() else ():
        if p.name != r['file'] + '.part': p.unlink()
    try: f = fetch.fetch(r, d, lambda have, speed: tell('get', .9 * have / r['bytes'], f'{r["what"]}: {size(have)} / {size(r["bytes"])}, {speed / 1e6:.1f} MB/s', (r['bytes'] - have) / max(1e4, speed)), stop)
    except fetch.Failed as e: raise build.No({'no_net': _('The page cannot be reached. Is there a connection to the internet?'), 'full': _('The drive is full. Nothing was changed.'), 'wrong': _('What came was not the right file. Nothing was kept, and your game is as it was.')}.get(str(e), _('The download broke off. Try again: it goes on where it was. Your game is as it was.')))
    u = d / 'unpacked'; shutil.rmtree(u, ignore_errors=True); u.mkdir(); tell('get', .92, _('Unpacking it'), None)
    try:
        with tarfile.open(f, 'r:gz') as t:
            for m in t:
                if stop(): raise ps3.Stopped
                t.extract(m, u, filter='data')
    except (tarfile.TarError, OSError, EOFError) as e: shutil.rmtree(u, ignore_errors=True); raise build.No(_('The download could not be unpacked. Is the drive full? Nothing of your game was changed.')) from e
    except ps3.Stopped: shutil.rmtree(u, ignore_errors=True); raise
    finally: f.unlink(missing_ok=True); (d / fetch.LIST).unlink(missing_ok=True)
    S = list(u.glob('*/setup/setup.sh')); G = S[0].parent / 'game/game.py' if len(S) == 1 else None
    if len(list(u.iterdir())) != 1 or not G or not G.is_file() or f"'{r['version']}'" not in G.read_text('utf8'): shutil.rmtree(u, ignore_errors=True); raise build.No(_("The page's answer was not understood. Nothing was changed."))
    return S[0]

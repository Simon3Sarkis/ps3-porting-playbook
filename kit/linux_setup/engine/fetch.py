"""What the player does not have, downloaded after their click and never before: from the makers' own addresses, checked by size and SHA-256 before anything is done with it. Stopped: FILE.part stays and is gone on with."""
import hashlib, os, ssl, time, urllib.error, urllib.request
from pathlib import Path
import ps3
class Failed(Exception): pass                                          # why: no_net, gone, other, full, wrong, broken
LIST = 'downloaded by the setup.txt'                                   # beside the files: which ones are ours to take away again
def context():                                                         # each Linux keeps the certificates of the internet somewhere else, and the Python we bring looks in one place only
    c = ssl.create_default_context()
    for f in ('/etc/ssl/certs/ca-certificates.crt', '/etc/pki/tls/certs/ca-bundle.crt', '/etc/ssl/ca-bundle.pem', '/etc/ssl/cert.pem', '/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem'):
        if os.path.isfile(f):
            try: c.load_verify_locations(f); break
            except (ssl.SSLError, OSError): pass
    return c
def right(p, parcel, stop=lambda: False):
    def step(n):
        if stop(): raise ps3.Stopped
    return p.is_file() and p.stat().st_size == parcel['bytes'] and ps3.digest(p, 'sha256', step) == parcel['sha256']
def fetch(parcel, folder, step=lambda have, speed: None, stop=lambda: False, tries=4, patience=30):
    """parcel: what, url, file, bytes, sha256. Gives the finished file"""
    folder = Path(folder); folder.mkdir(parents=True, exist_ok=True); to = folder / parcel['file']; part = folder / (parcel['file'] + '.part'); url = parcel['url']; test = os.environ.get('PORT_FETCH_FROM', '')
    if test.startswith('http://127.0.0.1:'): url = test + parcel['file']      # tests: the same files from this device; the sums stay
    if right(to, parcel, stop): return to
    why = 'broken'; begun = time.time(); moved = 0
    for k in range(tries):
        have = part.stat().st_size if part.is_file() else 0
        if have >= parcel['bytes']:
            if have > parcel['bytes'] or not right(part, parcel, stop): part.unlink(); have = 0
        if have < parcel['bytes']:
            try:
                q = urllib.request.Request(url, headers={'User-Agent': 'setup/1.0', **({'Range': f'bytes={have}-'} if have else {})})
                with urllib.request.urlopen(q, timeout=patience, context=context() if url.startswith('https') else None) as r, open(part, 'ab' if r.status == 206 else 'wb') as f:
                    if r.status != 206: have = 0
                    n = r.headers.get('Content-Length')
                    if n and int(n) + have != parcel['bytes']: raise Failed('other')
                    while b := r.read(1 << 16):
                        if stop(): raise ps3.Stopped
                        have += len(b); moved += len(b)
                        if have > parcel['bytes']: raise Failed('other')
                        f.write(b); step(have, moved / max(.5, time.time() - begun))
            except urllib.error.HTTPError as e:
                if e.code == 416: part.unlink(missing_ok=True); why = 'broken'
                elif e.code in (403, 404, 410): raise Failed('gone') from e
                else: why = 'broken'
            except Failed: part.unlink(missing_ok=True); raise
            except urllib.error.URLError: why = 'no_net'
            except OSError as e:
                if e.errno in (28, 122): raise Failed('full') from e
                why = 'broken'
        if part.is_file() and part.stat().st_size == parcel['bytes']:
            if right(part, parcel, stop):
                os.replace(part, to)
                with open(folder / LIST, 'a', encoding='utf8') as f: f.write(to.name + '\n')
                return to
            part.unlink(); why = 'wrong'
        for _i in range(5 * (1 << k) if tries > 1 else 0):
            if stop(): raise ps3.Stopped
            time.sleep(.1 if patience < 30 else .2)
    raise Failed(why)
def take_away(folder):                                                 # what we have brought, and the folder when it is empty then
    folder = Path(folder)
    try: names = (folder / LIST).read_text('utf8').splitlines()
    except OSError: return
    for n in names:
        if n and n == os.path.basename(n) and n not in ('.', '..'): (folder / n).unlink(missing_ok=True)
    (folder / LIST).unlink(missing_ok=True)
    try: folder.rmdir()
    except OSError: pass

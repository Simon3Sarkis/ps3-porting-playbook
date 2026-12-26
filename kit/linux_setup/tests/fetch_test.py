"""fetch_test.py     the downloads, from a small server on this device that breaks off, sends the wrong thing or nothing. Some seconds, no internet"""
import hashlib, http.server, os, shutil, sys, tempfile, threading, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'engine')); import fetch, ps3
DATA = bytes(range(256)) * 4000; how = ['good']; asked = []
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        r = self.headers.get('Range'); asked.append((r, dict(self.headers))); w = how[0] if len(how) == 1 else how.pop(0); b = DATA; at = 0
        if w == 'gone': self.send_error(404); return
        if w == 'busy': self.send_error(503); return
        if w == 'other': b = DATA + b'more'
        if w == 'wrong': b = DATA[:-1] + b'?'
        if r and w != 'norange': at = int(r[6:-1]); self.send_response(206); self.send_header('Content-Range', f'bytes {at}-{len(b) - 1}/{len(b)}')
        else: self.send_response(200)
        self.send_header('Content-Length', str(len(b) - at)); self.end_headers()
        try: self.wfile.write(b[at:at + 300000] if w == 'break' else b[at:]); self.wfile.flush()
        except OSError: pass
        self.close_connection = True
s = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); threading.Thread(target=s.serve_forever, daemon=True).start(); os.environ['PORT_FETCH_FROM'] = f'http://127.0.0.1:{s.server_port}/'; R = Path(tempfile.mkdtemp(prefix='fetch ')); n = bad = 0
P = dict(what='A thing', url='https://nowhere.invalid/x', file='thing.bin', bytes=len(DATA), sha256=hashlib.sha256(DATA).hexdigest())
def ok(what, x, more=''):
    global n, bad
    n += 1
    if not x: bad += 1; print('WRONG', what, more)
def get(name, *w, **k):
    how[:] = w; asked.clear()
    try: p = fetch.fetch(P, R / name, patience=5, **k); return p.read_bytes() == DATA
    except fetch.Failed as e: return str(e)
ok('good', get('a', 'good') is True and not (R / 'a/thing.bin.part').exists()); ok('nothing about the player goes out', set(asked[0][1]) <= {'Accept-Encoding', 'Host', 'User-Agent', 'Connection'} and asked[0][1]['User-Agent'] == 'setup/1.0', asked[0]); ok('there already: nobody is asked', get('a', 'gone') is True and not asked)
ok('broken off three times', get('b', 'break', 'break', 'break', 'good') is True and asked[1][0] == 'bytes=300000-' and asked[3][0] == 'bytes=900000-', [a[0] for a in asked]); ok('a server that begins anew', get('c', 'break', 'norange') is True); ok('busy, then good', get('d', 'busy', 'good') is True)
ok('gone', get('e', 'gone') == 'gone'); ok('another file', get('f', 'other') == 'other' and not list((R / 'f').glob('*'))); ok('the wrong sum', get('g', 'wrong') == 'wrong' and not (R / 'g/thing.bin').exists() and not (R / 'g/thing.bin.part').exists())
(R / 'h').mkdir(); (R / 'h/thing.bin.part').write_bytes(b'?' * 1000); ok('a bad beginning is thrown away', get('h', 'good') is True); k = [0]
def stop(): k[0] += 1; return k[0] > 3
try: get('i', 'good', stop=stop); ok('stopped', False)
except ps3.Stopped: ok('stopped: what came stays', 0 < (R / 'i/thing.bin.part').stat().st_size < len(DATA)); ok('and is gone on with', get('i', 'good') is True and asked[0][0])
(R / 'a/mine.txt').write_text('of the player'); fetch.take_away(R / 'a'); ok('taken away, the player\'s stays', [p.name for p in (R / 'a').iterdir()] == ['mine.txt']); fetch.take_away(R / 'b'); ok('an empty folder goes', not (R / 'b').exists())
os.environ['PORT_FETCH_FROM'] = 'http://127.0.0.1:9/'; ok('no net', get('j', 'good', tries=2) == 'no_net'); shutil.rmtree(R); print(n, 'checked,', bad, 'wrong'); sys.exit(bool(bad))

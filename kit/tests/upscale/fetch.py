"""python fetch.py EXE FILES: the download against a server on this PC. FILES: a folder with fsr-4.1.2, dlss-310.9.16, xess-3.0.2 and the makers' files in them. Nothing goes to the internet"""
import http.server, subprocess, sys, tempfile, threading, time
from pathlib import Path
EXE, SRC = sys.argv[1], Path(sys.argv[2]); mode = 'right'; asked = []
class H(http.server.BaseHTTPRequestHandler):
    def log_message(s, *a): pass
    def do_GET(s):
        asked.append((s.path, s.headers.get('User-Agent'), dict(s.headers))); n = s.path.rsplit('/', 1)[1]; k = 'fsr-4.1.2' if 'FidelityFX' in s.path else 'dlss-310.9.16' if 'DLSS' in s.path else 'xess-3.0.2'; p = SRC / k / n; big = n.endswith('.dll')
        if mode == 'missing' and big or not p.exists(): s.send_response(404); s.end_headers(); return
        if mode == 'moved' and big: s.send_response(302); s.send_header('Location', '/elsewhere/' + n); s.end_headers(); return
        d = bytearray(p.read_bytes())
        if big and mode == 'changed': d[len(d) // 2] ^= 1
        if big and mode == 'longer': d += b'x' * 5000
        s.send_response(200); s.send_header('Content-Length', str(len(d))); s.end_headers()
        try:
            for i in range(0, len(d), 1 << 18):
                s.wfile.write(d[i:i + (1 << 18)]); mode == 'stop' and time.sleep(.02)
                if big and mode == 'cut' and i > len(d) // 3: s.wfile.flush(); s.connection.close(); return
        except OSError: pass
S = http.server.ThreadingHTTPServer(('127.0.0.1', 0), H); threading.Thread(target=S.serve_forever, daemon=True).start(); bad = 0
want = {'right': 'end: done -', 'changed': 'end: failed wrong', 'longer': 'end: failed wrong', 'cut': 'end: failed net', 'missing': 'end: failed net', 'moved': 'end: failed net', 'stop': 'end: stopped -', 'no': 'end: stopped -'}
for maker, folder in ((2, 'fsr-4.1.2'), (3, 'dlss-310.9.16'), (4, 'xess-3.0.2')):
    for mode, end in want.items():
        if maker != 3 and mode not in ('right', 'changed'): continue
        with tempfile.TemporaryDirectory() as t:
            home = Path(t) / 'a folder' / 'upscalers'; (home / folder).mkdir(parents=True); (home / folder / 'mine.txt').write_text('stays'); asked.clear(); r = subprocess.run([EXE, str(S.server_port), mode, str(maker), str(home)], capture_output=True, text=True, timeout=120); there = {p.name: p.stat().st_size for p in (home / folder).iterdir()}
            src = {p.name: p.stat().st_size for p in (SRC / folder).iterdir() if p.is_file() and not p.name.startswith('dlss_connect')} if mode == 'right' else {}; ok = end in r.stdout and there == {**src, 'mine.txt': 5} and 'meanwhile: refused' in r.stdout and all(u == 'upscaler-files' for _, u, _ in asked) and ('for the next start' in r.stdout) == (mode == 'right') and (mode != 'no' or not any('.dll' in p for p, *_ in asked)) and not any('elsewhere' in p for p, *_ in asked)
            bad += not ok; print('right' if ok else 'WRONG', folder, mode, r.stdout.strip().split('\n')[-1], sorted(there) if not ok else '', '' if ok else r.stdout + r.stderr, flush=True)
with tempfile.TemporaryDirectory() as t:                                # the program ends in the middle of a download: the next one takes away what is there, and nothing else
    home = Path(t) / 'upscalers'; d = home / 'dlss-310.9.16'; d.mkdir(parents=True); (d / 'mine.txt').write_text('stays'); mode = 'stop'; left = []
    for what in ('die', 'look'): r = subprocess.run([EXE, str(S.server_port), what, '3', str(home)], capture_output=True, text=True, timeout=120); left.append(sorted(p.name for p in d.iterdir()))
    ok = len(left[0]) > 2 and left[1] == ['mine.txt'] and 'nothing here' in r.stdout; bad += not ok; print('right' if ok else 'WRONG', 'ended in the middle', left if not ok else '', '' if ok else r.stdout + r.stderr)
print(f'{bad} wrong'); sys.exit(bad > 0)

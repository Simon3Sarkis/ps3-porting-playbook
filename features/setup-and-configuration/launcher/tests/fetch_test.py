"""The setup's downloads against a server on this PC that behaves badly:  python launcher/tests/fetch_test.py FETCH_TEST.exe OUT [RPCS3.7z PS3UPDAT.PUP FOLDER_WITH_THE_FIVE_PACKAGES] [--mutate]
Nothing goes to the internet. The way the server behaves is the first part of the address: good, cut, norange, wrongrange, larger, endless, changed, missing, broken, silent, slow, real.
--serve PORT ...: only the server, for the whole setup with TMX_FETCH_FROM=http://127.0.0.1:PORT/real/"""
import http.server, re, socketserver, subprocess, sys, threading, time
from pathlib import Path
FILES = {}; SEEN = {}                                                 # name -> bytes or path; (way, name) -> how often it was asked for
def made():                                                           # the same bytes as in fetch_test.cpp
    b = bytearray(3000000); x = 7
    for i in range(len(b)): x = (x * 1664525 + 1013904223) & 0xFFFFFFFF; b[i] = x >> 24
    return bytes(b)
class Server(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'
    def log_message(s, *a): pass
    def do_GET(s):
        way, _, name = s.path.strip('/').partition('/'); n = SEEN[way, name] = SEEN.get((way, name), 0) + 1; data = FILES.get(name); s.close_connection = True
        if way == 'silent': time.sleep(120); return
        if way == 'broken': s.send_response(503); s.send_header('Content-Length', '0'); s.end_headers(); return
        if way == 'missing' or data is None: s.send_response(404); s.send_header('Content-Length', '0'); s.end_headers(); return
        if isinstance(data, Path): data = data.read_bytes()
        if way == 'larger': data += b'x'
        if way == 'changed': data = data[:99] + bytes([data[99] ^ 1]) + data[100:]
        size = len(data); m = re.fullmatch(r'bytes=(\d+)-', s.headers.get('Range', '')); at = int(m[1]) if m else 0; code = 206 if m else 200
        if way == 'norange': at, code = 0, 200
        if at >= size: s.send_response(416); s.send_header('Content-Length', '0'); s.end_headers(); return
        at += way == 'wrongrange' and code == 206                      # it really goes on one byte further
        s.send_response(code)
        if code == 206: s.send_header('Content-Range', f'bytes {at}-{size - 1}/{size}')
        if way != 'endless': s.send_header('Content-Length', str(size - at))
        s.send_header('Connection', 'close'); s.end_headers(); part = data[at:]
        if way == 'cut' or way in ('norange', 'wrongrange') and n == 1: part = part[:size * 4 // 10]
        if way == 'endless': part += b'more' * 1000
        try:
            for i in range(0, len(part), 65536):
                s.wfile.write(part[i:i + 65536])
                if way == 'slow': time.sleep(.05)
            s.wfile.flush()
        except OSError: pass
class Many(socketserver.ThreadingMixIn, http.server.HTTPServer): daemon_threads = True; allow_reuse_address = True
def serve(real, port=0):
    FILES['made.bin'] = made()
    if real: FILES['rpcs3.7z'] = Path(real[0]); FILES['PS3UPDAT.PUP'] = Path(real[1]); [FILES.__setitem__(f'update_{v}.pkg', next(Path(real[2]).glob(f'*TWISTEDMETAL{v}*.pkg'))) for v in ('0101', '0102', '0104', '0105', '0106')]
    h = Many(('127.0.0.1', port), Server); threading.Thread(target=h.serve_forever, daemon=True).start(); return h.server_address[1]
if __name__ == '__main__':
    a = [x for x in sys.argv[1:] if not x.startswith('--')]
    if '--serve' in sys.argv: print(serve(a[1:], int(a[0])), flush=True); time.sleep(1e6)
    port = serve(a[2:]); sys.exit(subprocess.run([str(Path(a[0]).resolve()), str(Path(a[1]).resolve()), str(port), *a[2:]]).returncode)

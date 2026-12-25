"""The Linux half of the channel (a socket instead of a pipe):  python3 tests/trophies/channel_linux.py   on Linux, with g++. Late launcher, a break, words in pieces."""
import os, re, socket, subprocess, sys, tempfile, time
R = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../runtime/src'); D = tempfile.mkdtemp(); bad = 0
def need(ok, t):
    global bad; print('right' if ok else 'WRONG', t); bad += not ok
open(D + '/m.cpp', 'w').write('''#include "launcher_channel.h"
#include <cstdio>
#include <unistd.h>
using namespace tmx; int main() { if (!channel::start({ "ps3", "1.0.0", "", nullptr })) return 3; channel::trophy(7, true); channel::trophy(8, false); for (int i = 0; i < 1200; i++) { usleep(10000); if (channel::shows_messages()) { static bool once; if (!once) { once = true; channel::trophy(9, false); puts("quiet"); fflush(stdout); } } } channel::stop(); }''')
subprocess.check_call(['g++', '-std=c++20', '-O1', '-I' + R, D + '/m.cpp', R + '/launcher_channel.cpp', '-o', D + '/m', '-pthread', '-w']); need(subprocess.run([D + '/m'], env={k: v for k, v in os.environ.items() if k != 'RL_SESSION'}).returncode == 3, 'without the launcher: nothing')
p = subprocess.Popen([D + '/m'], env=os.environ | {'RL_SESSION': D + '/s.sock'}, stdout=subprocess.PIPE, text=True); time.sleep(.3); s = socket.socket(socket.AF_UNIX); s.bind(D + '/s.sock'); s.listen(2); s.settimeout(6)
def lines(c, n):
    b = b''; c.settimeout(3)
    try:
        while b.count(b'\n') < n: b += c.recv(4096)
    except OSError: pass
    return [re.sub(r',"frame":\d+', '', l) for l in b.decode().splitlines()]
c, _ = s.accept(); v = lines(c, 3); need(v[1:] == ['{"t":"native","id":7,"earlier":true}', '{"t":"native","id":8}'] and '"hello"' in v[0], f'a late launcher hears all: {v}'); c.sendall(b'{"t":"qui'); time.sleep(.1); c.sendall(b'et"}\n{"t":"list"}\n'); v = lines(c, 2); need(sorted(v) == ['{"t":"list_ok","rules":0,"boards":0,"presence":false}', '{"t":"native","id":9}'], f'quiet and list: {v}'); c.close()
c, _ = s.accept(); v = lines(c, 4); need([x[-9:] for x in v[1:]] == ['ier":true}'[-9:], '","id":8}', '","id":9}'], f'after a break all again: {v}'); p.kill(); sys.exit(bool(bad))

"""DLSS on Linux without a graphics card: python3 linux_test.py FILES PORT_LINUX [EMPTY_FOLDER]     in a Linux (WSL too) with clang 20 and libc++. FILES: a folder with NVIDIA's files as upscale_files.cpp names them (for testing only, never in a package); PORT_LINUX: the folder of a game with game.py
The whole way of a player: the list, the download by the setup (a server here gives right, changed, longer, cut, missing and moved files), the connector made by the compiler, loading it"""
import http.server, os, subprocess, sys, tempfile, threading, time, shutil
from pathlib import Path
H=Path(__file__).resolve().parent; K=H.parents[1]; SRC=Path(sys.argv[1]).resolve(); GAME=Path(sys.argv[2]).resolve(); W=Path(sys.argv[3]).resolve() if len(sys.argv)>3 else Path(tempfile.mkdtemp()); W.mkdir(exist_ok=True)
L='/usr/lib/llvm-20/bin/clang++'; F=['-std=c++20','-O1','-g1','-fms-extensions','-fno-strict-aliasing','-stdlib=libc++','-march=haswell',f'-I{K}/runtime/linux/include',f'-I{K}/runtime/include',f'-I{K}/runtime/src',f'-I{K}/third_party','-w']
objs=[]; ps=[]
for s in [H/'linux_main.cpp']+[K/f'runtime/src/{n}.cpp' for n in ('upscale_files','upscale_fetch','upscale_build')]+[K/f'runtime/linux/{n}.cpp' for n in ('files','text','threads','locks','memory','clocks')]:
    o=W/(s.stem+'.o'); objs.append(str(o)); ps.append((s,subprocess.Popen([L,*F,'-c',str(s),'-o',str(o)],stderr=subprocess.PIPE,text=True)))
for s,p in ps:
    e=p.communicate()[1]
    if p.returncode: print(s,e[:2500]); sys.exit(1)
r=subprocess.run([L,'-stdlib=libc++','-static-libstdc++','-fuse-ld=/usr/lib/llvm-20/bin/ld.lld','-Wl,--gc-sections','-o',str(W/'con'),*objs,'-lpthread','-ldl','-lm'],capture_output=True,text=True)
if r.returncode: print(r.stderr[:4000]); sys.exit(1)
mode='right'; asked=[]
class S(http.server.BaseHTTPRequestHandler):
    def log_message(s,*a): pass
    def do_GET(s):
        asked.append((s.path,s.headers.get('User-Agent'))); n=s.path.rsplit('/',1)[1]; p=SRC/n; big='libnvidia' in n
        if mode=='missing' and big or not p.exists(): s.send_response(404); s.end_headers(); return
        if mode=='moved' and big: s.send_response(302); s.send_header('Location','http://127.0.0.1:1/'+n); s.end_headers(); return
        d=bytearray(p.read_bytes())
        if big and mode=='changed': d[len(d)//2]^=1
        if big and mode=='longer': d+=b'x'*5000
        s.send_response(200); s.send_header('Content-Length',str(len(d))); s.end_headers()
        try:
            for i in range(0,len(d),1<<18):
                s.wfile.write(d[i:i+(1<<18)]); mode=='stop' and time.sleep(.02)
                if big and mode=='cut' and i>len(d)//3: s.wfile.flush(); s.connection.close(); return
        except OSError: pass
V=http.server.ThreadingHTTPServer(('127.0.0.1',0),S); threading.Thread(target=V.serve_forever,daemon=True).start()
setup=W/'a player\'s setup'; shutil.rmtree(setup,ignore_errors=True); setup.mkdir(); (setup/'setup.sh').write_text('#!/bin/bash\nPYTHONPATH="%s" exec python3 -B -s "%s/linux_setup/engine/app.py" "$@"\n'%(GAME,K)); os.chmod(setup/'setup.sh',0o755); (setup/'llvm').symlink_to('/usr/lib/llvm-20')
env=dict(os.environ,PORT_SETUP=str(setup/'setup.sh'),PORT_FETCH_FROM=f'http://127.0.0.1:{V.server_port}'); bad=0
want={'right':'end: done -','changed':'end: failed wrong','longer':'end: failed wrong','cut':'end: failed net','missing':'end: failed net','moved':'end: failed net','stop':'end: stopped -','no':'end: stopped -'}
for mode,end in want.items():
    t=tempfile.mkdtemp(dir=W); home=Path(t)/'a folder é'/'upscalers'; (home/'dlss-310.9.16').mkdir(parents=True); (home/'dlss-310.9.16/mine.txt').write_text('stays'); asked.clear(); t0=time.time()
    r=subprocess.run([str(W/'con'),mode if mode in('stop','no') else 'right',str(home)],capture_output=True,text=True,env=env,timeout=90); there=sorted(p.name for p in (home/'dlss-310.9.16').iterdir())
    ok=end in r.stdout and 'refused' in r.stdout and (there==['mine.txt'] or mode=='right'); bad+=not ok; print('right' if ok else 'WRONG',mode,'%.1f s'%(time.time()-t0),r.stdout.strip().split('\n')[-1],there if not ok or mode=='right' else '',r.stdout+r.stderr if not ok or mode=='right' else '',flush=True)
    if mode=='right':
        print('agents',{a[1] for a in asked},len(asked),'files'); r=subprocess.run([str(W/'con'),'load',str(home)],capture_output=True,text=True,env=env,timeout=60); print(r.stdout,r.stderr,'code',r.returncode); so=home/'dlss-310.9.16/dlss_connect-2.so'; print(subprocess.run(['bash','-c','ls -la "$1"; readelf -d "$1" | head -12; nm -D --defined-only "$1"; nm -D -u "$1" | head -60',"x",str(so)],capture_output=True,text=True).stdout)
    shutil.rmtree(t,ignore_errors=True)
print(bad,'wrong')

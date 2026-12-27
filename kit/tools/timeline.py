"""timeline.py: what every thread of the console waits for, picture by picture (Tracy, https://github.com/wolfpld/tracy, version 0.15.1).
    python ../kit/tools/timeline.py build [JOBS]                  in the folder of the game: build/timeline/tmx.exe, a build of its own; the normal one is not touched
    python ../kit/tools/timeline.py record OUT.tracy [SECONDS]    while that program runs: takes so many seconds
    python ../kit/tools/timeline.py tell OUT.tracy                in words: the waits by thread and name, how often, how long, the longest
To look at it: tracy-profiler.exe OUT.tracy. For stutter: the longest waits and what the other threads did then; for a standstill: who waits and nobody ends it.
Tracy lies in PORT_TRACY, else in tools_apps/tracy of a folder above the kit (its programs, and client/ with its sources). The program listens on this PC only. It costs speed: never for numbers of speed, never in a release."""
import csv, io, os, subprocess, sys; from collections import defaultdict; from pathlib import Path
K = Path(__file__).resolve().parents[1]; T = Path(os.environ.get('PORT_TRACY') or next((p / 'tools_apps/tracy' for p in K.parents if (p / 'tools_apps/tracy').is_dir()), 'tracy'))
def tell(text, most=40):
    Z = defaultdict(list)
    for r in csv.DictReader(io.StringIO(text)): Z[(r.get('src_file') or r.get('thread', '?'), r['name'])].append((int(r['exec_time_ns']) / 1e6, int(r['ns_since_start']) / 1e9))
    L = sorted(Z.items(), key=lambda x: -sum(a for a, b in x[1])); print(f'{sum(map(len, Z.values()))} waits in {len({k[0] for k in Z})} threads'); print('   sum s    times   mean ms  longest ms  at s     thread, waits for')
    for (th, n), v in L[:most]: m = max(v); print(f'{sum(a for a, b in v) / 1000:8.2f} {len(v):8d} {sum(a for a, b in v) / len(v):9.3f} {m[0]:11.2f} {m[1]:8.2f}  {th}, {n}')
def main(a):
    if a[:1] == ['build']:
        if not (T / 'client/public/TracyClient.cpp').exists(): print('Tracy\'s sources are not in', T / 'client'); return 2
        f = f'-DTMX_TIMELINE -DTRACY_ENABLE -DTRACY_ON_DEMAND -DTRACY_ONLY_LOCALHOST -DTRACY_NO_BROADCAST -DTRACY_NO_SYSTEM_TRACING -I"{(T / "client/public").as_posix()}"'; return subprocess.call([sys.executable, str(K / 'tools/build_runtime.py'), *a[1:2]], env=dict(os.environ, TMX_OUT='build/timeline', TMX_FLAGS_MORE=f))
    if a[:1] == ['record'] and len(a) > 1: return subprocess.call([str(T / 'tracy-capture.exe'), '-a', '127.0.0.1', '-f', '-o', a[1], '-s', a[2] if len(a) > 2 else '5'])
    if a[:1] == ['tell'] and len(a) > 1: r = subprocess.run([str(T / 'tracy-csvexport.exe'), '-u', a[1]], capture_output=True, text=True, encoding='utf8', errors='replace'); print(r.stderr[:500], end=''); tell(r.stdout); return r.returncode
    print(__doc__); return 2
if __name__ == '__main__': sys.stdout.reconfigure(encoding='utf-8'); sys.exit(main(sys.argv[1:]))

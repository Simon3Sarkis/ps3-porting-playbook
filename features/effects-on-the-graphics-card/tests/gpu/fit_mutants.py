"""Planted mistakes in what joins the effects with the frame and in the sizes across and down: each must be found by a test.   python tests/gpu/fit_mutants.py [NUMBER ..]
Works on copies in build/tests/fit. Only mistakes that give a wrong picture: none can make a shader run on, wait for something that never comes, or reach outside an image."""
import os, shutil, subprocess, sys
from pathlib import Path
P = Path(__file__).resolve().parents[2]; W = P / 'build/tests/fit'; G = 'runtime/src/post_game.cpp'; S = 'runtime/src/surfaces.cpp'; A = ['tests/gpu/effects_a.py', 'game']; Z = ['tests/gpu/run.py', 'surfaces']
LIST = [
 (G, 'for (post::vec4& m : b.matrices) m.x *= w; }', '}', A), (G, 'part(b.corner00, a, d, k);', ';', A), (G, 'part(b.corner10, b.corner00, d, 1 / w);', ';', A), (G, 'b.speed.y *= time, b.speed.z *= time;', 'b.speed.y *= time;', A),
 (G, 'const bool wish = asked.on && !asked.given_up,', 'const bool wish = true,', A), (G, 'st.options.glow = asked.glow;', ';', A), (G, 'st.options.edges = asked.edges;', ';', A), (G, 'st.shown = post::all(f);', 'post::all(f);', A),
 (S, '&& !((s64)dx * kx % kOne)', '', Z), (S, 'p.x0 = across(r.x0); p.y0 = edge(r.y0);', 'p.x0 = edge(r.x0); p.y0 = edge(r.y0);', Z), (S, 'std::vector<Surface*> all = surfaces; store(all);', '', Z),
 (S, 'p.kx = kx; p.ky = ky;', 'p.kx = ky; p.ky = ky;', Z), (S, 'x = (float)kx / kOne * (s ?', 'x = (float)ky / kOne * (s ?', Z),
]
if os.environ.get('TMX_MAY_HANG') != '1': sys.exit('planted mistakes run on the real graphics card here, and others of that kind have reset it (22 December 2026): TMX_MAY_HANG=1 allows it, only if a frozen PC does not matter')
if W.exists(): shutil.rmtree(W)
for d in ('runtime', 'tests/gpu'): shutil.copytree(P / d, W / d)
e = dict(os.environ); e.setdefault('TMX_MATCH', str(P / 'build/capture/match')); keep = P / 'build/tests/effects_a'; (W / 'build/tests/effects_a').mkdir(parents=True)
for f in keep.glob('*.stages'): shutil.copy2(f, W / 'build/tests/effects_a')
for d in ('third_party', 'tools'): shutil.copytree(P / d, W / d) if (P / d).exists() else None
def go(c): return subprocess.run([sys.executable, *c], cwd=W, env=e, capture_output=True, text=True, errors='replace')
bad = 0
for c in (A, Z):
    if (r := go(c)).returncode: sys.exit(f'without a mistake {c} already fails:\n' + r.stdout[-1500:] + r.stderr[-500:])
for i, (f, old, new, test) in enumerate(LIST):
    if len(sys.argv) > 1 and str(i) not in sys.argv[1:]: continue
    p = W / f; t = p.read_text('utf8')
    if t.count(old) != 1: bad += 1; print(f'{i}: the place is there {t.count(old)} times: {old}'); continue
    p.write_text(t.replace(old, new), 'utf8', newline='\n'); r = go(test); p.write_text(t, 'utf8', newline='\n'); seen = [l for l in r.stdout.splitlines() if 'WRONG' in l or 'FAILED' in l or 'error:' in l]
    if not r.returncode: bad += 1
    print(f'{i}: ' + ('NOT FOUND' if not r.returncode else 'found') + f': {old[:60]} -> {new[:40]}   ' + (seen[0].strip()[:130] if seen else ''), flush=True)
print(f'{bad} mistakes were not found'); sys.exit(bad != 0)

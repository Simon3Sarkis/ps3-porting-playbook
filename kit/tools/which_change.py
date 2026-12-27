"""which_change.py: which recorded change of the kit broke it? Halves the list of versions, builds each one it asks for, runs the test, says the first bad one.
    python which_change.py GOOD BAD --work FOLDER --build "CMD" --test "CMD" [--times N] [--paths "runtime launcher"] [--keep]
GOOD, BAD: versions of kit_history (history.py list). {kit} in the commands is the folder with that version, {out} a folder for what is built and written there.
The test ends with 0 = good, 125 = cannot be said (then the neighbour is asked), anything else = bad. --times N: a rare fault; good only when all N were good.
--paths: only versions that changed something there. A version that does not build counts as "cannot be said". Both ends are tried first: without a good and a bad end the search would only find chance.
Everything it asked stands in FOLDER/asked.txt; a second start goes on from there. The kits it took out go again, the last one stays with --keep.
    python which_change.py --self-test"""
import os, shutil, subprocess, sys, time; from pathlib import Path
STORE = Path(os.environ.get('KIT_HISTORY') or next((p / 'kit_history' for p in Path(__file__).resolve().parents if (p / 'kit_history/store.git').is_dir()), Path(__file__).resolve().parents[1] / '.git/..')); STORE = STORE / 'store.git' if (STORE / 'store.git').is_dir() else STORE / '.git'      # the kit's history above it, KIT_HISTORY, or the repository in which it lies
def git(*a, store=None): r = subprocess.run(['git', f'--git-dir={store or STORE}', *a], capture_output=True); assert not r.returncode, r.stderr.decode('utf8', 'replace')[:400]; return r.stdout
def versions(good, bad, paths, store=None): return git('rev-list', '--reverse', '--first-parent', f'{good}..{bad}', *(['--', *paths] if paths else []), store=store).decode().split()
def take(v, to, store=None):
    import io, tarfile; shutil.rmtree(to, ignore_errors=True); to.mkdir(parents=True); tarfile.open(fileobj=io.BytesIO(git('archive', '--format=tar', v, store=store))).extractall(to, filter='data')
def search(L, ask):                                                    # L: versions, old to new; the last is bad, what lies before the first is good. Returns (first bad, those between that nobody can say)
    lo, hi, dumb = -1, len(L) - 1, set()
    while True:
        free = [i for i in range(lo + 1, hi) if i not in dumb]
        if not free: return L[hi], [L[i] for i in range(lo + 1, hi)]
        i = min(free, key=lambda k: abs(k - (lo + hi) / 2)); r = ask(L[i])
        if r == 'good': lo = i
        elif r == 'bad': hi = i
        else: dumb.add(i)
def main(a, store=None):
    opt = lambda n, d: a[a.index(n) + 1] if n in a else d; good, bad = a[:2]; W = Path(opt('--work', '')).resolve(); assert '--work' in a, 'where may it work? --work FOLDER'; W.mkdir(parents=True, exist_ok=True); build, test, times = opt('--build', ''), opt('--test', None), int(opt('--times', 1)); F = W / 'asked.txt'
    full = lambda v: git('rev-parse', v, store=store).decode().strip(); known = dict(l.split(' ', 2)[:2] for l in F.read_text('utf8').split('\n') if l) if F.exists() else {}; words = lambda v: git('log', '-1', '--format=%h %cd %s', '--date=format:%d.%m. %H:%M', v, store=store).decode('utf8').strip()
    def ask(v):
        if v in known: return known[v]
        K, O = W / 'kit', W / 'out'; take(v, K, store); O.mkdir(exist_ok=True); fill = lambda c: c.replace('{kit}', K.as_posix()).replace('{out}', O.as_posix()); t = time.time(); r, why = 'good', ''
        with open(W / f'{v[:7]}.log', 'wb') as log:
            if build and subprocess.call(fill(build), shell=True, cwd=W, stdout=log, stderr=subprocess.STDOUT): r, why = 'dumb', 'does not build'
            else:
                for i in range(times):
                    c = subprocess.call(fill(test), shell=True, cwd=W, stdout=log, stderr=subprocess.STDOUT)
                    if c: r, why = ('dumb', 'the test cannot say') if c == 125 else ('bad', f'try {i + 1} of {times}'); break
        known[v] = r; F.open('a', encoding='utf8').write(f'{v} {r} {why}\n'); print(f'{dict(good="good", bad="BAD ", dumb="?   ")[r]} {words(v)[:110]} {why} ({time.time() - t:.0f} s)', flush=True); return r
    try:
        g, b = full(good), full(bad); L = versions(g, b, opt('--paths', '').split(), store)
        if not L: print('no version between them has changed anything there'); return 2
        if ask(g) != 'good': print('the good end is not good: the fault is older, or the test sees something else'); return 2
        if ask(L[-1]) != 'bad': print('the bad end is not bad: the fault is not in the kit (the game\'s own files, the PC?), or it is rare: --times'); return 2
        v, dumb = search(L, ask); print(f'\nTHE FIRST BAD ONE of {len(L)}: {words(v)}'); [print('  or, not to be said:', words(d)) for d in dumb]; print(git('show', '--stat', '--format=', v, store=store).decode('utf8')[-900:]); return 0
    finally:
        if '--keep' not in a: shutil.rmtree(W / 'kit', ignore_errors=True)
def self_test():
    import tempfile; d = Path(tempfile.mkdtemp()); r = d / 'r'; r.mkdir(); G = lambda *a: subprocess.run(['git', '-c', 'user.name=t', '-c', 'user.email=t@localhost', *a], cwd=r, capture_output=True, check=True); G('init', '-q')
    for i in range(12): (r / 'n.txt').write_text(f'{i}'); (r / 'b.txt').write_text('no' if i == 5 else 'yes'); G('add', '.'); G('commit', '-qm', f'change {i}')
    s = r / '.git'; H = git('rev-list', '--reverse', 'HEAD', store=s).decode().split(); py = f'"{sys.executable}" -c '; T = py + '"import sys; n=int(open(r\'{kit}/n.txt\').read()); sys.exit(125 if n==4 else n>=7)"'; B = py + '"import sys; sys.exit(open(r\'{kit}/b.txt\').read()==\'no\')"'; import contextlib, io; o = io.StringIO()
    with contextlib.redirect_stdout(o): c = main([H[0], H[-1], '--work', str(d / 'w'), '--build', B, '--test', T], s); c2 = main([H[0], H[6], '--work', str(d / 'w2'), '--test', T], s); c3 = main([H[8], H[-1], '--work', str(d / 'w3'), '--test', T], s)
    ok = [c == 0, 'THE FIRST BAD ONE of 11: ' + H[7][:7] in o.getvalue(), c2 == 2, c3 == 2, not (d / 'w/kit').exists(), len((d / 'w/asked.txt').read_text().split('\n')) <= 8, search(list('abcdefg'), lambda v: 'dumb' if v in 'cd' else 'good' if v < 'c' else 'bad') == ('e', ['c', 'd'])]; print(f'{sum(ok)} of {len(ok)} right'); return not all(ok)
if __name__ == '__main__':
    sys.stdout.reconfigure(encoding='utf-8'); a = sys.argv[1:]; sys.exit(self_test() if '--self-test' in a else main(a) if len(a) > 5 else print(__doc__) or 2)

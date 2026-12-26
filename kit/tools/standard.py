"""The player standard as a list that nobody can forget: python standard.py new|missing|release GAME_FOLDER     (also --rules FILE, --self-test)
    python standard.py freeze GAME_FOLDER "THEIR WORDS, DATE"  |  thaw GAME_FOLDER
The rules are the numbered points in the sections of docs/PLAYER_STANDARD.md (3.10 = section 3, point 10). GAME_FOLDER/STANDARD.txt holds a line for each:
    3.10 | open | the look is still another game's                      # 1a2b3c4d
States: open; shown (by which test, or a person with the date); owner ("their words", date) = left out or put off by the person the port is for, nobody else. The sign at the end belongs to the text of the rule: a rule that was changed is open again until somebody has looked.
new: makes the list, or adds what is missing in it. missing: what is open. release: the same, and an error as long as something is open.
freeze: the round to the release begins, on the word of the person the port is for. Rules that are new or changed after it no longer hold this release up; they are listed for the first update. Faults are never frozen. thaw: the update begins, everything counts again."""
import hashlib, re, sys, tempfile
from pathlib import Path
RULES = next((p for p in (Path(__file__).resolve().parents[1] / 'docs/PLAYER_STANDARD.md', Path(__file__).resolve().parents[2] / 'PLAYER_STANDARD.md') if p.exists()), Path('PLAYER_STANDARD.md'))
def rules(text):                                                        # {'3.10': (first words, sign)}
    R = {}; sec = None; num = None; body = []
    def close():
        if sec and num: t = ' '.join(' '.join(body).split()); assert f'{sec}.{num}' not in R, f'{sec}.{num} stands there twice'; R[f'{sec}.{num}'] = (re.sub(r'[*`]', '', t), hashlib.sha256(t.encode()).hexdigest()[:8])
    for l in text.split('\n') + ['## end']:
        h = re.match(r'## (?:(\d+)\.)?', l); i = re.match(r'(\d+)\. (.*)', l)
        if h: close(); sec, num, body = h[1], None, []
        elif sec and sec != '8' and i: close(); num, body = i[1], [i[2]]
        elif num and l.startswith('|'): close(); num = None
        elif num: body.append(l)
    return R
def read(f):                                                            # {'3.10': (state, proof, sign)}, and lines that cannot be read
    D = {}; bad = []
    for l in f.read_text('utf8').split('\n') if f.exists() else []:
        if not l.strip() or l.startswith('#'): continue
        m = re.match(r'\s*(\d+\.\d+)\s*\|\s*(\w+)\s*\|(.*?)(?:#\s*([0-9a-f]{8}))?\s*$', l)
        if not m or m[2] not in ('open', 'shown', 'owner') or m[1] in D: bad.append(l.strip()[:120])
        else: D[m[1]] = (m[2], m[3].strip(), m[4] or '')
    return D, bad
def frozen(f):                                                          # (their words, {'3.10': sign at that time}) or None
    m = re.search(r'(?m)^# FROZEN (.*?) \| (\S+)$', f.read_text('utf8')) if f.exists() else None; return (m[1], dict(x.split('=') for x in m[2].split(','))) if m else None
def why_open(state, proof, sign, want):
    if state == 'open': return proof or 'open'
    if sign != want: return f'the rule was changed or is new to this line; it was "{state}: {proof[:60]}"'
    if state == 'owner' and not (re.search(r'["\u201c].+["\u201d]', proof) and re.search(r'\d', proof)): return "left out, but without their words and the date"
    if len(proof) < 4: return 'said to be shown, but not by what'
def missing(R, D): return [(k, R[k][0], w) for k in R for w in [why_open(*D[k], R[k][1]) if k in D else 'not in the list yet'] if w]
def new(R, D, f, ice=None):
    ice = ice or frozen(f); L = [*([f'# FROZEN {ice[0]} | ' + ','.join(f'{k}={v}' for k, v in ice[1].items())] if ice else []), '# What this game gives its player, rule by rule: docs/PLAYER_STANDARD.md of the kit. Made by kit/tools/standard.py; change state and proof, not number and sign.']
    for k, (t, sign) in R.items():
        st, pr, old = D.get(k, ('open', '', sign)); L += [f'# {t[:150]}', f'{k} | {st} | {pr}'.ljust(70) + f' # {old or sign}']
    f.write_text('\n'.join(L) + '\n', 'utf8', newline='\n')
def counts(R, ice): return {k: (R[k][0], ice[1][k]) for k in R if k in ice[1]} if ice else R      # frozen: the rules of that day, as they were
def later(R, ice): return [k for k in R if ice and ice[1].get(k) != R[k][1]]
def self_test():
    A = '## 1. A\n1. one\n   more\n2. two\n\n| t |\n## 3. B\n10. ten\n## 8. L\n1. no\n'; R = rules(A); f = Path(tempfile.mkdtemp()) / 'STANDARD.txt'; ok = [list(R) == ['1.1', '1.2', '3.10'], R['1.1'][0] == 'one more', len(missing(R, {})) == 3]
    new(R, {}, f, ('"go", 1.1.', {k: R[k][1] for k in R})); R2 = rules(A.replace('two', 'two new').replace('10. ten', '10. ten\n11. eleven')); ok += [frozen(f)[0] == '"go", 1.1.', later(R2, frozen(f)) == ['1.2', '3.11'], sorted(counts(R2, frozen(f))) == ['1.1', '1.2', '3.10'], counts(R2, frozen(f))['1.2'][1] == R['1.2'][1], later(R, None) == []]; new(R2, read(f)[0], f); ok += [bool(frozen(f))]; f.unlink()
    new(R, {}, f); D, b = read(f); ok += [frozen(f) is None]; ok += [not b, len(missing(R, D)) == 3]; good = {k: ('shown', 'test xy', R[k][1]) for k in R}; ok += [not missing(R, good), missing(R, good | {'1.2': ('owner', 'not needed', R['1.2'][1])}) != [], not missing(R, good | {'1.2': ('owner', '"leave it", 25.12.', R['1.2'][1])}), len(missing(R, good | {'1.1': ('shown', '', R['1.1'][1])})) == 1, len(missing(rules(A.replace('two', 'two and a half')), good)) == 1]
    new(R, good, f); ok += [read(f)[0] == good]; f.write_text('1.1 | done | x\n', 'utf8'); ok += [len(read(f)[1]) == 1]; print(f'{sum(ok)} of {len(ok)} right'); return not all(ok)
def main(a):
    sys.stdout.reconfigure(encoding='utf-8')
    if '--self-test' in a: return self_test()
    p = RULES
    if '--rules' in a: i = a.index('--rules'); p = Path(a[i + 1]); del a[i:i + 2]
    if len(a) != 2 + (a[:1] == ['freeze']) or a[0] not in ('new', 'missing', 'release', 'freeze', 'thaw') or not Path(a[1]).is_dir(): print(__doc__); return 2
    R = rules(p.read_text('utf8')); f = Path(a[1]) / 'STANDARD.txt'; D, bad = read(f)
    if a[0] == 'new':
        if bad: print('lines that cannot be read, nothing written:', *bad, sep='\n  '); return 1
        new(R, D, f); print(f'{f}: {len(R)} rules, {len(R) - len([k for k in R if k in D])} of them new in it'); return 0
    if a[0] == 'thaw': f.write_text(re.sub(r'(?m)^# FROZEN .*\n', '', f.read_text('utf8')), 'utf8', newline='\n'); print('everything counts again'); return 0
    if a[0] == 'freeze':
        if not (re.search(r'["\u201c].+["\u201d]', a[2]) and re.search(r'\d', a[2])) or '|' in a[2] or '\n' in a[2]: print('only with their words in quotation marks and the date'); return 2
        if frozen(f): print('frozen already:', frozen(f)[0]); return 1
        new(R, D, f, (a[2], {k: R[k][1] for k in R})); print(f'frozen with {len(R)} rules: what comes now is for the first update'); return 0
    ice = frozen(f); wait = later(R, ice); full = R; R = counts(R, ice); M = missing(R, D); [print(f'{k:5s} {t[:88]}{"..." if len(t) > 88 else ""}\n      -> {w}') for k, t, w in M]; [print('cannot be read:', b) for b in bad]
    if ice: print(f'Frozen: {ice[0]}. For the first update: ' + (', '.join(f'{k} {full[k][0][:50]}' for k in wait) or 'nothing yet'))
    print(f'{len(R) - len(M)} of {len(R)} rules done, {len(M)} open' + ('' if M or bad else ': ready')); return 1 if a[0] == 'release' and (M or bad) else 0
if __name__ == '__main__': sys.exit(main(sys.argv[1:]))

"""The table of the pages (launcher/src/options.cpp) against the game's settings (runtime/src/settings.cpp): python launcher/tests/settings_match.py
Every row that players see needs a setting of that name with the same default, which accepts each of its choices; every setting needs a row; texts fit their places. A second only, nothing is built. [controls] and [keys]: layer_test"""
import re, sys
from pathlib import Path
R = Path(__file__).resolve().parents[2]; bad = []; S = {}; rows = {}; quoted = r'"((?:[^"\\]|\\.)*)"'
for m in re.finditer(rf'^    \{{ "(\w+)", "(\w+)", "(TMX_\w+)", "([^"]*)", {quoted}, (\d), (-?[\d.]+), (-?[\d.]+) \}}', (R / 'runtime/src/settings.cpp').read_text('utf8'), re.M): S[m[1], m[2]] = m[4], m[5], int(m[6]), float(m[7]), float(m[8])
def fits(k, v):                                                       # as fits() in settings.cpp
    _, text, kind, low, high = S[k]
    if kind == 0: return v in ('0', '1')
    if kind == 1: return k[1] == 'fov_weapon' and v == 'auto' or low <= float(v) <= high
    if kind == 2: return bool(re.fullmatch(r'\d+x\d+', v))
    if kind == 4: a, _, b = v.partition(':'); return v == 'auto' or low <= float(a) / float(b) <= high
    if kind == 6: return True                                          # any text
    if kind == 5: return v in ('display', 'unlimited') or v.isdigit() and low <= int(v) <= high
    return f' {v},' in text[text.rfind(':') + 1:] + ','
own = Path('launcher/src/options.cpp'); table = own if own.exists() and own.resolve() != (R / own).resolve() else R / 'launcher/src/options.cpp'      # started in the folder of a game that has a table of its own: that one
for l in table.read_text('utf8').splitlines():
    m = re.match(rf'    \{{ "(\w+)", "(\w+)", "([^"]*)", {quoted}, "(\w+)", "(\w+)", "([^"]*)", (yes|no|layer|over), (live|start), (.*)', l)
    if not m or m[5] in ('controls', 'keys', 'mouse') or m[8] == 'no': continue
    key, k = m[1], (m[5], m[6]); rows[k] = key
    if k not in S: bad.append(f'{key}: there is no setting [{k[0]}] {k[1]}'); continue
    if S[k][0] != m[7]: bad.append(f'{key}: its default is {m[7]}, the game\'s {S[k][0]}')
    if len(m[4]) > 170: bad.append(f'{key}: its text has {len(m[4])} letters')
    for label, v, tip in re.findall(rf'\{{ {quoted}, "([^"]*)", {quoted} \}}', m[10]):
        if not fits(k, v): bad.append(f'{key}: the game refuses {v}')
        if len(label) > 40 or len(tip) > 170: bad.append(f'{key}: too long: {label} / {tip}')
hidden = ('picture', 'even_pace'), ('picture', 'sync_apart'),                                    # for the file only
for k in S:
    if k not in rows and table != own and k not in hidden: bad.append(f'[{k[0]}] {k[1]} is on no page')      # a game with a table of its own leaves out what it has not
    if not fits(k, S[k][0]): bad.append(f'[{k[0]}] {k[1]}: the game refuses its own default {S[k][0]}')
print('\n'.join(bad) or f'{len(S)} settings and {len(rows)} rows fit'); sys.exit(bool(bad) or len(S) < 10)

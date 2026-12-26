"""The setup's texts in the player's language. _('English {x}', x=..): the English text is the key; words_fr.json and words_es.json beside this file have the others, and those of the game (game/words_xx.json) are added.
{GAME} in any text is the name of the game. tests/words_test.py: none may be missing"""
import json, os, re
from pathlib import Path
TABLE = {}; GAME = {'GAME': 'the game'}
def language():
    if v := os.environ.get('PORT_LANGUAGE'): return v[:2]
    v = next((v for n in ('LC_ALL', 'LC_MESSAGES', 'LANG') if (v := os.environ.get(n))), 'en'); l = os.environ.get('LANGUAGE', '')
    return (l if l and not v.startswith(('C', 'POSIX')) else v)[:2]
def load(folders, title, l=None):
    TABLE.clear(); GAME['GAME'] = title
    for d in folders:
        f = Path(d) / f'words_{l or language()}.json'
        if f.is_file(): TABLE.update(json.loads(f.read_text('utf8')))
def _(text, /, **k): return re.sub(r'\{(\w+)\}', lambda m: str(k[m[1]]) if m[1] in k else GAME.get(m[1], m[0]), TABLE.get(text, text))
def size(n): return _('{n} GB', n=f'{n / 1e9:.1f}') if n >= 1e9 else _('{n} MB', n=max(1, round(n / 1e6)))

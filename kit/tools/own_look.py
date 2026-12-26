"""Does the game bring everything of its look itself, or does the player still see another game's?   python own_look.py [GAME_FOLDER]      python own_look.py test
PLAYER_STANDARD.md, 3.10. The folder is the one with game.txt in it. Prints what is borrowed or missing, one line for each, and ends with 1 if there is something: nothing is given to the person the port is for or to a player then.
launcher/build.py asks here at every build and refuses a release. For a game that shall have the kit's look the person the port is for has to say so: launcher/look/owner_said_yes.txt with their words and the date."""
import os, re, sys
from pathlib import Path
KIT = Path(__file__).resolve().parents[1]
PARTS = {                                                               # file of the game: what the player sees instead, the kit's file for it
    'launcher/look/look.h': ('settings program, performance display', 'launcher/overlay/style.h'), 'launcher/look/colours.h': ('messages over the game', None), 'launcher/look/cursor.h': ('mouse pointer (Windows\' plain arrow until then)', 'launcher/overlay/cursor.h'),
    'launcher/look/title.ttf': ('lettering', 'launcher/fonts/Anton-Regular.ttf'), 'launcher/look/title_licence.txt': ('licence of the lettering', None), 'launcher/config/config.rc': ('name and version of the settings program', 'launcher/config/config.rc')}
def said_yes(game): f = Path(game) / 'launcher/look/owner_said_yes.txt'; return f.exists() and bool(f.read_text('utf8', 'replace').strip())
def value(game, name): m = re.search(rf'^{name}\s*=\s*(.*?)\s*(?:;.*)?$', (Path(game) / 'game.txt').read_text('utf8'), re.M) if (Path(game) / 'game.txt').exists() else None; return m[1] if m else ''
def borrowed(game):
    game, out = Path(game), []; yes = said_yes(game)
    for f, (what, kits) in PARTS.items():
        if yes and f.startswith('launcher/look/'): continue
        if not (game / f).exists(): out.append(f'{f} is missing: {what}'); continue
        if kits and (KIT / kits).exists() and (game / f).read_bytes() == (KIT / kits).read_bytes(): out.append(f'{f} is a copy of the kit\'s: {what}')
    c, name = game / 'launcher/config/config.rc', value(game, 'program')
    if c.exists() and name and name not in c.read_text('utf8', 'replace'): out.append(f'launcher/config/config.rc does not name "{name}": it is another game\'s')
    icon = value(game, 'icon')
    if icon and not (game / 'launcher' / icon).exists(): out.append(f'launcher/{icon} is missing: the icon, from the person the port is for (1.6)')
    return out
def test():
    import tempfile; g = Path(tempfile.mkdtemp()); (g / 'game.txt').write_text('[game]\nprogram = My Game      ; the name\nicon = icon/game.ico\n'); ok = [len(borrowed(g)) == len(PARTS) + 1]
    for f in PARTS: (g / f).parent.mkdir(parents=True, exist_ok=True); (g / f).write_text(f'of My Game: {f}')
    (g / 'launcher/icon').mkdir(); (g / 'launcher/icon/game.ico').write_bytes(b'x'); ok.append(borrowed(g) == [])
    (g / 'launcher/look/cursor.h').write_bytes((KIT / 'launcher/overlay/cursor.h').read_bytes()); ok.append(len(borrowed(g)) == 1 and 'pointer' in borrowed(g)[0]); (g / 'launcher/look/cursor.h').unlink(); ok.append(len(borrowed(g)) == 1)
    (g / 'launcher/config/config.rc').write_text('Another Game'); ok.append(len(borrowed(g)) == 2); (g / 'launcher/look/owner_said_yes.txt').write_text(' \n'); ok.append(len(borrowed(g)) == 2); (g / 'launcher/look/owner_said_yes.txt').write_text('"yes", 26 December'); ok.append(len(borrowed(g)) == 1)
    print('own_look: ' + ('all right' if all(ok) else f'WRONG {ok}')); return 0 if all(ok) else 1
if __name__ == '__main__':
    if sys.argv[1:] == ['test']: sys.exit(test())
    L = borrowed(sys.argv[1] if len(sys.argv) > 1 else os.environ.get('PORT_GAME') or os.getcwd()); print('\n'.join(L) if L else 'the look is all this game\'s own'); sys.exit(1 if L else 0)

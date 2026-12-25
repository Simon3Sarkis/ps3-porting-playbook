"""Writes recomplauncher.json: python launcher/packaging/make_manifest.py OPTIONS.json [OUT.json]    in the folder of the game: its names come from game.txt    (OPTIONS.json: PROGRAM.exe --list-options OPTIONS.json)
The settings come from the port's own table, so RecompLauncher and the menus in the game always show the same rows. Checked by tests/check_manifest.py."""
import json, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import game_file, where; G = game_file.of(where.need_game()); U = G.update; short = lambda v: v[1:] if v[0] == '0' else v; program = G.game.program + '.exe'
in_words = lambda n: ('no one two three four five six seven eight nine ten eleven twelve'.split() + [str(n)] * n)[n]
rows = json.loads(Path(sys.argv[1]).read_text('utf-8')); here = where.GAME / 'launcher/packaging'; settings = []
for r in rows:
    key = f"{r['part']}/{r['name']}"
    if r['is_key']: continue
    settings.append({'id': r['key'], 'label': r['label'], 'help': r['help'], 'group': r['page'], 'choices': [{'label': v['label'], 'set': {key: v['value']}} for v in r['values']], 'defaults': {key: r['otherwise']}})
names = {'Return': 'Enter', 'Escape': 'Escape', 'Space': 'Space', 'LMB': 'Mouse1', 'RMB': 'Mouse2', 'MMB': 'Mouse3'}
settings.append({'id': 'keys', 'label': 'Keys', 'help': 'Keyboard and mouse. The buttons are those of the PlayStation controller.', 'group': 'Controls',
                 'bindings': {'separator': ', ', 'max': 2, 'actions': [{'label': r['label'], 'key': f"{r['part']}/{r['name']}"} for r in rows if r['is_key']], 'names': names}, 'defaults': {f"{r['part']}/{r['name']}": r['otherwise'] for r in rows if r['is_key']}})
groups = list(dict.fromkeys(s['group'] for s in settings))
m = {'$schema': 'https://recomplauncher.com/schema/recomplauncher.json', 'format': 1, 'name': f'{G.game.title} (PC port)',
     'inputs': [
         {'id': 'game', 'role': 'game', 'label': G.game.what_to_bring, 'help': 'A decrypted disc image (.iso), or the folder that holds PS3_GAME. A folder is used where it is.', 'formats': [{'type': 'folder'}, {'type': 'file', 'extensions': ['iso']}]},
         *([{'id': 'update', 'role': 'update', 'label': f'Update {short(U.version)}', 'help': f"RPCS3's folder, the folder {G.game.title_id} in its dev_hdd0/game, or a folder with the update's {in_words(len(U.package))} packages (.pkg, {short(U.package[0][0])} to {short(U.package[-1][0])}).", 'formats': [{'type': 'folder'}]}] if U else []),
         {'id': 'decrypt', 'role': 'other', 'label': 'Your RPCS3 (rpcs3.exe), to decrypt the game', 'help': f'With the PS3 system software {short(G.system.version)} installed in it. Or a folder with the decrypted files (see README.txt).', 'formats': [{'type': 'file', 'extensions': ['exe']}, {'type': 'folder'}]}],
     'prepare': {'program': [program], 'args': ['--prepare', '--game', '{input:game}', *(['--update', '{input:update}'] if U else []), '--decrypt', '{input:decrypt}', '--data', '{data}'], 'label': "The game's program, translated and compiled from your copy", 'done': ['{data}/tmx_code.dll']},
     'start': {'program': [program], 'args': ['--play', '--data', '{data}']},
     'config': [{'id': 'main', 'format': 'ini', 'file': [{'path': '{data}/user/settings.ini'}]}],
     'saves': ['{data}/user'],
     'folders': {'saves': [{'path': '{data}/user'}], 'logs': [{'path': '{data}/logs'}], 'build': [{'path': '{data}/build'}]},
     'actions': [{'id': 'saves', 'label': 'Saves', 'help': 'Your saved games and settings.', 'open': 'saves'}, {'id': 'shaders', 'label': 'Shader cache', 'help': "Shaders made for your graphics card. Clearing only helps if graphics look wrong after an update.", 'clear': 'build/run/shaders'}],
     'exit_codes': {'0': 'ok', '2': 'The game has to be prepared again: files are missing or damaged.', '3': "This PC cannot run the port: the processor is too old, or files of the port are missing."},
     'system': {'windows': {'version': '10'}}, 'groups': [{'id': g} for g in groups], 'settings': settings}
(Path(sys.argv[2]) if len(sys.argv) > 2 else here / 'recomplauncher.json').write_text(json.dumps(m, indent=2, ensure_ascii=False) + '\n', 'utf-8', newline='\n'); print(len(settings), 'settings')

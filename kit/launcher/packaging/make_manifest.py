"""Writes recomplauncher.json: python launcher/packaging/make_manifest.py OPTIONS.json [OUT.json]    in the folder of the game: its names come from game.txt    (OPTIONS.json: PROGRAM.exe --list-options OPTIONS.json)
The settings come from the port's own table, so RecompLauncher and the menus in the game always show the same rows. Checked by tests/check_manifest.py."""
import json, math, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[2] / 'tools')); import game_file, where; G = game_file.of(where.need_game()); U = G.update; short = lambda v: v[1:] if v[0] == '0' else v; program = G.game.program + '.exe'
room = math.ceil(float(G.game.copy_size.split()[0]) + 3) if G.game.copy_size else 15      # the copy that is taken out of the image, the program made of it, and the image's own room is not counted
in_words = lambda n: ('no one two three four five six seven eight nine ten eleven twelve'.split() + [str(n)] * n)[n]
TESTED = '4.93 or 4.92 are tested' if G.system.version in ('04.92', '04.93') else short(G.system.version) + ' is tested'
rows = json.loads(Path(sys.argv[1]).read_text('utf-8')); here = where.GAME / 'launcher/packaging'; settings = []
for r in rows:
    key = f"{r['part']}/{r['name']}"
    if r['is_key'] or len(r['values']) < 2: continue      # RecompLauncher refuses the whole file when a row has one choice only: the sound outputs of a PC are not known while packing. The row stays in the game and in its settings program
    settings.append({'id': r['key'], 'label': r['label'], 'help': r['help'], 'group': r['page'], 'choices': [{'label': v['label'], 'set': {key: v['value'], **v.get('with', {})}} for v in r['values']], 'defaults': {key: r['otherwise'], **next((v.get('with', {}) for v in r['values'] if v['value'] == r['otherwise']), {})}})
# [buttons] is left out: those are buttons of a controller, and the launcher's page would write names of keys into them. They are changed in the game: PC SETTINGS, CONTROLLER BUTTONS
names = {'Return': 'Enter', 'Escape': 'Esc', 'Shift': 'Left Shift', 'Ctrl': 'Left Ctrl', 'Alt': 'Left Alt', 'Up': 'Up arrow', 'Down': 'Down arrow', 'Left': 'Left arrow', 'Right': 'Right arrow', 'Mouse Left': 'Left mouse button', 'Mouse Right': 'Right mouse button',
         'Mouse Middle': 'Middle mouse button', 'Mouse 4': 'Mouse button 4', 'Mouse 5': 'Mouse button 5', 'Wheel Up': 'Wheel up', 'Wheel Down': 'Wheel down'}      # what RecompLauncher calls a key, and what settings.ini calls it (options.cpp, kKeys). A name the game does not know leaves the action on its old keys
settings.append({'id': 'keys', 'label': 'Keys', 'help': 'Keyboard and mouse. The buttons are those of the PlayStation controller.', 'group': 'Controls',
                 'bindings': {'separator': ', ', 'max': 2, 'actions': [{'label': r['label'], 'key': f"{r['part']}/{r['name']}"} for r in rows if r['is_key'] and r['part'] == 'keys'], 'names': names}, 'defaults': {f"{r['part']}/{r['name']}": r['otherwise'] for r in rows if r['is_key'] and r['part'] == 'keys'}})
groups = list(dict.fromkeys(s['group'] for s in settings))
m = {'$schema': 'https://recomplauncher.com/schema/recomplauncher.json', 'format': 1, 'name': f'{G.game.title} (PC port)',
     'inputs': [
         {'id': 'game', 'role': 'game', 'label': G.game.what_to_bring, 'help': 'A decrypted disc image (.iso), or the folder that holds PS3_GAME. A folder is used where it is.', 'formats': [{'type': 'folder'}, {'type': 'file', 'extensions': ['iso']}], 'check': {'ids': [G.game.title_id, *(G.game.same_disc or ())]}},
         *([{'id': 'update', 'role': 'update', 'label': f'Update {short(U.version)}', 'help': f"RPCS3's folder, the folder {G.game.title_id} in its dev_hdd0/game, or a folder with the update's {in_words(len(U.package))} packages (.pkg, {short(U.package[0][0])} to {short(U.package[-1][0])}).", 'formats': [{'type': 'folder'}]}] if U else []),
         {'id': 'decrypt', 'role': 'other', 'label': 'Your RPCS3 (rpcs3.exe), to decrypt the game', 'help': f'With the PS3 system software installed in it: {TESTED}, another version is taken too but may not work. Or a folder with the decrypted files (see README.txt).', 'formats': [{'type': 'file', 'extensions': ['exe']}, {'type': 'folder'}]}],
     'prepare': {'program': [program], 'args': ['--prepare', '--game', '{input:game}', *(['--update', '{input:update}'] if U else []), '--decrypt', '{input:decrypt}', '--data', '{data}'], 'label': "The game's program, translated and compiled from your copy", 'done': ['{data}/tmx_code.dll']},
     'start': {'program': [program], 'args': ['--play', '--data', '{data}'], 'opens': 'game'},
     'config': [{'id': 'main', 'format': 'ini', 'file': [{'path': '{data}/user/settings.ini'}]}],
     'saves': ['{data}/user/dev_hdd0/home/00000001/savedata', '{data}/user/dev_hdd0/home/00000001/trophy', *([] if U else ['{data}/user/dev_hdd0/game/' + G.game.title_id]), '{data}/user/settings.ini'],      # not all of user: setup.ini says where things lie on this PC, and would break the game on another one that gets it from the cloud; user/upscalers holds files of NVIDIA, AMD and Intel that nobody may pass on. Once released: the same number in the same order
     'folders': {'saves': [{'path': '{data}/user'}], 'logs': [{'path': '{data}/logs'}], 'run': [{'path': '{data}/build/run'}]},
     'actions': [{'id': 'saves', 'label': 'Saves', 'help': 'Your saved games and settings.', 'open': 'saves'}, {'id': 'shaders', 'label': 'Shader cache', 'help': "Shaders made for your graphics card. Clearing only helps if graphics look wrong after an update. The game makes them again while you play; Set Up Again makes them all at once.", 'clear': 'run/shaders'},
                 {'id': 'log', 'label': 'Log', 'help': f"What happened when the game last ran: {G.game.program}.log, without your name and folders. It is made for reports.", 'open': 'logs'}],
     'exit_codes': {'0': 'ok', '1': 'The game was still being prepared, and that did not work. Press Play to go on with it. If that does not help, use Set Up Again.', '2': 'The game is not set up, or files of it are missing or damaged. Set it up again.',
                    '5': "The graphics card's driver has not let go of the game yet. Wait a moment and press Play again. If that does not help, restart the PC."},      # not 3 and 4: those are the game's own failures (core.cpp, failure.cpp), and only a code without a text here gives the player the crash report
     'system': {'windows': {'version': '10', 'graphics': {'vulkan': '1.3'}}, 'minimum': {'os': 'Windows 10 or 11 (64 bit)', 'cpu': 'A processor with AVX2 and FMA (Intel from 2013, AMD from 2015)', 'cpu_features': ['avx2'], 'gpu': 'A graphics card with Vulkan 1.3', 'ram': '8 GB', 'storage': f'2 GB with the game in a folder\n{room} GB with a disc image (.iso)'}},      # as README.txt says
     'groups': [{'id': g} for g in groups], 'settings': settings}
(Path(sys.argv[2]) if len(sys.argv) > 2 else here / 'recomplauncher.json').write_text(json.dumps(m, indent=2, ensure_ascii=False) + '\n', 'utf-8', newline='\n'); print(len(settings), 'settings')

"""Builds what a release needs, and the tests:  python ../kit/launcher/build.py [program] [tests] [developer] [--input-layer] [--jobs N] [--out FOLDER]        in the folder of the game
  program    OUT/PROGRAM.exe (its name is in game.txt): setup, game and menus in one, WITHOUT any code of the game (that is in tmx_code.dll, which the setup makes on the player's PC), and OUT/bin with what it loads;
             OUT/ppu.exe: the translator for the release, from tools/ppu beside this folder
             (OUT: build/release)
  tests      OUT/tests/{overlay_test,launcher_test,pc_settings_test,stage_test,fake_game,made_test,store_check,layer_test,icon_tool,art_test}.exe, OUT/tests/bad_code.dll
  developer  OUT/tmx.exe, the runtime with the game's code inside, without setup (OUT: build/runtime): what tools/build_runtime.py makes, which calls this. First tools/build_game.py and build_spu.py
  --input-layer   the runtime has the input layer (runtime/src/input.cpp ...): its options are shown
  --overlay       kept for older scripts: the menu over the game is always in the program
Nothing is given: program."""
import os, shutil, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parent; a = sys.argv[1:]; sys.path.insert(0, str(R.parent / 'tools')); import game_file, where; K = where.KIT
def take(n, other):
    if n in a: i = a.index(n); v = a[i + 1]; del a[i:i + 2]; return v
    return other
P = where.need_game(); G = game_file.make(P); MADE = P / 'build/made'; O = Path(take('--out', P / ('build/runtime' if 'developer' in a else 'build/release'))).resolve(); jobs = take('--jobs', '6'); SRC = where.sources(K, P / 'src'); MINE = where.Both(P / 'launcher', R)        # MINE: the launcher's files, the game's before the kit's
layer = '--input-layer' in a; over = True; want = [x for x in a if x not in ('--input-layer', '--overlay')] or ['program']
if bad := set(want) - {'program', 'tests', 'developer', 'config'}: sys.exit(f'what is {", ".join(bad)}? ' + __doc__)
NINJA = where.NINJA; src = ' '.join(f'-I"{f}"' for f in SRC.folders)
env = dict(os.environ); env.update(l.split('=', 1) for l in subprocess.run(f'"{where.VCVARS}" >nul && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in l)
q = lambda p: str(p).replace('\\', '/').replace('$', '$$').replace(':', '$:').replace(' ', '$ '); obj = O / 'obj'; obj.mkdir(parents=True, exist_ok=True); SDL = R / 'third_party/sdl3'; IM = R / 'third_party/imgui'
# __FILE__ stands in what ImGui says when something is wrong: without the folder of the person who builds
prefix = ' '.join(f'-clang:-ffile-prefix-map="{str(a).replace(chr(92), s)}{s}={b}"' for a, b in ((P, ''), (K, ''), (O, 'build/')) for s in (chr(92), '/'))
both = f'-nologo -std:c++20 -O2 -EHsc -D_CRT_SECURE_NO_WARNINGS {prefix} ' + os.environ.get('TMX_FLAGS_MORE', ''); ui = f'{both} -I"{MADE}" -MT -W3 -DUNICODE -D_UNICODE -DNOMINMAX -DTMX_INPUT_LAYER={int(layer)} -DTMX_OVERLAY={int(over)} -I"{R}" -I"{R}/shared" -I"{R}/src" -I"{P}/launcher/src" -I"{R}/tests" -I"{IM}" -I"{SDL}/include" -I"{K}/third_party"' + (f' {src}' if layer else f' -I"{K}/runtime/src"') + ' -Wno-unused-function -Wno-macro-redefined -Wno-nontrivial-memaccess -Wno-deprecated-declarations'
rt = f'{both} -Z7 -W4 -arch:AVX2 -clang:-ffp-contract=off -clang:-frounding-math -DTMX_SPLIT -I"{MADE}" -I"{K}/runtime/include" {src} -I"{P}" -I"{K}/third_party" -I"{K}/third_party/fsr3/made" -Wno-unused-function' + (f' -I"{SDL}/include"' if layer else '')
con_ = rt.replace("-W4", "-W3") + f' -DTMX_INPUT_LAYER={int(layer)} -I"{R}" -I"{R}/shared" -I"{R}/src" -I"{IM}"'
libs = 'user32.lib gdi32.lib shell32.lib ole32.lib advapi32.lib dxgi.lib bcrypt.lib winhttp.lib'; sdl = f'"{SDL}/SDL3-static.lib" setupapi.lib winmm.lib imm32.lib version.lib oleaut32.lib cfgmgr32.lib'
n = f'builddir = {q(obj)}\n'
for r, f in (('ui', ui), ('rt', rt), ('one', rt + ' -DTMX_ONE_PROGRAM'), ('join', con_), ('set', f'{ui} -I"{K}/runtime/include"'), ('tool', f'{both} -MT -W4'), ('dev', rt.replace(' -DTMX_SPLIT', '')), ('lib', rt.replace(' -DTMX_SPLIT', '').replace('-W4', '-w') + ' -clang:-march=x86-64-v3')): n += f'rule {r}\n  command = "{where.CLANG_CL}" {f} -c $in -Fo$out -showIncludes\n  deps = msvc\n  description = $in\n'
n += f'rule link\n  command = "{where.LLD_LINK}" -nologo -out:$out @$out.rsp $how {libs} {os.environ.get("TMX_LINK_MORE", "")}\n  rspfile = $out.rsp\n  rspfile_content = $in_newline\n  description = $out\n'
n += f'rule rc\n  command = cmd /c cd /d "{R}" && rc.exe /nologo /i "{P}/launcher" /i "{P}/launcher/packaging" /i "{R}/packaging" /i "{MADE}" /fo $out $in\n  description = $in\n'
made = {}
def one(rule, f, tag=''):
    global n; f = Path(f); o = obj / f'{rule}{tag}_{f.stem}.obj'
    if o not in made: made[o] = f; n += f'build {q(o)}: {rule} {q(f)}\n'
    assert made[o] == f, (made[o], f); return q(o)
def program(name, objects, how): global n; n += f'build {q(O / name)}: link {" ".join(objects)}\n  how = {how}\n'; goals.append(q(O / name))
goals = []; WORDS = lambda: [one('ui', K / 'runtime/src/game_file.cpp'), one('ui', MADE / 'game_text.cpp')]; S = lambda *x: [one('ui', MINE / f'src/{f}.cpp') for f in x]; H = lambda *x: [one('ui', R / f'shared/ui/{f}.cpp') for f in x]; T = lambda *x: [one('ui', MINE / f'tests/{f}.cpp') for f in x]
imgui = [one('ui', IM / f'{f}.cpp') for f in ('imgui', 'imgui_draw', 'imgui_tables', 'imgui_widgets')]; resources = q(obj / 'launcher.res')
drawn = S('raster', 'options', 'pointer') + H('overlay/overlay_text', 'fonts_inter', 'menu_cursor') + imgui; overlay = [one('ui', R / 'overlay/overlay.cpp'), one('ui', R / 'overlay/panel.cpp')] + H('overlay/fps_overlay', 'overlay/pause_menu_draw', 'overlay/pause_menu_state') + drawn; menu = H('overlay/pause_menu_draw', 'overlay/pause_menu_state') + drawn      # menu: the Configuration program's, none of it is in the game
n += f'build {resources}: rc {q(R / "launcher.rc")} | {q(MINE / G.game.icon)} {q(MADE / "launcher_names.h")} {q(R / "fonts/Anton-Regular.ttf")} {q(MINE / "packaging/LICENCES.txt")} {q(R / "launcher.manifest")}\n'
if 'program' in want: program('ppu.exe', [one('tool', s) for s in sorted((R.parent / 'tools/ppu').glob('*.cpp'))], '-subsystem:console -Brepro')      # the same bytes from the same source: else every release would translate the game again
if 'program' in want:                                                 # processor first: it must not be compiled for AVX2
    (O / 'bin').mkdir(exist_ok=True); shutil.copy2(SDL / 'gamecontrollerdb.txt', O / 'bin'); shutil.copy2(P / 'build/runtime/libshaderc_shared.dll', O / 'bin'); parts = S('processor', 'app', 'sources', 'packages', 'finder', 'page', 'prepare', 'stage', 'art', 'pc_settings') + H('native_setup') + overlay + [one('one' if s.stem == 'main' else 'rt', s) for s in SRC.glob('*.cpp')] + [one('rt', R / 'code/parts.cpp'), one('rt', P / 'build/runtime/names.cpp'), one('rt', MADE / 'game_text.cpp')] + [one('join', R / f'overlay/{f}.cpp') for f in ('connect', 'program')] + [resources]
    program(f'{G.game.program}.exe', list(dict.fromkeys(parts)), '-subsystem:windows -entry:wWinMainCRTStartup -debug "' + f'-pdbaltpath:{G.game.program}.pdb' + '" -opt:ref -stack:67108864' + (f' {sdl}' if layer else ''))
if 'config' in want:                                                  # "GAME Configuration.exe": all PC settings outside the game (config/), nothing of the game or the renderer in it
    settings_resources = q(obj / 'config.res'); n += f'build {settings_resources}: rc {q(R / "config/config.rc")} | {q(MINE / G.game.icon)} {q(R / "fonts/Anton-Regular.ttf")} {q(R / "launcher.manifest")}\n'
    program('Configuration.exe', [one('set', R / 'config/config.cpp'), one('set', next(p for p in (R / 'config').glob('*.cpp') if p.stem != 'config'))] + S('pc_settings') + menu + [one('set', K / 'runtime/src/menu_texts.cpp')] + [one('ui', f, '_game') for f in SRC.glob('input*.cpp') if f.stem != 'input_game'] + WORDS() + [settings_resources], f'-subsystem:windows -entry:wWinMainCRTStartup -debug -pdbaltpath:Configuration.pdb -opt:ref {sdl}')
if 'developer' in want:
    if not (O / 'libshaderc_shared.dll').exists(): shutil.copy2(P / 'build/runtime/libshaderc_shared.dll', O)
    shutil.copy2(SDL / 'gamecontrollerdb.txt', O); parts = [one('dev', s) for s in SRC.glob('*.cpp')] + [one('dev', R / 'code/parts.cpp'), one('dev', P / 'build/runtime/names.cpp'), one('dev', MADE / 'game_text.cpp'), one('join', R / 'overlay/connect.cpp')] + S('pc_settings') + overlay + [resources] + [one('lib', s, '_' + l) for l in (x.name for x in G.libraries) for s in sorted((P / 'generated' / l).glob('*.cpp'))]
    program('tmx.exe', list(dict.fromkeys(parts)) + [q(P / os.environ.get('TMX_GAME_OUT', 'build/game') / f'{Path(x.code).name}.lib') for x in G.programs] + [q(P / os.environ.get('TMX_SPU_OUT', 'build/spu') / 'spu.lib')], '-subsystem:console -debug -pdbaltpath:tmx.pdb -opt:ref -stack:67108864' + (f' {sdl}' if layer else ''))
if 'tests' in want:
    (O / 'tests').mkdir(exist_ok=True); con = '-subsystem:console'; program('tests/pc_settings_test.exe', T('pc_settings_test') + WORDS() + S('pc_settings', 'options'), con); program('tests/stage_test.exe', T('stage_test') + WORDS() + S('stage', 'art', 'raster', 'pointer') + H('fonts_inter', 'menu_cursor') + imgui + [resources], con); program('tests/overlay_test.exe', T('overlay_test', 'pause/checks', 'pause/scenes') + WORDS() + overlay + [resources], con)
    program('tests/launcher_test.exe', T('launcher_test') + WORDS() + S('sources', 'packages', 'prepare', 'options', 'raster', 'pointer') + H('native_setup', 'menu_cursor') + imgui, f'-entry:wmainCRTStartup {con}'); program('tests/unpack_test.exe', T('unpack_test') + WORDS() + S('sources', 'packages', 'prepare', 'options', 'raster', 'pointer') + H('native_setup', 'menu_cursor') + imgui, f'-entry:wmainCRTStartup {con}'); program('tests/fake_rpcs3.exe', T('fake_rpcs3'), f'-entry:wmainCRTStartup {con}'); program('tests/finder_test.exe', T('finder_test') + WORDS() + S('sources', 'packages', 'finder', 'options'), f'-entry:wmainCRTStartup {con}'); program('tests/made_test.exe', T('made_test') + WORDS() + S('sources', 'packages', 'prepare', 'options', 'raster', 'pointer') + H('native_setup', 'menu_cursor') + imgui, f'-entry:wmainCRTStartup {con}'); program('tests/folders_test.exe', T('folders_test') + WORDS() + S('sources', 'packages', 'finder', 'options'), f'-entry:wmainCRTStartup {con}'); program('tests/store_check.exe', T('store_check'), con); program('tests/bad_code.dll', T('bad_code'), '-dll'); program('tests/fake_game.exe', T('fake_game'), con); program('tests/split_test.exe', [one('rt', R / 'tests/split_test.cpp')], con); program('tests/icon_tool.exe', S('icon_tool', 'art', 'raster') + imgui, f'-entry:wmainCRTStartup {con}'); (P / 'launcher/tests/art_test.cpp').exists() and program('tests/art_test.exe', T('art_test') + S('art', 'raster') + imgui, con)
    if layer: program('tests/layer_test.exe', T('layer_test') + WORDS() + S('options') + [one('ui', f, '_game') for f in SRC.glob('input*.cpp') if f.stem != 'input_game'], f'{con} {sdl}')
f = obj / 'build.ninja'; f.write_text(n + 'default ' + ' '.join(goals) + '\n', encoding='utf-8'); sys.exit(subprocess.call([str(NINJA), '-f', str(f), '-k', '0', '-j', jobs], env=env))

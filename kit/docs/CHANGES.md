# What changed in the kit

## 25 December 2026, night: upscalers with a memory for games that draw their scene themselves
Checked: every test of the renderer (0 failed), Twisted Metal played beside the version before (60 pictures a second in both, also with DLSS), the second game at its heaviest place (the same speed with DLSS). Twisted Metal's SPU code comes out the same.
- **The movement of every pixel** (`moves.h`, `moves.cpp`, `up_scene.inc`, `shaders/up_in.comp`, `up_out.frag`, `moves.frag`): DLSS and FSR 3 need to know where each pixel was in the last picture. The still world follows from the depth and the two cameras; draws whose constants changed since the last picture (figures, doors, weapons) are drawn once more into a picture of movement. `vertex_place` (`shaders.cpp`) finds by itself which constants the position of a vertex program depends on.
- **It does nothing unless a game asks for it.** The game sets `gpu::scene_two_samples` if its 3D scene is what goes into a target of 1280x720 with two samples a pixel (another form of scene is not written yet), `upscale::effects = true` (it brings its own effects), and `gpu::move_mark`: where it keeps its matrix from the world to the screen, and from which constant on the matrices of things lie. Its settings need `upscaling`, `upscaling_quality` and `dlss_preset`.
- **What it needs to draw movement is made beside the game** (`up_maker`). Made on the drawing thread, the first minutes with DLSS had about ten hitches of up to 136 ms; now one of 38 ms. `TMX_UP_COLD=N` pretends that nothing is there yet, `TMX_UP_AT_ONCE=1` is the old way, `TMX_UP_SHOW=1` shows the movement as colours.
- `relay.h`: `relay_do()`, a piece of the renderer's own work in its place among the recorded commands.
- **Known:** the tests `present` and `refuse` are wrong when they run with `TMX_RELAY=1 TMX_RELAY_SHOW=1`, before this change too. Without the two switches they are right. Not done: smoke and glass have no movement of their own, and a split screen is not enlarged by these programs.

## 25 December 2026, night: what the third game needed before its first pictures
Older games: the translated main programs of both are byte for byte the same (checked). The system tests ran in a copy of the first game's folder: right, but for `playerlost`, which is wrong without these changes too. **Not done:** neither older game was linked and played with it.
- **Search for SPU programs** (`tools/scan/spu_programs.py`): modules loaded by hand whose first 16 bytes are no signature, and one whose length nobody tells. Found 198 instead of 192.
- **Search for registers of raw SPUs** (`tools/scan/raw_spu.py`): it lost addresses made in front of a loop when the loop made one of its own (12 of 40 places). Test `tests/scan/raw_spu_test.py`.
- **Main translator**: a switch of code that was not optimised (a sum and a plain load) is a table now (`analyze.cpp`, test in `row_test.py`).
- **`cellGameDataCheckCreate` answers 0, not 1, when the game's function says 1 ("leave it")**. The third game always says 1 and takes 1 for a broken folder. The second game does not look at the answer.
- **SPU translator: pieces that can be loaded anywhere** (`translate.py`, `s.pic`): a module linked for the very beginning of local store (below 200) with little empty memory is a piece that other SPU code puts wherever it has room. Before, it was interpreted at every other place. The SPU code of both older games comes out the same. Test in `module_test.py`.
- **`TMX_SPU_STEPS=1`** lists at the end of the log where the interpreter had to begin (program, address as linked, how often, how many instructions). What stands at the top goes into `natives.txt` as `entry`. In the third game two such lines brought its films from 25 to 30 pictures a second.
- **New calls**: PNG decoder (`png_dec.cpp`), quiet lists of saved games (`cellSaveData(User)ListAutoLoad`, `...AutoSave`), `cellSysCacheClear`, `cellGameGetBootGameInfo`, `cellGameDataExitBroken` (stops loudly), clock (`cellRtcGetCurrentClock`, `...DosTime`), `cellUserInfoGetStat`, `sceNpTrophyGetGameInfo`, mouse and USB of the console (nothing there), a web client without a connection (`cellHttp...`), clans and friends signed out, `sys_raw_spu_image_load`, system call 153, `sys_net_free_thread_context`. Five names more in `names.txt`. Tests: `later_calls.cpp`, `zz_raw_image.cpp`, additions in `saves.cpp`.

## 25 December 2026: two games in one
From the first game's 1.0.0: HDR with calibration, colours, upscaling by FSR 3, FSR 4, DLSS and XeSS (the makers' side), trophies with messages and their page, skipping of films, RecompLauncher's channel, night mode, choice of the sound output, adaptive triggers, the pointer that follows the last device, a pause that really stands still, two controllers that are one, quicker drawing. From the second game's tests 1 to 10: raw SPUs, two programs in one port, one window for both, reports in main memory, Configuration program, `TMX_RING=ram`, a shelf with four places, asking ahead for what is hidden, repairs of SPU programs, exact sound of films.

**What a game has to do that used the kit before**
1. Translate again. The main program comes out the same (checked with both games, byte for byte).
2. `launcher/src/options.cpp`, if the game has its own: it needs `Settings::read` (copy the function from the kit's file).
3. `natives.txt`: old lines stay as they are. New: whole functions, pieces, `closely`, `entry` (head of `tools/spu/natives.py`).
4. New entries of `game.h`, all may be missing: `players`, `triggers`, `in_play` and `paused` (only together), `spu_place`. Trophies: `trophies::game::servers, part, counted`. Skipping: `skip::what_plays`.
5. `rate.h`: `moment_begins()` once a picture gives even motion; without it every picture is shown at once, as before.
6. The words `fsr1` and `upscale::simple()` are gone.
7. `patches.txt` knows `hit`: it asks `code_hook` with the address + 80000000 and makes the call if `c.pad0` is 1 then.

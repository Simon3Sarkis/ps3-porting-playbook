# What changed in the kit

## 26 December 2026, later: the guide maker, and the upscaler pages for every menu
- **`launcher/packaging/guide/`**: the maker of the PDF guide (player standard, section 2), taken over from the first game and made neutral. A game brings a folder of its own (`port/launcher/packaging/guide`: en.py, pictures.py with TITLE, icon.png). The version comes from game.txt, large pictures go into the PDF as JPEG (7 MB instead of 23). Look at the pictures of folders after every run: Windows draws them for the display that is in use, and the marks are in percent.
- **UPSCALING DOWNLOADS** shows only makers that the game's own table of settings offers. `Outside::text_lines`, `capitals`: how much text a game's menu has room for below its lines, so that a licence can be read there. A game with a menu of its own has to call `upscale_into()` and set `restart`: without it a player has no way to DLSS.
- A download whose program ends in the middle (the player closes the game, or a game of several programs changes to the next one) leaves `not-complete.txt` behind, and the next start takes away what is there. `Outside::several_programs`: the page says "Stay in this menu until it is done" instead of "You can play on meanwhile".
- When a page becomes another one while it is open, the line it asks for is chosen: the licence is read at once.
- Tests: `TMX_FETCH_PORT` (only in programs built with TMX_FETCH_TEST): the whole download in the running game against a server on this PC.
- The texts of FSR 3 Performance no longer speak of driving.

## 26 December 2026: a setup of its own for Steam Deck and other Linux
Player standard 5.8. New folder `linux_setup`, nothing else of the kit is touched; paper: `docs/LINUX_SETUP.md`. Checked: its five tests with a made-up game; the first game installed and played on a Steam Deck and in Ubuntu 24.04.

## 26 December 2026: the edges of a picture are smoothed on the card
- **`gpu::smooth_edges`** (gpu.h, `edges_scene.inc`, `shaders/edges_marks.comp`, `edges_find.comp`, `edges_blend.comp`, header made by `shaders/make.py`): what games let the SPUs do with a finished scene in main memory ("edgepost-mlaa"), in place on the card. A game's own part calls it when a mark of its own among the commands has its turn (`game.marked`), and takes the SPUs' work and the copy back out.
- **There are at least two versions of that program.** This one is the version of the fourth game; the first game's (its own shaders, untouched) mixes 200 to 55 where this one mixes an eighth, and looks for corners in other cases. Compare before use: `edges_test BEFORE AFTER LEAST SHARE` with a picture recorded before and after the SPUs' work.
- How the rules were found: pictures of our own (steps, bumps, blots, discs) were put in the place of the game's scene, and its SPUs smoothed them. That showed in an hour what recorded scenes had hidden.
- Not taken over on purpose: at the picture's border the SPUs read what lies beyond it and mix where no edge ends, and they leave seams where their tiles meet.
- Look first what else belongs to the same work, in a scene where it does something: here the SPUs also moved and blurred the finished scene, nearly always by nothing, so that a level without it showed no difference when it was gone. The game says beforehand whether there is anything to do; without it no copy, no work and no waiting: 15.5 -> 6 ms a picture.
- Checked: new test `edges` at one and two times the size, surfaces, rsx, holes, mirror, relay right, all with the validation layer; nine recorded frames of the two older games the same, pixel for pixel.

## 26 December 2026, afternoon: the setup, after an independent review and before testers get it
Taken over from the released 1.0.0 (k9): `recompdata` as the folder for everything that is made (an existing `data` stays), versions compared whole, links in the player's folder followed, the log for RecompLauncher. Checked with the second game: from an .iso with a fresh RPCS3 and PS3UPDAT.PUP 4.93, over an older version (1,054 files of the player the same), ten closings in play with FSR 3, DLSS and without.
- **SAVE A REPORT** in the Configuration program (`GAME.exe --report`), also from the unpacked download after a failed installation (`where.txt` in the folder for temporary files says where it worked). The logs of the last 30 starts stay in `logs/games`, that of the installation in `logs/installed.txt`.
- **Nothing is installed inside the player's copy** (`check_place`, `in_copy`). Of a folder that holds the disc and other things only PS3_GAME, PS3_EXTRA and PS3_DISC.SFB are the disc: before, a deleted download was reported as a missing file of the game at every start.
- An update no longer deletes a file of the player's that has the name and size of one beside the download.
- game.txt goes into the program without its explanations. `make_zip.py --test`. Licence of winpthreads (in libshaderc_shared.dll).

## 26 December 2026, noon: the setup of version 1.0.0 of the first game, for every game
The kit still had the setup of 23 December. Now: one folder, looked through by itself; RPCS3 as it is downloaded and PS3UPDAT.PUP; "Get what is missing"; an installed version is found and brought up to date; reports; `bin` holds everything that a player need not see. Taken over neutrally from `work/deck-native/tree14`. Checked with the second game: from an empty folder to the campaign (190 s, half a PC), over an older version, with the person the port is for's RPCS3, seven kinds of damage repaired, ended hard and gone on; `finder_test` 203, `launcher_test` 19270, `fetch_test` 26, `unpack_test`, `stage_test`. **Not taken over yet:** `page_test.py`, `one_folder_test.py`, `killed_test.py` lie in tests and still name the first game's files; several versions of one game (1.00 to 1.06 of the first game).
- **A game without `[update]`** is not asked for one, and its page has no line for it (`without_update()`).
- **A game of several programs in the packed program:** the first process only watches (`supervise`), everything else is done by its children (`rounds.h`: `goes_on()`). A child must not get the starter's title: with it came the taskbar name, and SetCurrentProcessExplicitAppUserModelID ended in a damaged heap.
- **`[start] set = NAME VALUE`** (game.txt): what this game is told at every start. **`profile`**: how often each part of the translated program runs; the player's compiler uses it. The second game was 13 % slower without.
- **The game's own look for the setup window** and the picture while something is prepared: `make_setup_look` in the game's look.h (`overlay/setup_look.h`, `src/skin.*`, `Skin` in native_setup.h). Without it the window looks like Windows. The program's icon is the sign at the start.
- **`scene_two_samples_ever`** (gpu.h): one of the programs has such a scene. The general shaders then have one text, and are prepared once for all programs.
- `bring_saves.cpp` of the kit finds nothing: a game that wants to offer older saves has its own. `OldSave::ours`: from another folder of this port, then settings come along and the program starts once more.
- `where.h`: data lie below `data`, unless `user` lies beside the program and `data` does not. The lock's name is the same for all games; the folder is in it.
- `make_release.ps1`: Configuration program, guide, `-OwnerTest` (guide may be missing), `look_private.py` (no name of a person or PC).

## 26 December 2026: small writes beside shader programs no longer ask Windows
- **`surfaces.cpp`, `images_near`**: before and after every write of its own into graphics memory the renderer asked what else had been written there (two to four calls of 2 to 5 us). That is needed only if an image lies there. A game that sets the constants of its fragment programs by the chip, 2,000 writes of 16 bytes a picture, spent 9 to 11 of 18 ms on it. (The 6.9 ms a picture named here at first were measured without all the SPU work on the finished scene, and with the lock of a screen at 144 Hz.)
- Checked: surfaces, rsx, steps, decode, holes, mirror and relay tests right; nine recorded frames of the two older games the same, pixel for pixel.
- How it was found: samples of the thread with true call chains (Windows' stack walker). The renderer's own statistic counted only a part of the questions.

## 26 December 2026, morning: another picture in the place of a texture
For signs that show the buttons of the player's controller, larger than the game's own (player standard 4.4). Checked: `tests/gpu`, a new part `stand_ins` in `surfaces`.
- **`gpu::stand_in`** (gpu.h): the game is asked for a texture that was looked at anew, by its content; it answers with a picture of any size or with null. `stand_in_news` counts up when the answer has changed. Nothing in the game's memory is touched. Example: second game, `src/letters.cpp`: all button signs are letters of one picture of its font.
- A part of a game that chains itself to `game.code_ready` at the start has to come after the file that sets it: in the order of the names. `button_letters.cpp` came before `game.cpp` and was never called.

## 26 December 2026, 02:30: the pointer points
Player standard 4.1. Checked: `menu_test` 62810 checks (it was not in the list of `build.py tests` and is now), `input_test`, the Configuration program in seven pictures.
- **The Configuration program** lights only what lies under the pointer, rows, tabs and buttons alike; with keys or a controller the chosen one, as before (`State::row_lit` and the others). Enter in a question that has no answer lit first lights one.
- **`input::pointing(true)`** for a menu of the game that knows what lies under the pointer: no steps by swipes, the left button is no key there, `clicks_seen()` counts it. Example with a game whose menus are lists in Lua: second game, `menus/ScrollableList.lua`.
- `--script "point X,Y"` in the Configuration program for tests.

## 26 December 2026: what the fourth game needed for its first pictures
Checked: nine recorded frames of the two older games come out the same, pixel for pixel; the first game's SPU code is the same bytes; of the third game's only the job manager changes (its three `entry` lines are taken now); new tests `film`, `chipevents`, `addsound` with planted mistakes.
- **cellSail** (`sail.cpp`): the system's film player. AVI with MPEG-4 part 2 (DivX, Xvid) and MP3, several sound tracks, films made of several pieces; pictures and sound by Windows' own decoders. MP4 and PAMF stop with their name. Not on Linux yet.
- **Target B alone (register 0x220 = 2)**: the shader wrote to output 1, but that target is bound as the first one: everything was black in a game that draws all of its pictures that way. `steps` expected the mistake.
- **The game's functions for events of the graphics chip** (user commands, `cellGcmSetFlipHandler`) run on a thread of their own, as an interrupt does. On the reader's thread one waited for a lock whose owner waited for the reader: standstill while the first level was loaded.
- **SPU programs in files of their own** (`[data]`, `tools/scan/spu_files.py`): the console's MP3 decoder, which a sound engine loads by itself. A game whose sound engine says "failed to load MP3 codec" needs it.
- **SPU code that came unseen is recognised** (`recognise` in `spu_threads.cpp`): what a SPURS task puts back from its copy, or the smaller half of a program into whose middle something was written, was interpreted for good. Here: 486 million instructions in 30 s, sound with 240 late blocks of 10,000; now 1 of 14,000.
- **`entry` in natives.txt** also takes a place that the translator had never reached (that was the usual reason to name it).
- `TMX_SPU_STRANGE=FOLDER`: keeps the local store where unknown SPU code begins, eight at most.
- Small: sound outputs, `cellAudioAdd...Data`, `cellAudioCreateNotifyEventQueue`, `cellGcmMapMainMemory`, `cellGcmGetReport`, tiles and zcull taken back, day of the week, trophies as bits, names of cellSail, cellResc, cellPamf.

## 26 December 2026, last: no part of the look is another game's, and a way to the desktop
- **`tools/own_look.py GAME_FOLDER`** says which parts of the look a game still borrows (player standard 3.10); `own_look.py test`. `launcher/build.py` prints them at every build and **refuses `program` (a release)** until there are none. The game whose look the kit's is writes the person the port is for's word into `launcher/look/owner_said_yes.txt`.
- **The pointer** is `launcher/look/cursor.h` of the game (`make_menu_cursor`, `TMX_OWN_CURSOR`), in the Configuration program too. Without it: Windows' arrow, no longer the first game's.
- **EXIT TO DESKTOP** (player standard 3.11): `menus::Outside::exit_line` puts it as the last line on the list of pages, `exit_lost` is the question in a running game; `open_exit` for a line of its own in the game's menu. Tested in `tests/menus`.

## 26 December 2026: a clock that begins with the program
- **`time_from_start`** (`game.h`, `threads.cpp`), off unless a game sets it at its start: the console's time base begins at 60 s with the program, not with this PC. A game that keeps its time as a float gets steps of 1/32 s from it after three days of the PC running, longer than a picture at 60. The third game does (its time stood at 296,002 s). Look for it in every game that is to run faster than 30.

## 26 December 2026, later: a look may use the pictures of the player's own copy
The person the port is for wanted the second game's settings program and its question to look like the game itself. Checked: the first game's look in five pictures, 0 pixels different.
- **`launcher/look/pictures.cpp` in the game** (`launcher/overlay/look_pictures.h` says what it has to offer; `launcher/build.py` sees the file and says `TMX_LOOK_PICTURES`): reads pictures and lettering of the game's menus from the player's copy and keeps what it read, as it stands on the disc, in `user`. **Nothing of a game may be in the port or in the kit**, and `look.h` has to draw the same without them: `TMX_LOOK_DRAWN=1` shows that way.
- **Shapes** `Pictured`, `Framed` (borders keep their shape) and `Cropped` in `pause_menu_style.h`; without pictures they draw nothing. Layout: `title_in_panel`, `panel_right`.
- **A window of its own shape:** `look.h` says `#define TMX_LOOK_WINDOW` and brings `make_window_style`, `kWindowWidth`, `kWindowHeight`, `kNoteGap`, `kNoteSize`.
- The messages over the game take frame, buttons and letters from the same place (`look::messages()`).
- **`launcher/config/config.rc` and the file for `config/game.h` belong to the game now** (`GAME/launcher/config`, with `src/resources.h` and `config/game.h` in their includes). The two in the kit are only taken when a game has none.

## 26 December 2026: every game brings its own look
PLAYER_STANDARD.md, 3.10. Checked: the look of the first game in five pictures of the Configuration program, 0 pixels different; its runtime builds. The second game has a look of its own.
- **A folder `launcher/look` in the game:** `look.h` (the same names as in `launcher/overlay/style.h`, which shows how: `make_pause_style`, `make_perf_theme`, `kGround`, `kNote`), `colours.h` (`namespace look`: PAPER, INK, DIM, MARK, ON_MARK, KEY and FACE for the messages), `title.ttf` (the lettering) and its licence. `launcher/build.py` sees the folder and says `TMX_OWN_LOOK`. Without it: the look of before.
- It goes to the Configuration program, the messages over the game, the performance display and the lettering of the progress screen. **Not yet:** the setup's pictures (`art.cpp`, which a game brings already) and the cards of trophies (`trophy_card.h`).
- FACE has to be the name inside the font file (Windows finds it by that), and a new look is only seen after a build with `config` and one of the game.
- Draw it as a trial first: `Configuration.exe --hidden --data FOLDER --snap FOLDER --script "row KEY focus; snap NAME"` gives the pictures for the person the port is for. The Configuration program sets some places itself (`look_of_window` in `config.cpp`): rows 30 below the panel's top, so a plate around the rows stands out by 30.

## 25 December 2026, night: three faults of the picture that the third game showed
Checked: decode, rsx, surfaces, holes, steps, mirror, relay and shader tests right; ten recorded frames of the two older games come out the same, pixel for pixel.
- **Textures with depth and coordinates in whole texels** (`shaders.cpp`, `rsx.cpp`): the third coordinate was not scaled. The shader test looks at it now.
- **Format 95, two numbers of 16 bits** (`decode.cpp`): red is the high half, the first in memory. A game reads its own depth that way; with the halves exchanged its water was full of dots and lines. Format 9F, the same with floating point, stays as the first game proved it.
- **Border colours that are neither black nor white** (`VK_EXT_custom_border_color`, `sampler_info` hands the colour on in `pNext`): films ask for 80808080 around their colour planes, and had a purple line around them. A card without the extension takes the nearest fixed colour, as before. In a texture that holds its numbers with a sign, 80 is zero there too: slopes of waves have none where there is no wave (else every edge of the wave tiles is seen in the water).
- `tests/gpu/replay.cpp`: `--program N` also prints the constants, and with `--out` it writes the textures that the draw reads. `tests/spu/real.sh` had a quote too many.

## 25 December 2026, late: HDR and colours for games that draw their scene in 8 bits
Checked: every test of the renderer (0 failed), Vulkan's validation in a running game with HDR, colours and DLSS (0 messages), one short run of the first two games. Nothing of it runs while HDR is off and all colours are at 0.
- **`light_scene.inc`, `shaders/light_look.frag`**: a game of the early years works out light brighter than white and cuts it off, because its scene has 8 bits. For a scene of two samples a pixel (`scene_two_samples`) the scene is drawn into a picture with floats beside the game's own; the game's own gets the same with the light cut off, so all it does with it stays as it was. The draws that take the scene on (two samples become one, the glow laid over it) are made a second time from light to light, by the game's own programs, also behind an upscaler. Then come the player's colours, and `hdr_scene_here()`.
- **Is it worth it? Measure first:** let the programs of the scene write a quarter of their colours. What is still brighter than a quarter in a picture is real light above white (the second game: 1.85 times white as the display counts, about four times as much light).
- What blends must not leave its range in a target with floats: `into_light` in `shaders.cpp` keeps alpha in 0 to 1 and colours above 0 there.
- **Repair:** `up_scene.inc` at native size read the picture it was drawing upon. No fault was seen on the card here; others may show one.
- Configuration program: the row "Sound output" gets its list there too (`config.cpp`), HDR says when Windows has it switched off (`example.cpp`).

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

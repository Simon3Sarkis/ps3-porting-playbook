# What of the first game (TM) is still in the kit

Written on 23 December 2026, brought up to date by the second builder after B3, B4 and the steps 5 and 6, and by the third after the second check. On the evening of that day the first game was proven from the kit, step 7 of the plan excepted; the files below were left as they are. Whoever cleans a file takes its line out and runs `tests/clean.py --write`.
Checked by `tests/clean.py`, started in TM's folder (`python tests/kit_clean.py` there is the same). The words it looks for lie in TM's folder (`tests/kit_words.txt`), the addresses come from TM's lists, sources and translated program. It names every hit with file and line. Only the hits at the end of this page are allowed, word by word and with their number.
It cannot see offsets inside game objects, numbers of SPU programs, or habits that are written without a word. Those were found by reading.

Who: the step of our plan that removes it. 7 = the empty game, 8 = the second game, 9 = menus, input, setup and release. "-" = nothing of the game, only a number that looks like it.

## Taken in on 25 December 2026, and what is still missing
Both games were brought together: everything of the first game's version 1.0.0 and of the second game's tests up to 10, but:
| What | Where it is | When it is needed |
|---|---|---|
| The setup of 1.0.0: one folder, downloads of what is missing, versions 1.00 to 1.06 of a game, saves from RPCS3, "save a report", RecompLauncher's rules | the first game's own tree: `launcher/src/one_folder.*, fetch.*, report.*, bring_saves.*` and its `app, page, finder, sources, prepare`; the two pages of the menu in `runtime/parts/setup` | before the next game is packed for players (PLAYER_STANDARD, sections 1 and 2) |
| Photo mode | `runtime/parts/photo`: whole, names no game. Copy it into the game's `src` and give it a `photo_game.cpp` (struct Game in photo.h). It wants the game's picture effects on the card (`passes.h`, `post_game.h`) | when the game has them |
| The movement of pixels and the light for the upscalers | `runtime/parts/effects`: the first game's passes that feed them, a pattern | with the upscalers; the makers' side (`upscale_*.cpp`) is in the kit |
| FSR 1 of the second game | taken out again: only the newest versions | never |

## Tools
| File | What of TM is in it | Who |
|---|---|---|
| `tools/ppu/main.cpp` | the patch rules `tick`, `step`, `*`, `^`, `~`, `/`, `#` are general in form, but fit a game that steps by 1/30 s, and `step` expects the registers of TM's smoothing helper. Not moved: what the rules make is part of the translated code, which has to stay the same | 8 |
| `tools/scan/spu_library.py` | the table NAMES: offsets and jobs of the SPU programs in the two libraries of system software 4.92. That is the console's, not the game's: another library gets names by offset. May stay; a table for each version of the system software when a second one is needed | 8 |

## Runtime
| File | What of TM is in it | Who |
|---|---|---|
| `runtime/src/ac3.cpp` | knows only what TM's films use (48 kHz, 5.1): stops with a clear text | 8 |
| `runtime/src/ac3.h` | comment about it | 8 |
| `runtime/src/audio_decode.cpp` | accepts AC-3 only, because TM's films have nothing else; the text says "the game's movies" | 8 |
| `runtime/src/button_pictures.cpp` | places, hashes and words of TM's menu film and texts; takes in the game's `button_texts.h` if there is one. Only TM's `game.cpp` calls `buttons_file` | 9 |
| `runtime/src/button_pictures.h` | the button schemes of TM | 9 |
| `runtime/src/gcm.cpp` | the log line "somebody has a vehicle" when a match begins: scripts that play look for these words | 7 |
| `runtime/src/input.cpp` | places (car, helicopter, gun), actions (turbo ...), button schemes of TM | 9 |
| `runtime/src/input.h` | the tables of places and actions | 9 |
| `runtime/src/input_inner.h` | `mouse_car` and `steer_ramp` in `struct Config`: options for driving | 9 |
| `runtime/src/input_options.cpp` | actions, their names and default keys | 9 |
| `runtime/src/menu_book.cpp` | nothing named; the pages (picture, sound, keys, camera) follow TM's settings | 9 |
| `runtime/src/menu_book.h` | names `game_menus.cpp`, and has `in_match` | 9 |
| `runtime/src/menu_movie.cpp` | ids and places in TM's menu film | 9 |
| `runtime/src/menu_movie.h` | belongs to it | 9 |
| `runtime/src/menu_texts.cpp` | words of the added page, languages of TM. Not read line by line | 9 |
| `runtime/src/menu_texts.h` | belongs to it | 9 |
| `runtime/src/pads.cpp` | `IN_CAR` as the answer when a game does not say what its players do: a word of the input tables | 9 |
| `runtime/src/player.cpp` | nothing named; notices and dialogs as TM needs them. Not read line by line | 9 |
| `runtime/src/services.cpp` | nothing: `36524` is a number of days that is also an address | - |
| `runtime/src/settings.cpp` | rows for signs (`hud`), camera and effects, and `mouse_car` in the renewing of old files. Not moved: the order of the rows is the order in the player's settings.ini, and the setup has the same table (`options.cpp`); both have to change together | 9 |
| `runtime/src/shaders.cpp` | line 450: the comparison with the depth in a cube texture is left out ("never compared by this game"), so another game would get a wrong picture without a message. Not cured today: the texture's "compare" flag may be set where nobody reads it, so whether a loud stop is safe for TM can only be seen with its recorded frames and the card. Before the second game draws. Line 261 is a comment about a rare jump | 8 |
| `runtime/src/trophies.cpp` | nothing: a colour that is also an address | - |
| `runtime/src/video.cpp` | H.264 only, "all of the game's movies are H.264": stops with a clear text | 8 |

## Launcher
| File | What of TM is in it | Who |
|---|---|---|
| `launcher/connect.py` | the two libraries; it puts code into TM's old sources. Everything it does is in the kit already: probably no longer needed | 9 |
| `launcher/overlay/connect.cpp` | nothing named any more; knows `resolution`, `scale` and `overlay` among the settings | 9 |
| `launcher/overlay/style.h` | the look (dried blood, torn metal) was made for TM. No name | 9 |
| `launcher/src/options.cpp` | rows and texts of TM's options | 9 |
| `launcher/src/options.h` | belongs to it | 9 |
| `launcher/src/page.cpp` | three choices: game, update, RPCS3. A game without an update still gets the second one (also `sources.cpp`, `finder.cpp`, `app.cpp`) | 9 |
| `launcher/tests/card_lost_test.py` | name of the program. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/fake_game.cpp` | comment: name | 7 |
| `launcher/tests/fake_rpcs3.cpp` | looks for version `01.06` | 9 |
| `launcher/tests/finder_test.cpp` | title id, name. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/launcher_test.cpp` | title id, name. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/layer_test.cpp` | TM's actions | 9 |
| `launcher/tests/made_test.cpp` | name of the data file, two libraries. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/made_up.py` | title id, names, sizes and files of a made-up copy. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/make_iso.py` | trophy id, name of the data file. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/options_test.py` | name of the program. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/page_test.py` | title id, name. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/pause/scenes.cpp` | name of the program. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/program_test.py` | name of the program. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/release_proof.py` | name of the program and of the data file, two libraries. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/settings_match.py` | TM's settings on both sides | 9 |
| `launcher/tests/stage_test.cpp` | name. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `launcher/tests/window_test.py` | name of the program. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |

## Tests
| File | What of TM is in it | Who |
|---|---|---|
| `tests/gpu/prepare.py` | numbers of TM's recorded frames | 7 |
| `tests/gpu/run.py` | numbers of TM's recorded frames | 7 |
| `tests/input/build_test.py` | the files of TM's input tables | 9 |
| `tests/input/input_test.cpp` | places and actions of TM | 9 |
| `tests/input/input_test.mutants.py` | the same | 9 |
| `tests/menus/menu_book_test.cpp` | TM's settings | 9 |
| `tests/menus/menu_keys_test.cpp` | places of TM | 9 |
| `tests/menus/menu_movie_test.cpp` | TM's menu film | 9 |
| `tests/menus/menu_texts_test.cpp` | TM's words | 9 |
| `tests/menus/run.py` | path of TM's menu film | 9 |
| `tests/ppu/patch_test.py` | addresses of two calls and three jumps in TM's program | 7 |
| `tests/ppu/wait.py` | four waiting loops of TM's program by address | 7 |
| `tests/spu/flow.cpp` | the image `41_policy_ED6280.bin` and an address in it, as an example of a waiting loop | 7 |
| `tests/spu/jobs.py` | `--loops` and `MISTAKES`: numbers of TM's SPU programs, and `effects_cull.cpp`. The recorded jobs are TM's too, so the test is of use only with them | 7 |
| `tests/system/net.cpp` | comments: addresses | 7 |
| `tests/system/np.cpp` | title id, trophy id, order of calls as in TM; addresses in comments | 7 |
| `tests/system/pads.cpp` | `IN_CAR`. The part about TM's memory is in TM's `tests/system/players.cpp` | 9 |
| `tests/system/player.cpp` | name. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `tests/system/saves.cpp` | title id; callbacks like TM's. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `tests/system/sound.cpp` | comment: addresses | 7 |
| `tests/system/system.cpp` | title id in paths. Right with TM's game.txt; not changed today because the test cannot be run now | 7 |
| `tests/system/video.cpp` | reads TM's films; comments: addresses | 7 |

## What a game cannot do yet, although nothing of TM is named
Brought up to date on 24 December, 6:20. A second game runs with it.
- **SPUs without the scheduler (raw SPUs):** made, started, stopped, loaded and sent words by the PPU (`spu_threads.cpp`, "raw SPUs"; system calls 160 and 161; the rule `device` in the list of patches). Missing: interrupts to the PPU (system calls 150 to 155 and the interrupt mailbox), the status, the mailbox to the PPU, signals, copies out of local store, going on where one was stopped. Each of them stops the program with its name.
- **Library functions that nobody has written yet:** some older ones are there since 24 December (`old_calls.cpp`, `old_flip.cpp`). The rest stops the program with its name.
- **Files in pieces** (`NAME.66600` ...) are one file for the game that runs. The setup (`finder.cpp`) still tells the player to join them, and the search for shaders (`programs.cpp`) does not look into them.
- **From memory, not checked against a console:** the numbers of setting 122; `cellGameDataCheckCreate` and `...Create2` (names of the answers, error numbers, the end of the state block); limits and errors of `cellGcmSetTile`; the words that `cellGcmSetWaitFlip` writes; system calls 341 and 342 as older numbers of 324 and 325. Each place says so in its comment.
- **An empty game** (step 7 of the plan): `template` is read and compiled, but nothing starts and draws without a real game.
- `tests/clean.py` allows what this page lists, and this page is about one game. Started in the folder of another game it calls every allowance "not needed": there only its lines NOT ALLOWED count.
- A game without an update: `game.txt` allows it, and the runtime then reads the disc's `PARAM.SFO` and answers without the patch attribute (`tests/small/small_test.py`; never tried with a game). **The setup still asks for an update** (`page.cpp`, `finder.cpp`, `sources.cpp`, `app.cpp`; step 9). What `cellGamePatchCheck` answers without an update (8002CB27) is from memory: check it when the first game asks.
- Two programs: translation, tables, SPU lists and the start of either one are there (`TMX_PROGRAM=NAME`). The change from one to the other while the game runs is written (`handover.cpp`, a new process for each program, `sys_game_process_exitspawn` in both forms, `tests/small`); hardly tried with a real game.
- `/app_home` is the folder of the program that runs, on the disc or in the update. That a console started from a disc does the same is concluded, not looked up.
- The list of pipelines (`[pictures] states`) and `[spu] sizes`, `natives` are one for the whole port, not one for each program.
- Libraries that do not lie in one folder are refused by both readers of `game.txt`.

## Names that were left as they are
- `tmx`: name space, folder of the headers, prefix of all environment variables, `tmx.exe`, `tmx_code.dll`. It comes from TM's file names but says nothing about the game. Whether it stays is a decision of the lead session; changing it touches every file.
- `TM_FUNC`, `TM_INLINE`, `TM_BARRIER` in `runtime/include/tmx/ppu.h`, and so in all generated code. The proof "generated code byte for byte the same" forbids a change before step 7.

## Files that came with the two games on 25 December 2026
| File | What of TM is in it | Who |
|---|---|---|
| `docs/LESSONS.md` | the paper names it as the example | - |
| `docs/PLAYBOOK.md` | the paper names it as the example | - |
| `docs/PLAYER_STANDARD.md` | the paper names it as the example | - |
| `launcher/config/config.cpp` | words: this game | 9 |
| `launcher/config/game.h` | words: Twisted | 9 |
| `launcher/packaging/check_release.py` | words: Twisted | 9 |
| `launcher/shared/ui/overlay/fps_overlay.cpp` | words: Twisted | 9 |
| `launcher/shared/ui/overlay/fps_overlay.h` | words: Twisted | 9 |
| `launcher/src/where.h` | words: this game | 9 |
| `launcher/tests/config.mutants.py` | words: Twisted, twisted | 9 |
| `launcher/tests/config_test.py` | words: BCUS98106, Twisted | 9 |
| `runtime/parts/photo/photo.cpp` | words: 1.06, VEHICLE, vehicle | 9 |
| `runtime/src/audio.cpp` | words: 958DFC, 95A174 | 9 |
| `runtime/src/shelf.h` | words: this game | 9 |
| `runtime/src/spu_threads.cpp` | registers of a raw SPU, nothing of the game | - |
| `runtime/src/surfaces.cpp` | words: 1.06 | 9 |
| `tests/ppu/device_test.py` | registers of a raw SPU, nothing of the game | - |
| `tests/system/raw_spu.cpp` | registers of a raw SPU, nothing of the game | - |
| `tests/system/raw_spu.mutants.py` | registers of a raw SPU, nothing of the game | - |
| `tests/system/trophies_show.cpp` | words: NPWR00295 | 9 |
| `tools/ppu/ppu.h` | words: 1.06 | 9 |
| `tools/scan/raw_spu.py` | registers of a raw SPU, nothing of the game | - |

## Every allowed hit
Written by `tests/clean.py --write`. A file may hold these words so many times, and no other word of the game.

- `docs/LESSONS.md`: `vehicle`
- `docs/PLAYBOOK.md`: `Twisted`
- `docs/PLAYER_STANDARD.md`: `Twisted` x3
- `launcher/config/config.cpp`: `this game`
- `launcher/config/game.h`: `Twisted` x2
- `launcher/packaging/check_release.py`: `Twisted` x6
- `launcher/shared/ui/overlay/fps_overlay.cpp`: `Twisted`
- `launcher/shared/ui/overlay/fps_overlay.h`: `Twisted`
- `launcher/src/options.cpp`: `mouse_car`, `twisted`
- `launcher/src/where.h`: `this game`
- `launcher/tests/card_lost_test.py`: `Twisted`, `twisted`
- `launcher/tests/config.mutants.py`: `Twisted` x2, `twisted`
- `launcher/tests/config_test.py`: `BCUS98106`, `Twisted` x2
- `launcher/tests/fake_game.cpp`: `Twisted`
- `launcher/tests/fake_rpcs3.cpp`: `01.06`
- `launcher/tests/finder_test.cpp`: `01.06` x3, `1.06`, `4.92` x3, `BCUS98106` x5, `Twisted` x26, `weapons.bnk` x2
- `launcher/tests/launcher_test.cpp`: `01.06`, `102400`, `114400`, `BCUS98106` x4, `Twisted` x3
- `launcher/tests/made_test.cpp`: `tmxconfig` x2
- `launcher/tests/made_up.py`: `01.06` x3, `BCUS98106` x3, `BCUS98119` x2, `NPWR00295`, `TWISTED` x2, `Twisted` x27, `global.bnk`, `globals.psarc`, `tmxconfig`, `weapons.bnk` x3
- `launcher/tests/make_iso.py`: `NPWR00295`, `global.bnk`, `tmxconfig`, `weapons.bnk`
- `launcher/tests/options_test.py`: `Twisted`
- `launcher/tests/page_test.py`: `1.06` x2, `BCUS98106` x4, `Twisted` x20, `weapons.bnk`
- `launcher/tests/pause/scenes.cpp`: `twisted` x2
- `launcher/tests/program_test.py`: `Twisted` x9, `twisted`
- `launcher/tests/release_proof.py`: `Twisted` x4, `clown`, `tmxconfig`
- `launcher/tests/stage_test.cpp`: `Twisted`
- `launcher/tests/window_test.py`: `Twisted`
- `runtime/parts/photo/photo.cpp`: `1.06`, `VEHICLE` x2, `vehicle` x2
- `runtime/src/ac3.cpp`: `the game's movies`
- `runtime/src/ac3.h`: `the game's movies`
- `runtime/src/audio.cpp`: `958DFC`, `95A174`
- `runtime/src/audio_decode.cpp`: `the game's movies`
- `runtime/src/button_pictures.cpp`: `0x35A5B0`, `IN_CAR` x3, `globals.psarc` x2
- `runtime/src/gcm.cpp`: `vehicle`
- `runtime/src/input.cpp`: `0x12B440`, `0x12C3A8`, `0x151228`, `0x18FC28`, `AT_GUN` x6, `HELICOPTER` x6, `IN_CAR` x8, `T_TURBO` x3, `helicopter`, `mouse_car` x4, `steer_ramp` x2
- `runtime/src/input.h`: `AT_GUN` x2, `HELICOPTER`, `IN_CAR` x2, `Juggernaut`, `T_TURBO`
- `runtime/src/input_inner.h`: `mouse_car`, `steer_ramp`, `this game`
- `runtime/src/input_options.cpp`: `mouse_car` x3, `steer_ramp`
- `runtime/src/menu_book.cpp`: `1.06` x3
- `runtime/src/menu_movie.cpp`: `clown`
- `runtime/src/menu_texts.cpp`: `1.06` x6, `Twisted` x3, `VEHICLE` x2, `vehicle` x2
- `runtime/src/pads.cpp`: `IN_CAR`
- `runtime/src/services.cpp`: `36524`
- `runtime/src/settings.cpp`: `mouse_car`
- `runtime/src/shaders.cpp`: `this game` x2
- `runtime/src/shelf.h`: `this game`
- `runtime/src/spu_threads.cpp`: `0x4300C` x2, `0x43014` x3, `0x44034` x2
- `runtime/src/surfaces.cpp`: `1.06`
- `runtime/src/trophies.cpp`: `0xB8D8F0`
- `runtime/src/video.cpp`: `the game's movies`
- `tests/input/input_test.cpp`: `0x5C08B0`, `0x5C0BF0`, `0x819A0`, `0x822E0`, `0x82C90`, `AT_GUN` x8, `HELICOPTER` x11, `IN_CAR` x23, `helicopter`, `mouse_car` x3
- `tests/input/input_test.mutants.py`: `AT_GUN` x2, `IN_CAR`
- `tests/menus/menu_book_test.cpp`: `1.06`
- `tests/menus/menu_keys_test.cpp`: `IN_CAR` x5
- `tests/ppu/device_test.py`: `0x43014` x2, `43014` x6
- `tests/ppu/patch_test.py`: `0x2DE610`, `0x2DE614`, `0x3218C8`, `2DE338`, `2DE610` x2, `3218C4`, `f_001C2BE0`
- `tests/ppu/wait.py`: `f_0094C448` x3
- `tests/spu/flow.cpp`: `41_policy_ED6280` x2
- `tests/system/net.cpp`: `24482C`, `244F00`, `2452B4`, `293CF0`
- `tests/system/np.cpp`: `BCUS98106` x4, `NPWR00000` x2, `f_0014FB0C`, `f_0019AD78`, `f_0019C8DC`, `f_00293CF0` x2, `f_00295A60`, `f_002BF674`, `f_002BF76C`, `f_002BFA3C`, `f_002C10DC`, `f_002C1170`, `f_002C14BC`, `f_0035B8B0`, `f_0035B9D4`
- `tests/system/pads.cpp`: `IN_CAR`
- `tests/system/player.cpp`: `Twisted`, `mouse_car` x7
- `tests/system/raw_spu.cpp`: `0x4300C` x2, `0x43014` x4, `0x44034` x7, `43014`, `44034`
- `tests/system/raw_spu.mutants.py`: `0x43014` x4
- `tests/system/saves.cpp`: `183678`, `183910`, `183F44`, `1841F8`, `184528`, `1AE748`, `1AEE38`, `BCUS98106` x4, `NPWR00295` x2, `NPWR99999`, `Twisted` x3
- `tests/system/sound.cpp`: `958DFC`, `95A174`
- `tests/system/system.cpp`: `BCUS98106` x12
- `tests/system/trophies_show.cpp`: `NPWR00295` x2
- `tests/system/video.cpp`: `7ACEC0`, `7AD048`, `7AD6C4`
- `tools/ppu/main.cpp`: `1.06`
- `tools/ppu/ppu.h`: `1.06`
- `tools/scan/raw_spu.py`: `0x4300C`, `0x43014`, `0x44034`
- `tools/scan/spu_library.py`: `4.92` x2

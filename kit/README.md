# Kit for native PC ports of PS3 games

The kit holds what every game needs. It never names a game. A game hands over lists and functions; most of the lists may be missing.

| Folder | What |
|---|---|
| `tools` | translators (`ppu`, `spu`), search tools (`scan`), names of system calls (`nid`), build scripts, `where.py` |
| `runtime` | the console on the PC: system calls, SPUs, sound, films, renderer. `runtime/parts`: parts that a game takes into its own `src` when it has what they need |
| `launcher` | setup, menu over the game, release |
| `tests` | tests of all that |
| `third_party` | headers of others |
| `template` | an empty game: copy it to begin a new one |
| `docs` | `CHANGES.md`: what is new. `INTERFACE.md`: what a game supplies, every name of `game.txt`, every function, the lists, a new game in ten steps. `STILL_OF_TM.md`: what of the first game is still in here, who takes it out, and what a game cannot do yet. The guides (`PLAYBOOK.md`, `LESSONS.md`) are at the top of the repository |

`tools/where.py` is the only file that knows places of a PC (compiler, shader tools). A compiler in `tools/llvm` is taken first, then Visual Studio 2022.

## The folder of a game
Every script is started in the folder of the game (or `PORT_GAME` names it). The way from there to the kit must not contain a space.

| Name | What | May be missing |
|---|---|---|
| `game.txt` | what the kit has to know: title, title id, programs with sums and start paths, libraries, encrypted files, update, samples of the disc, thread names, folders | no. Everything else follows from it |
| `src/game.cpp` | the functions that the game adds: it fills in `GameFunctions` (`runtime/src/game.h`), each entry may stay empty | yes |
| `hooks.txt`, `patches.txt` | functions that the runtime may take over; changes of the program. Each program of the game has its own (named in `game.txt`) | yes |
| `sizes.json`, `natives.txt` | how large the numbers in the SPU programs are (speed only); SPU loops that the game does natively | yes |
| `states.inc` | list of pipelines, made by `tools/shader_states.py`; named below `[pictures]` | yes, then the list is empty |
| `src`, `launcher`, `tests` | the game's own sources. A file there hides one of the same name in the kit (`launcher/src/art.cpp`: the look and the icon) | yes |
| `launcher/packaging` | `README.txt` for the players, `LICENCES.txt` | only a release needs the first one |
| `kit.txt` | the way to the kit, for the game's own tests | yes, if there are none |
| `exe/game`, `exe/system` | the player's decrypted programs and system libraries, at the places that `game.txt` names | no |
| `generated`, `build` | made from them. `build/made` is made out of `game.txt` by every script | made |

### game.txt
`name = value` below `[section]`, ` ;` begins an explanation. `docs/INTERFACE.md` explains every name; `template/game.txt` is one to begin with, `tests/game_file/good.txt` a whole one for a made-up game of two programs. `python ../kit/tools/game_file.py` checks it and prints what was understood.
A list that `game.txt` names has to be there, else every script stops. The log of the program begins with a line that says which lists and functions are at work (`runtime/src/brings.cpp`).
A name that the kit does not know, one that is missing, one that stands there twice and a value of the wrong form are refused with their line. There are two readers, `tools/game_file.py` for the scripts and `runtime/src/game_file.cpp` for the program (the text is built into it); `tests/game_file` holds them against each other.

### Several programs in one port
Each `[program NAME]` has its own code table, hooks, patches and SPU programs. The first one starts; `TMX_PROGRAM=NAME` starts another one. Only one is alive at a time. Going from one to the other while the game runs is written (`handover.cpp`), but hardly tried with a real game.

`exe`, `generated` and `build` never leave the PC.

## From a decrypted program to C++
    bash ../kit/build_tools.sh                  the PPU translator -> build/tools/ppu.exe
    python ../kit/tools/translate_game.py       -> generated/
    python ../kit/tools/build_game.py, build_spu.py, build_runtime.py
    python ../kit/tools/make_exe.py             PROGRAM.exe in the folder of the game: a double click starts what was built (Windows, for this PC only)

`python ../kit/tools/translate_game.py` says for each list whether it is used. `ppu.exe PROGRAM.elf FOLDER` works alone too, for a first look at a new game. It needs no list. `python ../kit/tools/scan/spu_programs.py PROGRAM.elf FOLDER` finds the SPU programs and lists what it does not know under UNKNOWN: that is not translated.

## Tests that need no game and little time
    python tests/scan/spu_programs_test.py
    python tests/scan/names_test.py             (the names of library functions)
    python tests/game_file/game_file_test.py    (both readers, the template, and whether docs/INTERFACE.md names everything)
    python tests/small/small_test.py --mutate   (what depends on game.txt while a game runs: folders, update, the line of the log, imports, shaders of two programs)
    python tests/syntax.py --template           (every source of the kit read by the compiler with an empty game; without --template: with the game of this folder)
    python ../kit/tests/clean.py                (in the folder of a finished game: does the kit name it anywhere?)
    python launcher/tests/module_test.py        (the player's half with stand-ins for the translated code, for two made-up programs and for the game of this folder)
    python ../kit/tests/ppu/hooks_test.py       (needs a game: exe/game/EBOOT.elf)
    python ../kit/tests/ppu/device_test.py      (loads and stores that patches.txt marks with `device`; needs build/tools/ppu.exe)
    python ../kit/tests/ppu/row_test.py         (jumps into a row of stores; needs build/tools/ppu.exe)
    python tests/starter/starter_test.py        (the program of tools/make_exe.py: made and started for a made-up game; Windows)
    python tests/spu/module_test.py             (SPU programs with a header, and what the translator leaves out)
    python ../kit/tests/ppu/run.py --strings

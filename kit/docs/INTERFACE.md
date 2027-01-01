# What a game gives to the kit

The kit never names a game. A game is a folder of its own beside the kit. It hands over words and numbers (`game.txt`), lists (text files) and functions (`src/game.cpp`).
Only `game.txt` is needed. Everything else may be missing, and the first line of the log says what is there.

This page is checked: `tests/game_file/game_file_test.py` compares the names below with the readers of `game.txt` and with `runtime/src/game.h`.
"Concluded" means: seen in the text of the kit, not in a running program.
State, 23 December 2026: the first game uses all of this and runs with it, menus, matches, saves, setup and release. A second game has been started with it and runs.
At the top of the repository, `PLAYBOOK.md` says how a port is made from the disc to the release, `LESSONS.md` what went wrong, `CLAUDE.md` how an AI assistant begins. Here, `STILL_OF_TM.md` what is not general yet.

## The folder of a game

| Path | What | Needed |
|---|---|---|
| `game.txt` | words and numbers, see below | yes |
| `exe/game`, `exe/system`, `exe/sdat` | the player's decrypted programs, libraries and data files, at the places that `game.txt` names | yes, never given away |
| `game/disc`, `game/update` | the player's copy. `TMX_DISC` and `TMX_UPDATE` name other places. A large file that lies there in pieces (`NAME.66600`, `NAME.66601` ...) is one file `NAME` for the game that runs; the setup and the search for shaders do not know that yet | to start it, never given away |
| `src/*.cpp`, `src/*.h` | sources of the game. A file here hides one of the same name in the kit | no |
| `hooks.txt`, `patches.txt`, `states.inc`, `sizes.json`, `natives.txt`, `repairs.txt` | the lists, see below. `game.txt` gives them their names | no |
| `launcher/icon`, `launcher/src/art.cpp` | the icon, and the look of the setup in place of the kit's | the icon for `launcher/build.py` |
| `launcher/packaging/README.txt`, `LICENCES.txt` | texts that go along with a release. Without `LICENCES.txt` the kit's is taken. An own one has to name puff by Mark Adler as the kit's does; `check_release.py` looks | the first one for a release |
| `tests`, `tests/kit_words.txt` | the game's own tests; the words that must never stand in the kit (`tests/clean.py` of the kit) | no |
| `kit.txt` | the way to the kit, for the game's own tests | with tests |
| `generated`, `build` | made. `build/made` is made out of `game.txt` by every script | made, never given away |

The way from the game to the kit must not contain a blank. Every script is started in the folder of the game, or `PORT_GAME` names it.

## game.txt

`name = value` below `[section]`. What stands behind ` ;` is explanation. The file is UTF-8.
`python ../kit/tools/game_file.py` checks it and prints what was understood.
There are two readers, `tools/game_file.py` for the scripts and `runtime/src/game_file.cpp` for the program. Both refuse the same mistakes with the same words and the line: a name that is not known, one that is missing, one that stands there twice, a value of the wrong form.
A list that is named has to be there, else every script stops.

"How often": 1 = exactly once, 0..1 = may be missing, any = any number of lines.

| Form | What it looks like |
|---|---|
| path | below the folder of the game (or of what is named), `/` between the folders, no `..` |
| list | a path without a blank. Two lists may not have the same file name, not even in two folders: in a release they lie in one folder |
| below `exe/` | a path that begins with `exe/`, without a blank |
| from | `disc PATH`, `update PATH` or `system PATH`: where the encrypted file lies. `disc` begins above `PS3_GAME`, `update` in the folder with `PARAM.SFO`, `system` in the console's `dev_flash` |
| version | as the console writes it: `01.23` |

#### [game], once

| Name | How often | What it is for |
|---|---|---|
| `title` | 1 | the title in windows and texts |
| `title_id` | 1 | four capital letters and five digits. The setup knows the disc by it, and `/dev_hdd0/game/TITLE_ID` is the folder of the update. Its third letter is the area of the console that the game sees (setting 122: E Europe, U America, J Japan ...; the numbers are from memory) |
| `program` | 1 | the name of the program without `.exe` |
| `short_name` | 1 | the same where no blank may stand: window class, task bar, name of the release |
| `version` | 1 | of the port |
| `icon` | 1 | the `.ico`, below `launcher` |
| `edition` | 1 | "the edition for ...", for the texts of the setup |
| `edition_short` | 1 | the same in two words |
| `what_to_bring` | 1 | what the player needs, one line |
| `same_disc` | any | the title id of another region's disc with the very same programs: taken like `title_id`, and the game is told `title_id` |
| `other_edition` | any | a disc with another title id whose title holds these words is called another edition, not another game |
| `sounds_like` | 0..1 | words of small letters and digits. A file that cannot be looked into (an archive) is noticed if its name holds one of them; blanks, `_`, `-` and dots are left out before that |
| `profile` | 0..1 | list: how often each part of the translated program runs, from `llvm-profdata merge --function=NAMES` of runs with a build that counts (`TMX_FLAGS_MORE`, `TMX_PROFILE`). The compiler on the player's PC uses it. Names of functions and numbers, no code |
| `careful_waits` | 0..1 | `yes`: a loop that waits through a small function (is it done yet?, a short delay) is protected from the compiler, which else takes it out. For every new game. The first game was translated without it and keeps its code; `ppu.exe` says how many such loops there are |
| `lost_by_leaving` | 0..1 | one sentence for the question when a player leaves in the middle of something (`in_match`) |
| `copy_size` | 0..1 | what is saved when the disc's copy is used where it lies, like `13 GB` |
| `page` | 0..1 | `OWNER/NAME`: the public page (GitHub) where the releases of the port lie. "Check for updates" looks there and nowhere else (rule 3.12). Belongs into every 1.0.0; without it there is no such row |

#### [program NAME], at least once

The first one starts. `TMX_PROGRAM=NAME` starts another one. NAME: small letters, digits, `_`.
Going from one program to the other while the game runs is not written yet.

| Name | How often | What it is for |
|---|---|---|
| `start` | 1 | the path of the program on the console. The program itself is told it, and its folder is `/app_home` |
| `file` | 1 | the decrypted program, below `exe/` |
| `sha1` | 1 | of the decrypted file |
| `bytes` | 1 | its length |
| `from` | 1 | where the encrypted one lies |
| `started_by` | 0..1 | `ADDRESS PATH`: another program of the same place starts this one on the console and hands the system 16 bytes, which lie at this address of its own (hexadecimal). The setup unlocks that one first and passes the bytes on to RPCS3: from the player's own file, never shown, logged or kept |
| `or_from` | 0..1 | `BYTES PATH`: how long the encrypted program is, and a second path in the same place. Some copies have a file of somebody else at `from` and the game's own beside the disc's folders, for example `ORIG/EBOOT.BIN`: whichever has this length is taken |
| `code` | 1 | `generated/` and one name: where the translated code goes. Not `generated/spu` and not the name of a library |
| `spu` | 1 | a folder below `exe/` for the images of its SPU programs |
| `hooks` | 0..1 | list |
| `patches` | 0..1 | list |
| `frame` | 0..1 | list | the tables of the decrypted program's file, numbers only: `python tools/program_frame.py exe/game/EBOOT.elf lists/EBOOT.frame`. With it the setup also takes a program that is unlocked already and was written by another tool, when the same would lie in the console's memory. Without it: an unlocked program with the very same sum, or the same bytes in other gaps |

#### [system], once

| Name | How often | What it is for |
|---|---|---|
| `version` | 1 | of the console's system software from which the libraries come |

#### [library NAME], any number

A library of the system that is translated like the game. All others are the kit's own functions.

| Name | How often | What it is for |
|---|---|---|
| `file` | 1 | the decrypted library, below `exe/`, ends in `.prx`. All libraries lie in one folder |
| `sha1` | 1 | of the decrypted file |
| `bytes` | 1 | its length |
| `from` | 1 | where the encrypted one lies |
| `place` | ten times a second, on the thread that shows the pictures, only while `in_play` says yes: without `in_play` never | where the player is, for the list of the slowest places: `level` (name or number, never text that somebody has typed), `x y z` with `there = true`, `metre` (how many units make a metre, 1 without it), `look` in degrees. false: not known now. **It has to stand any value:** the game goes on meanwhile, may take the level down, and a pointer from before then names anything or nothing. So read with `copy_guest(at, to, bytes)`, which says false where there is no memory, and forget the player at a new level. Without `place` the list has stretches of a minute instead of places |
| `imports_from` | 1 | the number of its first import, 1000 to 2047. The numbers of two libraries must not overlap and none may lie above 2047: `translate_game.py` does not know how many a library has, the program stops at its start and says so |

#### [data NAME], any number

An encrypted data file of the game. Or a file of the system software that the game opens by itself: with `from = system PATH` the game finds it as `/dev_flash/PATH` (nothing else of `/dev_flash` is there). If it is a program for SPUs (the MP3 and ATRAC decoders of the console are), it is translated with the others; where the game puts it is found out while it runs.

| Name | How often | What it is for |
|---|---|---|
| `file` | 1 | where the decrypted one lies |
| `sha1` | 1 | of the decrypted file |
| `bytes` | 1 | its length |
| `from` | 1 | where the encrypted one lies |

#### [update], if the game has one

Without this section the runtime reads the disc's `PARAM.SFO` and tells the game that there is no update, and the setup does not ask for one.

| Name | How often | What it is for |
|---|---|---|
| `version` | 1 | the one that the port needs |
| `must_have` | any | length and path of a file that the installed update has |
| `package` | any | version, length and SHA-1 of a package of the update, oldest first |
| `from_maker` | 0, or as many as `package` | SHA-256 and address of the same package on Sony's server (`http://b0.ww.np.dl.playstation.net/...pkg`; the list of a game: `https://a0.ww.np.dl.playstation.net/tpl/np/TITLE_ID/TITLE_ID-ver.xml`). With it "Get what is missing" brings the update too, checked by length and sum |

#### [extra], if there is something that a player may bring besides

Optional for the player: without it the game is installed as always. With it another version of one of the programs takes the place of the disc's (the maker's update of the program, decrypted), and packages of the console's shop that need this version are unpacked into `/dev_hdd0/game/TITLE_ID`. All of it is the player's; nothing of it is in a release. Which of the two versions lies in `exe` is told by its length, everywhere: by the scripts, by the launcher, which then takes `prepare_extra.txt` as the recipe, and by the game that runs (`extra_runs` in `game.h`).

| Name | How often | What it is for |
|---|---|---|
| `title` | 1 | what the setup calls it |
| `about` | 1 | the line under it, while nothing is chosen |
| `program` | 1 | the name of the program whose place the other version takes |
| `sha1` | 1 | of the decrypted other version |
| `bytes` | 1 | its length, which has to differ from that of the disc's |
| `hooks` | 0..1 | the list of the other version, in the place of that of the program |
| `patches` | 0..1 | the same |
| `repairs` | 0..1 | the same for that of `[spu]`; without this line that one counts for both |
| `natives` | 0..1 | as `repairs`. The list for that program alone: it may name functions that the other one has not, and leave some out |
| `package` | any | the name in the shop (`EP0000-XXXX00000_00-0000000000000000`; it stands in the head of the package, and the player's licence file is called like it with `.rap` behind it) and what the player calls it |

#### [disc], once

| Name | How often | What it is for |
|---|---|---|
| `longest_name` | 1 | letters of the longest path on the disc: the setup refuses a folder that is too deep |
| `names` | 0 | a list with "BYTES PATH" for every file of the disc. Programs that copy discs cut long names or put `_` for a dot; with the list the setup gives them their true ones, also in an installation of an earlier version, and says how many files are missing. A file that some copies have in pieces is left out |
| `sample` | any | length and path of a file that every good copy has |
| `split_sample` | any | the same for a file above 4 GB: whole, or cut for a FAT drive into pieces of 1 GB, `NAME.66600`, `NAME.66601`, ..., the last one with the rest |

#### [pictures]

| Name | How often | What it is for |
|---|---|---|
| `states` | 0..1 | list of pipelines, made by `tools/shader_states.py` |
| `places` | 0..1 | where card programs lie that have no head (`CGB`) in the game's archives, made by `tools/program_places.py`. File names and numbers only. With it the setup finds them in seconds; without it only the decrypted programs of the game are searched, and the rest is met in play |

#### [spu]

| Name | How often | What it is for |
|---|---|---|
| `sizes` | 0..1 | list, made by `tools/spu/sizes.py`: how large the numbers are. For speed only |
| `natives` | 0..1 | list of SPU loops that the game does natively |
| `repairs` | 0..1 | list of mistakes of the game in its SPU programs |
| `policies_apart` | 0..1 | `yes`: a policy module that begins right behind another one, without a pointer to it, is a program of its own (it is loaded to the same place, A00). For every new game. Games that were translated before keep their list of programs |
| `not_in_picture` | 0..1 | numbers (two digits) of SPU programs that run beside the pictures, for `tools/scan/frame.py` |

#### [threads]

| Name | How often | What it is for |
|---|---|---|
| `second_cache` | 0..1 | names of threads of the game that get the second cache of a processor with two |
| `sound` | 0..1 | names of threads of the game that deliver sound (its sound engine, the mixer and the display of films): they go before other programs |

#### [folders]

| Name | How often | What it is for |
|---|---|---|
| `renamed` | any | `OLD > NEW`: a folder of the player's data that had another name in an older version of the port |

#### [start]

| Name | How often | What it is for |
|---|---|---|
| `set` | any | a variable and its value, `TMX_RING ram`: what this game is told at every start of the packed program (measured choices for speed, for example). What stands in the environment already wins, so tests can ask for something else |

## The functions

`struct GameFunctions` in `runtime/src/game.h`. The game fills its one `game` before `main` begins (`src/game.cpp`, see `template/src/game.cpp`). Every entry may stay empty.
`c` holds the registers of the calling thread of the game, `m` is address 0 of the console's memory.
A function that is called on "a thread of the game" may be called on several at once.

At the start, in this order (all on the thread that runs `main`; the settings are loaded, no thread of the game runs yet):

| Name | When | Notes |
|---|---|---|
| `settings_before` | in every program, before `user/settings.ini` is read: **no** memory, no program and no log yet | gets the whole text, gives it back put right (what an older version of the port left there). Another text is written beside the file and exchanged. The settings pages and the Configuration program read the file without `game`: give the same function to `tmx::ui::older` in the port's options.cpp |
| `rate_changed` | once at the start, **before** the memory and the program are there: it may not touch `m` | `fps`: pictures a second, 0 = as many as possible. Between two pictures if something should ever change the rate while the game runs; nothing in the kit does today, the setting counts from the next start |
| `code_ready` | the program is loaded and the table of its functions (`g_code`) is filled, but not yet handed to the translated code | here the game puts functions of its own into the table |
| `start` | right after that | the table may still be changed. The line "the game brings" follows |
| `window_start` | the window's hooks are set, just before the first thread of the game starts | `window` is false in a run without a window |

Files, the system, the network:

| Name | When, on which thread | Notes |
|---|---|---|
| `file` | every time a path of the console is looked up for reading (open, state of a file, `PARAM.SFO` of a data folder ...), on the thread that asks | `host` may be changed to another file. Not called for writing. It is called often, so it has to be quick |
| `view` | a file of the disc is opened for reading, or its size is asked, for the first time; on the thread that asks. Once for each file, the answer is kept | what the game reads instead: the file with changes that are made in memory (`FileView`), of another size if need be. `file` reads the player's own, which is never written; it may only be used while the call lasts, and `read` is handed one of its own. nullptr: the file as it is |
| `damage` | a table, not a function; `damage_count` says how long it is. Read when a file is opened for reading | 16 bytes at a place that are damaged in some copies, and the right ones. Mended only if the damaged ones stand there exactly |
| `network_started` | `sceNp2Init` has just done its work, on the thread of the game that called it | the lock of the network library is held: call nothing of it |
| `language` | the first time the game asks for a setting of the system, on that thread. Once: the answer is kept | the console's number, 1 = English. Without it: 1 |

Code and waiting:

| Name | When, on which thread | Notes |
|---|---|---|
| `code_hook` | at each place of `patches.txt` with `first` or `instead`, if its group is on, on the thread of the game that comes there | `at` is the address. Return true if the place is known, else the program stops and names it |
| `spu_place` | when the first SPU thread or raw SPU is made, and by the native versions | where a translated SPU program lies in the version of the game that runs, if that is not `p.guest`. For ports that know several versions of a game |
| `waits_for_job` | a thread of the game begins to wait at a queue without a limit of time. The lock of the queue is held: do not wait, call nothing of the kernel | true: this is a wait for a job that may have been forgotten; then `job_left_behind` is asked every 2 ms. Only asked if both are filled |
| `job_left_behind` | every 2 ms in such a wait, the same thread, the same lock | true: a job lay there. The wait ends with an empty event |

Pictures:

| Name | When, on which thread | Notes |
|---|---|---|
| `display_set` | `cellGcmSetFlipMode`, on the thread of the game that calls it | usually the last call when a game sets up its display |
| `marked` | the thread of the graphics commands: it came to a report of the kind 0x70 + number | only for a game that waits for the answers of the last picture before it begins the next one, together with the next two (see CHANGES.md) |
| `asked` | the same thread: a question for the number of pixels seen | the place of the answer |
| `reported` | the same thread: such an answer was written | in the order of the questions |
| `flip` | the game asks for the next picture, on the thread of the game that asks | before the flip is written into the queue |
| `reader_leaves` | every `cellGcmAddressToOffset`, on the calling thread | true: this call comes when the game is about to overwrite the jump at which the reader of the queue waits; the reader goes on first |
| `card_start` | the renderer has started, on the thread "graphics" | not in a run without drawing |
| `card_stop` | the card is idle and is about to be given back, on the thread that ends the renderer: "graphics" | |
| `vertex_program` | a draw comes after other words of a vertex program were sent; on "graphics". Often, so quickly | the steps of another program are written to `to`, and it is used from its first place on; the answer is how many. 0: the program that was sent. The answer may change at any time. Such programs are not in the list of `states`: they are learned in play |
| `scaled_copy` | before every scaled copy of the graphics chip, on "graphics" | true: the game has done the copy itself |
| `flat` | every draw, on "graphics" | the part of the width it takes and where it begins (0 to 1), for signs in a picture wider than 16:9; `alone`: it is a film or the like, what is beside it becomes black. Without it, or with 1 and 0, nothing changes |
| `standard` | when the first `user/settings.ini` is written, for every setting of the kit's table | the value that this game wants there; nullptr, or one that the setting does not take: the kit's |
| `option` | a setting of `[picture]` that the kit does not know was changed while the game runs. On any thread: a menu, "graphics" in tests | false: there is no such option or value |

Players. A port is a controller of the console, 0 to 6:

| Name | When, on which thread | Notes |
|---|---|---|
| `first_port` | often: when the game reads controllers, and from the kit's own threads for keys and pictures of buttons | -1: nobody plays |
| `where` | the same | what this player does now: a number of the table in `input.h`. The table still is the first game's, see `STILL_OF_TM.md` |
| `scheme` | the same | which button layout is chosen: a number of the same tables |
| `in_match` | at every picture on "graphics" until it was true once, and on the window's thread when the player closes the window | true: something is lost by leaving. Then the player is asked |
| `players` | from the thread of the devices, before every look at the controllers | the ports that have a player of this PC in the game now, a bit for each; 0: not known. Two controllers that both have a player are never taken for one |
| `hands` | at every look of the game at a controller, after the player's own buttons | may change what the game is told: `(port, press[16], stick[4])`, 0 to 255. For a button that is to work another way than the game knows, as a zoom that holds or crouching by one press. Leave the button alone when the game shows that it has another job |
| `triggers` | from the thread of the devices, about a hundred times a second while the option `adaptive_triggers` is on | what lies in the triggers of this player now (`input::Feels`), for a DualSense |
| `happens` | from the thread of the devices, about a hundred times a second while the option `haptics` is on full | what is happening to this player now (`input::Happens`, haptics.h): engine, ground, turbo from 0 to 1, and counters of shots and blows that only grow. Without it "Full" is as "Vibration" |
| `in_play` | from a thread of `pause_self.cpp`, every 10 ms while the window is behind or the controller is gone | `paused` only together with `in_play`. `in_play`: one player of this PC is in the middle of the game and its clock runs; `paused`: the game's own pause is on. Then the game stands still while a reason lasts. Without them START is pressed once, if `where` says that somebody plays. The list of the slowest places (`slow_places.cpp`) asks `in_play` and `paused` too, ten times a second in every start, on the thread that shows the pictures; `in_play` alone is enough for it. They may take a lock for a moment, but never wait for a picture. If `in_play` forgets the player in a long picture, that is allowed for: it has to say yes again within 0.4 s after it |
| `paused` | the same | see `in_play` |
| `place` | ten times a second, on the thread that shows the pictures: only read numbers, wait for nothing | where the player is, for the list of the slowest places: `level` (name or number, never text that somebody has typed), `x y z` with `there = true`, `metre` (how many units make a metre, 1 without it), `look` in degrees. false: not known now. Without it the list has times and numbers, but no places |
| `clock` | ten times a second, and with every picture while a speed run is measured (`TMX_MEASURE`), on the thread that hands the picture over: only read a number | the game's own time in seconds: the sum of the steps it really took. It stands in a pause and may jump at a new level. `tools/speed.py` compares it with the real time: a game that runs too fast or too slowly does not count |

`first_port`, `where`, `scheme`, `in_match` read the game's memory while the game changes it. They must stand any value they find.

### The page EXTRAS (`tricks.h`)

Not in `GameFunctions`. A port that has extras sets `tricks::here = true` in a static start, gives the whole console paths of its own files that belong to the saved games to `tricks::files()`, puts the rows (`[extras]` on, levels, unlocked, weapons, invincible, ammo) on the page "Extras" of its options.cpp, and asks `tricks::on(tricks::AMMO)` where it does the thing. `on()` without a word: this start is one with extras. The kit does the rest: the choice is made once in a start and handed to the other programs of the game, saves lie in `user/extras`, no trophy is given. With two players on one PC the game's part has to keep its notes for each of them.

**In tests:** a test of the game that starts the renderer or the runtime without `src/game.cpp` has to fill the entries that it needs by itself, above all `scaled_copy` and `card_stop` beside `card_start`. An entry that is forgotten is no error: the effects then simply never begin.

## The lists

Lines in the `.txt` lists: what stands behind `;` is explanation, empty lines count for nothing.

| List | Line | Who reads it | What a mistake does |
|---|---|---|---|
| hooks | `ADDRESS`, hexadecimal: a function of the program that asks the table first, so that `code_ready` and `start` can take it over even from direct calls | `ppu.exe --hooks` | an address at which no function starts is refused with its line |
| patches | `ADDRESS OLD NEW GROUP`, hexadecimal. NEW is an instruction, `first`, `instead`, or a rule for time (`tick`, `turn`, `hit`, `step`, `*f1`, `^f1`, `~f1`, `/r6`, `#r3`; see the head of `tools/ppu/main.cpp`), or `device`: this `lwz` or `stw` reaches a register of a raw SPU (`tools/scan/raw_spu.py PROGRAM.elf` finds them and writes the lines). `hit` asks `code_hook` with the address + 80000000: the game puts 1 into `c.pad0` if the call is to be made. `=NAME` behind the group and lines `ADDRESS hook =NAME`: the list of another version of the game, NAME is the place in the version that the runtime names. GROUP: `ALWAYS`, `FPS` (on unless the rate is 30), `RING` (with TMX_SOUND_RING=16) or `TEST` | `ppu.exe --patches` | another instruction at that place is refused |
| states | made: rows of 44 numbers, nothing of the game | the compiler, into `runtime/src/pipes.cpp` | a list that is named and not there stops the build. Without a list the game learns its pipelines while it is played |
| sizes | made: JSON | `tools/spu/translate.py` | changes the speed, never a result |
| natives | A loop: `IMAGE SHA-1 ADDRESS FUNCTION changes REGISTERS reads REGISTERS`. A whole function: `IMAGE SHA-1 ADDRESS FUNCTION function`, with `jumps` behind it if it may go on at another place. A piece inside a function: `IMAGE SHA-1 ADDRESS FUNCTION until ADDRESS changes .. reads ..`. A place that has to be enterable: `IMAGE SHA-1 ADDRESS entry`. A program that is translated closely: `IMAGE SHA-1 closely`. What the functions look like: the head of `tools/spu/natives.py` | `tools/spu/translate.py`, and the compiler for both halves | another program with that name, or an address without a loop, is refused |
| repairs | `IMAGE SHA-1 ADDRESS OLD NEW`: one instruction of an SPU program (ADDRESS: in local store, as it is linked) and the one that takes its place. For real mistakes of the game only, with the reason behind `;`. The translation has the new word, and the runtime puts it into the image in memory before the first SPU starts (the log says so) | `tools/spu/translate.py --repairs` | another program with that name, or another instruction at that place, is refused |

Each program has its own hooks and patches. Addresses hold for one version of one program.

**The line at the start of the log** (`runtime/src/brings.cpp`) says what is at work:

    the game brings: 5 hooks, 20 patches, 2 functions taken over, 1 of 1 native SPU loops, 100 pipelines, 21 of 23 functions of game.h, without: card_stop

The numbers of hooks and patches are those of the lists when the program was built. The player's half is made from the copies of the lists in the release; `make_release.ps1` refuses a program that is older than a list.
A list that is not named reads "no hooks"; an entry that is empty is named behind "without:". The game's own test should know what this line has to be.

## A new game in ten steps

"Kit" is the way from the game's folder to the kit, for example `../kit`. Nothing here downloads anything or needs a key.

1. Copy `kit/template` to a folder beside the kit, for example `F:/games/mygame`. Copy it: the kit's own folder is never a game.
2. Decrypt the programs of the disc (with the update, if there is one), the system's libraries and encrypted data files. Put them below `exe`. No keys in the project.
3. Fill in `game.txt`: title, title id, for each program its start path, SHA-1 and length. Check it: `python Kit/tools/game_file.py`.
4. Build the translator: `bash Kit/build_tools.sh`. Then a first look: `python Kit/tools/scan/scan_eboot.py`, `python Kit/tools/scan/spu_programs.py exe/game/EBOOT.elf exe/game/spu`. What stands under UNKNOWN is not translated: find out what it is before going on. Four kinds are known: ELF files, SPURS jobs, SPURS policy modules, and modules with a header that says for which place of local store they are linked.
   `translate_game.py` also says what it left out: "not translated" instructions and "jumps out of the image".
5. Find out which libraries of the system the program imports. Those that start SPU programs of their own are translated (`[library]`), all others have to be functions of the kit. `tools/nid/names.txt` gives the numbers their names. A program without the block of process parameters is loaded too; its SDK version is ~0 then.
6. `python Kit/tools/translate_game.py`. It says for each list whether it is used. "unsupported" must be 0 for every program.
7. `python Kit/tests/syntax.py`: do the kit and the game's sources fit together? Then build: `build_game.py`, `build_spu.py`, `build_runtime.py` in `Kit/tools`.
8. First start: `build/runtime/tmx.exe` with `TMX_SECONDS=60`, `TMX_LOG=FILE`, `TMX_HIDDEN_WINDOW=1`. Read the log from the top. The first call that is missing stops the program and is named. Write it in the kit, with a test, without the game's name, and start again.
9. When it draws: record frames (`TMX_CAPTURE`) as test material. Play; then `shader_states.py` for `[pictures] states` and `sizes.py` for `[spu] sizes`. Add functions to `src/game.cpp` one at a time, each with its reason.
10. Write `tests/kit_words.txt` and run `python Kit/tests/clean.py`: nothing of the game may stand in the kit. Then the setup and the release: icon, `README.txt`, `launcher/build.py program tests`, `make_release.ps1`.

A change of the kit for a new game must not change an older one: its generated code stays the same bytes, and its tests are run again.

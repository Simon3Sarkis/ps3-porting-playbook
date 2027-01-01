# The standalone setup for Steam Deck and other Linux

Rule 5.8 of `PLAYER_STANDARD.md`: one download that installs and plays the game from the player's own copy, without Windows, Wine or Proton. Folder `linux_setup`. First used on 26 December 2026.
Measured on a Steam Deck (first game, 645 files of translated code, 118 MB of machine code): 13 min 22 s for translating and compiling alone, 14 to 20 minutes for the whole installation (849 s as text, 902 s in Gaming Mode, 763 s over an installation of the add-on without disc and RPCS3); at most 80 C, never less than 10.9 GB of memory free.

## What is what

| Place | What |
|---|---|
| `engine/app.py` | starts it: the window, or `--install`, `--look`, `--repair`, `--prepare` (RecompLauncher) as text. `Setup` holds what the player chose |
| `engine/pages.py` | the pages and what the buttons do. Long work on a thread; `PORT_SCRIPT` drives it for tests and pictures |
| `engine/find.py` | looks through the one folder and through this device (the player's RPCS3 and its settings, an installed version) |
| `engine/build.py` | the steps: RPCS3, update, decrypt, translate, compile, disc, finish, shaders. Goes on where it was; `files.json` last |
| `engine/rpcs3.py` | the player's RPCS3 without window and internet, in a folder of ours |
| `engine/ps3.py`, `fetch.py`, `desk.py`, `child.py`, `words.py` | open headers of PS3 files; downloads; where it goes, menu, Steam; programs that end with us; languages |
| `window/main.cpp` | draws the pages (SDL 3, Dear ImGui, the processor). It knows no game. `window/build.sh` builds it with the game's own `src/art.cpp`, `overlay/cursor.h` and font: so the look is the game's |
| `setup.sh` | what the player starts: checks glibc and rights, runs our own Python |
| `tests` | see below. All with a made-up game, files of some KB |

## What a game brings: `game/`

- `game.py`: title, id, sizes of some files of the disc, number of files, packages and sums of the update, sums of the decrypted programs, commands of the translators, flags of the compiler, addresses of the three downloads, how long the steps take. The first game's is the pattern; every name in it is used by the engine, none may be missing (`tests/made_game.py` shows the least).
- `words_fr.json`, `words_es.json`: only the texts of `game.py`.
- `files/`: what goes into the installation as it is: the Linux program without a line of the game, `start.sh`, icon, controllers, first settings.
- `saves.py`: only if saves of RPCS3 can be taken along (`look`, `of`, `waiting`, `bring`, `first`).
- `top/`: what lies beside `setup` in the download: README, licences, the two starters, `recomplauncher.json`.

**Names.** `DISC_NAMES` (optional): every file of the disc, [(bytes, name)] or, with `ps3.names_of(text)`, [(bytes, name, sum)]. Images and copies whose names another program has cut get the true ones, and so does an installation that was made of one (`build.names_rightly`). `DISC_NEEDED`, `DISC_FORMS`: what the game cannot do without.

**Programs that are unlocked already.** `FRAMES` (optional): `{SHA-1 of the program: the text that tools/program_frame.py made of it}`, so that a program written by another tool is known too. `opened.py` decides; `find.py` also takes an unlocked program or library that lies by itself, and the library of another of our installations on this device.

**Where it goes.** On a desktop a folder beside the unpacked download, if programs can be started there and there is room; else, and always in Gaming Mode, the home folder. Who has the game keeps the place. Files are chosen in the desktop's own window (`picker.py`), or on our own page.

An Xbox 360 game needs only the steps `disc` and `finish`: leave the others out of `SECONDS` and `encrypted`. NOT TRIED.

## What comes along in the download

Clang and LLD 20.1.8 of apt.llvm.org with all their libraries (259 MB, 80 packed) and Python 3.12 of Ubuntu 24.04 (24 MB): nothing of the player's system is used but the C library, 2.38 or newer. `pack_llvm.sh` and `pack_python.sh` of the first game's work folder take them out of WSL.

## Learnt

- **The same machine code as on Windows:** with the same flags every section of the library is the same, byte for byte. Only `.comment` and the build number differ. So a game that is proven on the Deck stays what it is.
- **RPCS3's AppImage breaks at a blank in a folder's name** (its script `checkrt`). It is unpacked (no FUSE needed) and gets a second name without blanks in `/tmp`.
- **RPCS3 before about 0.0.44-20783 refuses `--installfw` without a window.** 0.0.38 does decrypt and unpack packages. The page offers the pinned build.
- A Linux without `libOpenGL.so.0` (WSL): an empty library of that name is enough, nothing is drawn.
- RPCS3 keeps everything below `XDG_CONFIG_HOME`, `XDG_CACHE_HOME`, `HOME`: point all of them to a folder of ours. It has no `RPCS3_CONFIG_DIR` there.
- Line of a list that says what is wrong counts as "no": never `a or b` between such lines. A damaged file was called "not found" until a test said so.
- The place is chosen once, when INSTALL is pressed. Asked again later, the log that lies there already made it "taken" and a second folder came.
- The Deck's controls come as keys and as a controller at once on the desktop: a second press from another source within 90 ms is the same press.
- `assert` and `__FILE__` carry folders of the PC into programs: `-DNDEBUG`, `-ffile-prefix-map`. `-Wl,--no-undefined` for every library.
- Through WSL's `/mnt` ten thousand small files take a quarter of an hour. That is Windows' shared drive, not the setup.

- **"Install again" deleted what the translators had laid beside the programs** (nothing was translated anew, so nobody listed it) and the game no longer started. The made-up game of the tests wrote nothing there and could not show it. A made-up game has to do everything that a real one does.
- Repair never deletes first. What is damaged stays until the new one takes its place, or it is said what is needed.
- The last step (new files take their places) is written down before (`moving.json`) and can be done again from any point.
- A second name (hard link) for the player's own file means one damage in both. After fetching a damaged file again its sum is compared with the old one.
- A folder that was begun and not finished is ours too, else going on after a restart begins anew beside it. **But only when it says so:** `engine/whose.py` is the one place that tells whose a folder is (the name in `files.json`, in `~setup/at work`, the program beside start.sh). Until 30 December 2026 an empty `~setup/busy` was enough, every finished installation kept one, and one port was installed over another one, whose program and data were deleted. Whoever writes a new way to choose a folder asks `desk.not_here`; `build.finish_moving` asks once more before the first file is replaced
- A Linux may have libavcodec without H.264 (Fedora): outside SteamOS our own decoder is always used. It has to know every kind of film the game has: cellSail's need MPEG-4 part 2 and MP3 too. `linux_setup/pack/pack_films.sh` builds it from the sources, and its `--check FOLDER` belongs into every packing. A library with H.264 alone stopped a released game at its first film on every Linux but SteamOS, and the tests on the Deck could not show it. Play the installed game on another Linux (WSL draws with the processor: allow three minutes) before a release.
- The software renderer (lavapipe, WSL) shows menus, films and signs right, the scene of a match not. The same shaders, made by our small library, are right on the Deck's chip.

## Tests

`tests/find_test.py`, `chain_test.py LLVM` (and `mutants.py LLVM [HOW MANY AT ONCE]`: known faults put in, all noticed), `pages_test.py LLVM WINDOW`, `easy_test.py LLVM` (copies that are unlocked already, locked or changed; what is fetched; needs tools/program_frame.py), `fetch_test.py`, `picker_test.py`, `words_test.py ENGINE GAME`: in Linux, in the home folder of WSL and not on /mnt/f, which takes AUDIO and audio for one folder, a minute each at most, no internet, nothing of a real game.
On the Deck: everything behind the lock; the hidden KDE screen (`deckside/hidden.sh` of the first game) shows and drives the real window without the person the port is for seeing it. No test process has the name of the game's program.

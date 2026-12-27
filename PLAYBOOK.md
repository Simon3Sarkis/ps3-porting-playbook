# Playbook: from a PS3 disc to a PC port

"The first game" is Twisted Metal (2012), a vehicle combat game. "The second game" is another port with the same tools, not released yet.

**With the toolkit:** each step says below what `kit/` already does for you. How to use it stands in [`kit/README.md`](kit/README.md) and [`kit/docs/INTERFACE.md`](kit/docs/INTERFACE.md).

Words used here: **PPU** is the PS3's main processor, **SPUs** are its helper processors, **RSX** is its graphics chip, **SPURS** is Sony's scheduler for SPU work.

## The whole way on one page

| | Step | Can start when |
|---|---|---|
| 0 | Choose and check the game | you have candidates |
| 1 | Set up the workplace | a game is chosen |
| 2 | Bring in the game: copy, decrypt, verify | 1 |
| 3 | Translate PPU and SPU code | 2 |
| 4 | First start and system layer | 3 |
| 5 | Steering and recording tools | the game runs without a picture |
| 6 | Pictures: the renderer | 5 |
| 7 | Play all of it by script | 6 |
| 8 | Map of one frame, then three decisions | a typical scene can be reached |
| 9 | Speed at the console's own rate | 8 |
| 10 | Effects on the graphics card, high resolution, wide pictures | 8 |
| 11 | Unlocked frame rate | 8 |
| 12 | Controllers, keyboard, button pictures | 6 |
| 13 | One program: setup, settings, menus, shaders | 6 |
| 14 | Linux and Steam Deck | compile for Linux from the first join |
| 15 | Join, last checks, release | all |

**What the toolkit brings to each step**

| Step | In `kit/` | Still your work |
|---|---|---|
| 0 | `tools/scan`: survey of the program, SPU programs, raw SPU use | the judgement |
| 1 | `template`, `tools/run_queue.py` | your folders and rules |
| 2 | `tools/game_file.py` checks `game.txt`; the setup finds and checks copies | the list of your game's files |
| 3 | `tools/ppu`, `tools/spu`, `tools/translate_game.py`, tests of every instruction | new instruction forms |
| 4 | `runtime`: memory, threads, files, SPUs, sound, saves, films, offline answers | the calls your game needs that nobody has written |
| 5 | scripted buttons, hidden runs, recordings of frames and jobs | the way into a typical scene |
| 6 | the Vulkan renderer and shader translation | new formats and shader forms |
| 9 | quick SPU code, exact waits, a fast graphics thread | what your game does differently |
| 10 | scales and shapes | your game's own effects, one compute pass each |
| 11 | rules for patches (`docs/INTERFACE.md`) | finding every place that counts frames |
| 12 | SDL input layer | actions, button pictures and texts of your game |
| 13 | the one-folder setup, repair, update, fault report, settings program, shader step, guide maker, release script | your game's rows, look and icon |
| 14 | `linux_setup`: a setup that installs the game on the Deck itself | the game program for Linux (see `steam-deck/` in Twisted Metal's source), your `game/` folder |
| later | [`features/`](features/README.md): upscaling, HDR, photo mode, trophies | hooking them in |

Steps 9 to 13 can run side by side. The reading for step 11 needs no graphics card and starts with step 0.

**Where the work went in the first game** (a rough measure, by the amount written; tests, joining, frame rate and Steam Deck grew a lot afterwards):

| Part | Share |
|---|---|
| Speed: SPU code, SPU runtime, graphics thread | 17 % |
| Setup, one program, menus | 14 % |
| Renderer, first version | 13 % |
| Translators, first start, most of the system layer | 11 % |
| System libraries and their review | 9 % |
| Controllers, keyboard, button pictures | 8 % |
| Effects on the card | 7 % |
| Unlocked frame rate | 7 % |
| Shader preparation, wide pictures, comparison with footage | 6 % |
| Playing through it, hunting faults | 5 % |
| Joining all parts | 3 % |

The first match drew after hours. Getting from "very fast in a private build" to a version we dared to hand over took about half as long again, and most of that time went into frame rate faults, joining and tests. Plan for it.

---

## 0. Choose and check the game

Do this before promising anything. It only reads files. Survey several candidates: we chose first and surveyed second, and the game turned out harder than expected.

| Question | Why it matters |
|---|---|
| Which engine and middleware? | Havok, Scaleform, Edge and the like bring known problems and known file formats |
| How do SPU jobs start: SPURS tasks, SPURS jobs, raw SPU threads? | Each kind needs its own support. Raw SPUs are driven through hardware registers |
| How many programs has the game? | Some have more than one, and switch between them |
| How old is its SDK? | Early games use older forms of many system calls |
| Which imports does your system layer not have yet? | This is the real size of step 4 |
| What do the SPUs do to the picture? | Decides step 10 |
| How does the game count time? | Look for a frame cap, for 1/30, 1/60, 0.033, for a count of vertical syncs. Decides step 11 |
| Which work is started and never waited for? | A freeze waiting to happen at high frame rates |
| Which middleware has its own queue between PPU and SPU? | Ask where a task is counted and where it signs off |
| Which sleeps and polling loops run in every frame? | They decide speed on the PC and watts on the Deck |
| How many draws and SPU commands has a heavy frame? | Shows the ceiling of the graphics thread. Our first game: about 2,300 draws |
| How are the menus made? Where are the button pictures? | Textures, font sheets, Flash, texts, archives: we found five places |
| What needs a server? | Must get clean offline answers. A mainly online game is a bad candidate (our conclusion) |
| Does the emulator run it well? Is there good console footage? | You need a reference that is right |

**Done when:** one page with the answers, the three greatest risks, and a yes or no.
**Test:** a second reader confirms the counts from the raw files.

**Commands:** `python kit/tools/scan/scan_eboot.py EBOOT.elf`, `spu_programs.py EBOOT.elf FOLDER` (read what it lists under UNKNOWN), `raw_spu.py EBOOT.elf`. For comparison, our first game: 3,275,160 instruction words, at least 30,250 functions, 450 imports in 33 libraries, 42 SPU programs with 337,453 instructions.

## 1. Set up the workplace

- One folder per game beside the toolkit. A work folder for builds, runs and dumps on a large, fast drive.
- One queue for the graphics card. Builds at low priority. All of it before the first automated run.
- See what ONE run leaves behind. Our first game writes a disc cache of 500 to 700 MB each time; within a day the drive was full.
- The originals are read only.
- Sources go into version control. Game files, translated code, recordings and firmware never do.

**Done when:** an empty game project builds, and the toolkit's own tests pass.

## 2. Bring in the game

1. Copy disc and update, compare names and sizes.
2. **Unpack every archive once and check every block.** Our copy had 16 damaged bytes in one level file, and that level could not load.
3. The player's own RPCS3 decrypts the player's own files. No keys in the project, ever.
4. Note edition, update and SHA-1 of every program. The setup checks exactly these later.
5. Decide which version you build: addresses hold for one edition and one update only.

**Done when:** a list of all files with sizes and hashes, and "all archives whole" or a list of damaged blocks.
**Test:** change a byte on purpose. The check must find it.

## 3. Translate the code

Translate the PPU program, the SPU programs, and Sony's SPURS libraries with the same tools. Translating SPURS instead of rewriting it was the right choice: the game finds the scheduler it was made for.

**Done when:** nothing is unsupported, everything compiles, and all of these are at 0 differences:

| Test | Our result for the first game |
|---|---|
| every PPU instruction form the game uses, against an independent model | 251 forms |
| decoding against LLVM | about 517,000 words, only two Cell instructions unknown to LLVM |
| whole C programs, compiled for PowerPC and translated | 0 differences |
| every SPU instruction the game uses, against an independent model | 188 instructions |
| the game's own SPU code, translated against interpreted, random input | about 73,000 finished runs a seed |
| planted mistakes | 147 of 147 noticed |

Run them again for every new game: it uses other instruction forms.

**What went wrong**
- **The compiler removed loops that wait for another processor**, because their loads were ordinary ones. Loops that wait through a small delay function need the same care.
- An SPU function whose return address was overwritten must be treated as finished. Without that rule sound and picture stopped in the first second.
- The compiler folds float operations on constants without knowing the SPU's rules.
- Planted mistakes were matched by text. After a rewrite the texts no longer fitted and the test silently tested less. "Not found" has to mean "failed".

## 4. First start and system layer

1. Start the program. Everything you haven't written stops it with its name, registers and the place of every thread. **Never answer an unknown call silently.**
2. Write what it asks for, in the order it asks.
3. Let two others try to prove the result wrong.

Order in the first game: memory, threads, locks, files, module loading, graphics memory and command queue, display and sound settings, SPU threads, SPURS, then controllers, saves, sound, network, films, fonts.

**Done when:** the game runs for minutes without a picture, starts its films and sound, and nothing stops it.
**Test:** a stress test of the system layer, and many whole starts: with 2 processors, under load, without a frame limit. Dozens of starts find the common faults, only hundreds the rare ones.

**From the first day:** waiting as a part of its own with a Windows and a Linux side; a watcher that dumps a game that stands still; a log line for every SPU rest over 20 ms.

**What went wrong:** nearly all of our hardest faults were here. See [LESSONS.md, section 4](LESSONS.md#4-the-games-threads-against-ours).

## 5. Steering and recording, before the renderer

These tools paid for themselves many times:
- Buttons by script, tied to log lines and not to the clock.
- Hidden runs: no window, no sound, a time limit, a fresh save folder, a log of their own.
- Pictures at given moments, times per frame.
- **Recordings of whole frames** (graphics commands and memory) and of SPU jobs (program, local store, transfers), and a small program that plays them again without the game.
- A timeline of all threads for a few frames.
- A short, sure way into a typical scene.

Record at least: menu, level, crowded level, film, loading, split screen, pause. Also record what the SPUs write back, or a replayed frame is incomplete.

**Done when:** one command brings a hidden game into a typical scene, takes pictures and ends by itself; recorded jobs replay with 0 differences; a game stopped on purpose leaves a dump you can read.

## 6. Pictures

The renderer reads the RSX's registers and draws with Vulkan. Parts: registers, textures and vertices, shaders, surfaces, draws. Fix one shared header first, then the parts can be built side by side.

1. Replay recorded frames with the validation layer: 0 messages, 0 unknown registers, 0 lost draws.
2. Run the game and look at every kind of screen yourself.
3. Compare with console footage, level by level.
4. Prepare shaders ahead of time now, not at the end.

**Done when:** all screens look right, and the log names nothing unknown.
**Test:** a second, slow implementation of the shaders on the processor that checks the first.

**What went wrong:** [LESSONS.md, section 5](LESSONS.md#5-pictures).

## 7. Play all of it by script

Every level and mode, winning, losing, dying, saving, loading, films, options, split screen, unplugged controllers.

A one-minute tour of each level is a good start but proves little. In the second game every level had been toured and called fine. A program that really played them then got stuck in one: some opponents had ended up outside the level, and the game waited for them. See [LESSONS.md, section 8](LESSONS.md#8-a-program-that-plays-the-game).

- **Sound:** record the output and compare it with the source.
- **Saves:** write through a second file, so that a crash can't destroy one. Test closing the window while saving.

**Done when:** a list of all levels and modes, each with "played, pictures looked at" or "not reached".

**Three tests that every game can use** (the game brings only its way to a place, and the text in its log that says it is there):
- `kit/tests/rows/rows.py` changes every row of the settings in the running game and asks: was it taken, is it saved, does it show in the picture, its sharpness, its size or the frame rate? Stand in the running game for it. Behind our pause menu, which shows a still picture, 21 rows seemed to do nothing.
- `kit/tests/trips/trips.py` makes the same change of place 20 times, at several frame rates and also with few processor cores, and says "M of N". Film to level, level to film, menu to level.
- `kit/tools/rate_scan.py`: see step 11.

- `kit/tests/pictures.py`: fixed places of the game, photographed for every version. It learns from three good pictures what moves by itself, and shows what no longer looks as it did.
- `kit/tools/memory_check.py -- TEST`: any test of the kit with AddressSanitizer.

**When a fault comes in, this order saves time**
1. `kit/tools/read_report.py REPORT.zip`: which PC, what stopped, who waited for whom, seen before or not, when it was slow. It found in a second that two freezes of a player were the same fault.
2. `kit/tools/replay.py`: every start keeps a small tape of what the game got from the controllers (7 KB for one match). The tape waits at films and levels, so it works on a faster or slower PC. Menus, films and level changes come back. A long fight doesn't, because threads never run the same way twice, and neither does what the game picks at random.
3. `kit/tools/which_change.py`: which recorded change broke it? It halves the list of versions, builds and tests by itself.
4. `kit/tools/timeline.py` with [Tracy](https://github.com/wolfpld/tracy): every wait of every thread, in words or as a picture. For stutter and standstills.

## 8. Map of one frame, then three decisions

Record a few frames of a heavy scene with all threads. Work out which stage waits for which. Check it by making one stage twice as slow and seeing what the frame loses.

In the first game a frame of 52.5 ms was one row of SPU stages, 40 ms of it on the SPUs. The graphics card had nothing to do with it.

**Decide now:**
1. **Effects:** do SPU programs work on the finished picture? Then plan them for the graphics card from the start.
2. **Rate:** what counts frames, what counts time?
3. **Waits:** which hand-overs poll with a sleep? A `usleep(40)` really took about 515 microseconds for us.

## 9. Speed at the console's own rate
**First ask whether the game's thread and the drawing thread really run beside each other.** Do this as soon as the game draws, before you make anything faster:
1. Slow one of them down on purpose: `TMX_SLOW_DRAW=NS` makes each draw so many nanoseconds longer. Then make the game's main thread longer by the same time. If **both** make the frame longer, they work one after the other, and no work on either alone helps much. Our second game was like that: its main thread waited for the answers of the last frame's visibility tests. Using the last answer and asking again at once brought 7.79 ms to 6.19 ms per frame (`marked`, `asked` and `reported` in `kit/runtime/src/game.h`).
2. Measure one game alone, at the rate it will be played, and write down the card's state (`nvidia-smi`: pstate, memory clock). A strong card with little to do saves power, and then everything the drawing thread writes into the card's own memory takes about twice as long. `TMX_RING=ram` keeps the vertices in the PC's memory instead: 7.5 ms to 4.6 ms of drawing in one place. Several test games at once keep the card awake and hide this.
3. `TMX_SKIP_DRAW=SECONDS` stops drawing after that time and shows the most that can be won on that side.


In the order that helped us:
1. Quicker translated SPU code: registers in variables, ordinary floats assumed and checked. 2.4 times faster with AVX2, 3.1 times with AVX-512.
2. Exact short sleeps, and waits on a cache line instead of spinning.
3. The graphics thread: from about 8 microseconds a draw to about 3.
4. Native versions of single SPU programs, but only those that step 10 won't move to the card.

The first game went from about 50 ms a frame to its own limit of 33.4.

5. **Let the compiler see what really runs.** In the second game the code was laid out by a profile of real play. One spot went from 135 to 148 FPS, and from 47 to 101 with only four processor cores. The profile comes from the game's code, so it stays on your PC.

Before you make draws faster, sample the drawing thread. In the second game 15 of 26 ms were spent on other things ([LESSONS.md, 5.8](LESSONS.md#5-pictures)).

**Done when:** the limit holds in the heaviest scenes. Report the slowest 1 % and the longest frames, not only the mean.
**Test:** every speed-up needs a test that would notice a wrong result.

## 10. Effects on the card, high resolution, wide pictures

**Effects.** Work out the formulas, record the pictures between the stages, write one compute pass per SPU program, and compare each pass and then the whole chain with the recorded SPU output. Then switch the SPU programs off and drop the copies to main memory.

Result at 720p without a limit: 50 to 73 FPS before, 227 to 240 after (240 is the port's own cap). At least 92.9 % of all values were equal, nearly all others one step off.

**High resolution.** Every size in the renderer is the console's size times a scale. Depth and numbers stored in pictures are never averaged. If SPU effects still run at the console's size, a larger scale sharpens nothing.

**Wide pictures.** Change the camera's angle, keep the vertical view, bring flat things back into shape. Check menus, films, fades, names over objects, split screen, texts at the edges, and objects that vanish at the sides.

**Upscaling and HDR** build on this step: both need the game's effects on the card. DLSS, FSR and XeSS: [UPSCALING.md](UPSCALING.md). HDR and photo mode: [features/README.md](features/README.md).

**Done when:** effects, sizes and shapes can change while the game runs, and every screen was looked at in 16:9, 21:9, 32:9, 16:10 and split screen.

## 11. Unlocked frame rate

Goal: any rate and a changing rate, real frames, the right game speed.

**The kinds of places that count frames, as a search list**

| Kind | Example |
|---|---|
| The frame's own clock | a fixed wait for two syncs, a lower limit on the time step |
| A fixed time step handed to menus, films, timers | 1/30, 0.0333 |
| A fixed amount per frame | angles, heights, opacity, scrolling |
| A fixed share of the way per frame | cameras, aiming, exposure. Shared smoothing helpers are the richest find |
| "Keeps x of its speed" per frame | grip, spin, air |
| Counted frames | blinking, tasks after N frames, "is it my turn, every 16th frame?" |
| Hits once per frame while touching | beams, fire. One weapon was about 5 times too strong at 144 FPS |
| Repeat times rounded up to whole frames | fire rates |
| Moments in the future, "now + time" | weapons, over 70 places |
| Things that a short frame falls through | an age of 0 stopped the game above 60 FPS |
| The step of the physics | give it the real time, not a smoothed one |
| Loading that waits N frames instead of for the chip | pink textures |
| Memory used again after N frames while a job may still read it | a rare freeze |
| Recorded input or movement, one entry per frame | a scripted scene that is over after a quarter of the time |

**What each way of searching misses.** Constants find the clocks and counters. Following a value that is read, changed and written back finds the shares and amounts. Measuring in the game finds what nobody thought of. A counter on every changed line shows which cures never ran.

**Steps**
1. Keep the original behaviour as an option. Changes are data, not edits of translated code.
2. Give each place its real time. Keep a remainder where the game rounds.
3. Give the game at most 1/20 s per frame. Below 20 FPS it slows down instead of throwing things about.
4. Compare the same scripted play at 30, 45, 60, 75, 120, 144, 200, 240 and at a jumping rate, by numbers from the game's memory: distance, speed, braking, jump height, shots a minute, damage given and taken, how opponents aim.
5. A second reader judges every cure. Of 553 changed lines, 8 were wrong.

**Done when:** all measured values lie within limits you set beforehand, for every character and vehicle, at every rate.

**Let a tool look, not only your list.** All of the lists above need somebody who thinks of the place. In our second game nobody had thought of the fog and the stairs, and a player with a 240 Hz display found both. `kit/tools/rate_scan.py` reads the whole memory of the running game from outside, at the same place at 30 and at 120 FPS, and names every value whose steady change grows with the frame rate:

    python kit/tools/rate_scan.py sample PID slow.npz          (the game limited to 30, nothing pressed)
    python kit/tools/rate_scan.py sample PID fast.npz          (the same place at 120)
    python kit/tools/rate_scan.py compare slow.npz 30 fast.npz 120

In our first game it read 1.49 million changing values: 774 went steadily by time, 287 only count frames, and none was left to look at. It doesn't see what moves only while something happens, so take samples during the same automatic play as well.

**Look here first:** opponents that look for targets once per frame, damage by touch, fire rates, and SPU jobs that receive a time step. Still open in our first game: at 144 FPS the player probably takes about 30 % more damage a minute than at 30 (measured +30 ± 16 %, cause not known).

## 12. Controllers, keyboard, button pictures

- One input layer (we use SDL). Plugging in and out while playing.
- Bind keys to what the player **does**, not to buttons, because one button has several jobs. Read from the game where the player is: driving, flying, in a menu.
- One source for "which key does this", used by hints, pages and pictures. We had two tables: the test used one, the player saw the other.

**Done when:** every action works with keyboard and mouse alone, every hint names a real key, and a lost controller pauses the game.

## 13. One program: setup, settings, menus, shaders

How ours looks and works, with the reasons: [INSTALL_AND_SETTINGS.md](INSTALL_AND_SETTINGS.md).

- **Setup** finds the player's copy, checks, translates, compiles, and prepares the shaders. The program you give away holds no code of the game: that is made on the player's PC.
- **Shaders:** find all shader programs in the player's own files, build known states ahead of time, and join an unknown state from general parts at once.
- **Settings:** one table for every place that shows them. A row that does nothing yet is not shown.
- **Menus:** in the game's own technique and look.

**Done when:** it goes from an empty folder to the game in one go on a PC without developer tools, and every damaged or missing file is named.
**Test:** only the packed file, an empty PATH, a folder with foreign letters; delete and damage each file in turn; close it at any moment.

**What went wrong:**
- Our first package could not install, because files were missing that only the developer's PC had. Package early, and again after every change of a tool.
- An independent reviewer found ten things in the second game's setup after all our own tests were right: section 9 of [LESSONS.md](LESSONS.md).

**How often each part of the program runs** can be recorded once and given along (`profile` in `game.txt`, names and numbers only). The compiler on the player's PC uses it. Our second game was 13 % slower without.

## 14. Linux and the Steam Deck

- Compile for Linux with every join, not at the end.
- What matters there: AVX2 only, 8 threads, an AMD chip, 1280x800, and one power budget that processor and graphics share.
- The Deck's processor jumps between a low and a high clock with load. A little less work in one place can bring the whole program into the lower one.
- Compare only in turns, old and new.
- **Test sound with the real device,** silenced if you like. Our silent runs said "0 blocks late" while the last step to the device broke 85 to 372 times.
- Every number for watts needs a count of the work done beside it. Our best figure once came from a version that left work out.
- Don't create a virtual controller on a Deck where Steam runs: Steam hears it and may start a game.

**The setup on the Deck itself** (`kit/linux_setup`, paper: [`kit/docs/LINUX_SETUP.md`](kit/docs/LINUX_SETUP.md))

Our first Deck version was an add-on: the game was built on a Windows PC and carried over. Players expected one download that simply installs, and they were right. It turned out to be less work than feared:
- The translators run on Linux unchanged. With the same compiler and the same flags the machine code is **the same, byte for byte**, as from Windows, so what was proven before stays proven.
- Bring your own compiler and Python in the download (about 100 MB packed). Then nothing depends on the player's system but the C library.
- The Deck needs 14 to 20 minutes for a large game, at most 80 °C. Say so on the page, let it be stopped, and go on where it was.
- RPCS3 does the decrypting there too, without a window, in a folder of yours. Old versions of it refuse to install the system software that way: offer a version you have tried.

**Done when:** a typical scene holds a steady rate, controls and pictures are right, it survives sleep and wake, it installs from an empty folder in Desktop and Gaming Mode, and a person has played it.

Open for us in the first game: 60 FPS in the heaviest scenes, and sound without breaks everywhere, above all over 30 FPS.

## 15. Join, last checks, release

1. All parts in one tree, all tests. A full round took us a bit over 2 hours. After a small change a script picks the steps that can be touched (37 minutes), and the report names those that were not repeated.
2. Two people or agents who built nothing of it try to break it: one in the code, one in the game.
3. Measured runs alone on the PC, old against new in turns.
4. Real hands: controller, screen, sound, feel. Not for the first time here.
5. **Install the first good version at once,** with a backup, and leave saves and settings alone. One unexplained crash holds back the new version, not the old one.
6. **Give 1.0.0 only to the finished public version.** Everything before it is "test 1", "test 2".
7. **Name two times,** the next playable version and the complete one, and after a fixed hour take nothing new in. Our estimate slipped by hours, because each test still brought something to light.
8. Before anything goes out: search it for game files, for code generated from the game, for keys and for private details. Plant a private name on purpose to prove that the search works. We once found two sound routines in our own source that had been generated from a game's SPU program. Never generate native replacements from the game's code. Write them anew, from public descriptions where there are any. Where there are none, as with a game's own picture effects, we worked out what the program does and wrote our own version of it. That is not clean-room work, and we say so.

**Done when:** the list of open points is short, honest, and part of the release notes.

# What the player should get: the full list

This is the list we hold our own ports to, rule by rule. No port of ours fulfils all of it yet, and the first one was released without some of these. Read it before you design menus and setup: many of these rules are cheap at the start and expensive later.

**It is meant to be strict.** Ours became strict because a loose list didn't work: rules existed, but nobody checked them, and what was missing was told from memory.
1. Every numbered rule counts for every game. "Later" and "the last game's will do" are no reasons.
2. **Only the person the port is for can leave a rule out.** If something can't be done, show what was tried and ask. Until there is an answer it is open, not done.
3. **The checklist is made from this file, never by hand:** `python kit/tools/standard.py new GAME_FOLDER`. `missing` says what is open, also when a rule was added or changed here later. `release` ends with an error as long as anything is open.
4. "What is still missing?" is answered with that tool, never from memory.
5. A new wish that fits more than one game is written here the same day, at the end of its section, so that nobody has to say it twice.
6. **The cut-off:** close to a release the list is frozen (`standard.py freeze GAME_FOLDER "THEIR WORDS, DATE"`). New wishes are then for the first update; faults are always cured.

It is your list now. Change this file to fit your project, and the checklist follows.

## 1. Setup
1. **One folder, one button.** The player puts everything into one folder, in any order. The setup finds it, shows found / missing / optional, and installs.
2. **Needed:** the player's own copy of the game, and the player's own RPCS3, which decrypts it. **Optional:** the game's update files; without them the game is made as it came on the disc.
3. **Never in your download:** the game, updates, system software, keys, and no code translated from the game. That is made on the player's own device.
4. It can be stopped and goes on later, finds and repairs damaged files, updates an older version without touching saves and settings, needs no administrator, and writes nothing outside its folder but shortcuts.
5. It offers to bring over saves from the emulator: copied, never moved or changed.
6. One icon for setup, game, settings program, shortcuts and guide, in all sizes from 16 to 256. Name its maker in the list of licences.
7. **It works from RecompLauncher from an empty folder to the running game** (section 9), and just as well without it.
8. **The game's own trophies** with their names, pictures and conditions, read from the player's own copy, shown in the game and handed to RecompLauncher. If the game had none, decide early what counts instead.
9. **Settings and saves always survive** an update, a repair and a new setup. The game keeps older copies of its saves to go back to.

## 2. A guide with pictures
1. **One real, large screenshot for every step**, in the order the player does it, with marks on what to click and one or two short sentences. Somebody who has never done this can do each step from the picture alone.
2. From the unpacked download to the first match: the one folder, RPCS3 and its system software, the setup window (all found; something missing), what Windows asks, the first start, settings, controllers, what to do when something fails.
3. It says that the player needs their own copy. It never says where to get a game, updates or keys.
4. Take the pictures in neutral folders. Nothing personal in them. What can't be photographed is a clear sketch.

## 3. The menu
1. **No launcher.** The game starts at once, and no settings window of yours opens over the running game.
2. **A small "GAME Configuration" program** beside the game, with its name and icon: all PC settings, SAVE, a question when something isn't saved, RESTORE DEFAULTS. It never writes while the game runs, and it uses the game's own table of settings, never a second list.
3. **The same settings in the game's own options menu,** from the main menu and from the pause menu, in its own look and in every language the game has. If a game's menu really can't take pages, show why before you give up. A window over the game is not a way out.
4. **At once.** A change is seen in the running game. What truly can't change while playing says so in its row, and the game offers to restart itself. **Each row is changed in the running game, from the pause menu of a level too, and must change a value or the picture.** Each choice is saved, read again and compared by a script.
5. **APPLY** keeps the changes. It lies on a button that means nothing else there and asks: save the changes, yes or no? No puts everything back. Leaving with unsaved changes asks the same.
6. **Grey with a reason.** What this PC can't use, or what another setting has taken over, is grey and says why. It comes back as it was.
7. A setting that could leave the player without a picture goes back by itself after some seconds. Defaults for a page and for everything.
8. **Skipping:** at the start a button skips each logo and film and is shown on the screen; "Skip intro" goes straight to the main menu. Story films are skipped by holding a button.
9. Always there: prepare the shaders again (with progress, can be stopped), save a report (the player sees what is in it), performance display, version.
10. **Every game has its own look, in every part the player sees.** Background, panels, colours and lettering of the settings program and the setup, the question whether to save, **the mouse pointer**, messages over the game, the progress screen, the guide. The toolkit brings a look of its own, so a new game shows another game's until it has one, and nobody who works on it notices. `python kit/tools/own_look.py GAME_FOLDER` says what is still borrowed, and `build.py` refuses a release until nothing is. A part that isn't made yet is plain, never borrowed. **Make the settings program from the game itself:** the letters, frames, lines and backgrounds of its own menu and HUD, read from the player's own copy on their PC and never put into your download. What you draw yourself follows the same menu and stands in where the copy can't be read.
11. **"Exit to desktop" in the game's own menu.** A console game has no way to the desktop. It asks first, with "no" chosen and with what is lost, and it lets a save that is being written be finished.
12. **Updates from inside the game**. It belongs to the first public version, not to its first update: whoever gets a version without it has to do the first update by hand and may never hear of it. A row "Check for updates" in PC SETTINGS and in the Configuration program: it shows the new version and what has changed, downloads it only on the player's yes, compares it with the checksum of the release and installs it as the setup does; saves and settings stay, and it can be stopped at any moment without harm.
   - **"Notify me about new updates"** is a row of its own, on by default, and can be turned off. When it is on, the game asks once at the start, without holding anything up, whether there is a newer version, and says so in a small message in the main menu, never in play, once for each version. The first start says in one line that this row exists. Nothing is loaded or installed without a click. Nothing about the player or the PC is sent. Without internet, or started by a launcher that brings updates itself, it says so and does nothing.
   - Versions from a private repository: the row opens its page in the browser. No key and no login is ever built into the program.
   - Shown by a real update from the version before to the new one through the row, a download that breaks off, a wrong checksum and a full drive.

## 4. Mouse, keyboard, controllers
1. **The device used last leads.** Moving the mouse shows the pointer until a controller is used. A shaking table or a drifting stick switches nothing. **In a menu the pointer points:** only the line under it is lit, and that one is what a click takes. Beside the lines none is lit.
2. The mouse can do everything in every menu: point, click, wheel.
3. **As many controllers as possible without work for the player:** Xbox 360, One, Series; DualShock 3 and 4, DualSense; Switch Pro and Joy-Cons; 8BitDo in all modes; Steam Deck and Steam Input; others through the newest SDL_GameControllerDB. By cable, Bluetooth and dongle.
4. Vibration, light, motion and triggers where they exist. DualSense: vibration and adaptive triggers are two switches, and both work together.
5. Every key and button can be changed, and an unknown controller can be taught.
6. The game pauses when the controller goes or the window loses focus (can be switched off).
7. **Real haptics:** Off, Vibration, Full, beside the adaptive triggers. For the voice coils of the DualSense and the HD Rumble of Switch controllers: first the game's own vibration made into finer pulses, then a feeling of its own for what happens in the game. Only a person's hands can judge it.
8. **The signs always belong to the device in the player's hands.** With keyboard and mouse the name of the key that is set **now**; Xbox, Nintendo and PlayStation each their own; PlayStation signs only with a PlayStation controller. Everywhere the game names a button: its menus, hints while playing, lessons, loading pictures, the page that explains the controls. Search the game's texts, letters, textures and Flash files, and keep a list of all places found.
9. **Every input answers at once and for as long as it is held.** Hold walking, turning, shooting and aiming for ten seconds each: from a stand, after a pause, after a film, after a change of device, at 30 and at the highest frame rate. The way made has no gap. **No press is lost:** input tests go the whole way that a real key, mouse button or controller goes; of 6,000 short presses none is missing and none stays down (`tests/input/lost_keys.cpp`).
10. **Zoomed feels the same as not zoomed.** The mouse is scaled with the real field of view at every step of a scope, also with a changed field of view and in ultrawide. A row of its own next to the mouse sensitivity, "Zoom sensitivity": 100 % is matched and is the default. Shown by the degrees turned for the same mouse movement, zoomed and not, for each weapon with a zoom, at 30 and at the highest rate.
11. **The player chooses the controls while installing: Modern or Classic.** The setup asks once, in one question, with Modern chosen beforehand, and says in one line each what they are: Modern as in newer games (aim with the left trigger, fire with the right one), Classic as on the console.
    - The same choice is the row "Button layout" in the Configuration program and in the game's own PC SETTINGS, and works at once. Single buttons can be changed after it.
    - The game's hints, its page of controls and the button pictures show the buttons that count now. Play aiming, firing, throwing, crouching and choosing a weapon in both.
    - An update never changes the buttons of somebody who plays already. For a game whose own controls are already like that, or in which nobody aims, the point does not hold.

## 5. Picture, speed, sound
1. The first start chooses what fits the PC: resolution and shape of its display, frame rate, effects. **Tried for five kinds of PC** by a script with made-up cards: a strong card, a laptop with 8 GB, built-in Intel, built-in AMD, the Steam Deck. None gives work to the processor that a weak one cannot do.
2. Any window size, wide screens (the scene, the signs and the menus), any frame rate with the right speed of the game: the original one, fixed steps, the display's own, and unlocked. **Everything that moves goes by time, not by pictures:** also fog, particles, stairs, animations, cameras and the story's scripts. The same way is recorded at 30, 120 and 240 and compared. `kit/tools/rate_scan.py` finds what goes by pictures without knowing where to look: at five places of the game, 30 against 120 or more.
3. Internal resolution from 25 to 200 %; upscaling as in section 7.
4. Sound without breaks in the hardest fights, a choice of the output device, a night mode.
5. **Real HDR:** highlights brighter than white with a tone curve of its own, not a stretched picture. A calibration window at the edge with the picture visible beside it. SDR stays as it was, bit for bit.
6. **Colour:** exposure, highlights, shadows, contrast, saturation, temperature; for the scene only, not for menus and signs. The middle is the original.
7. **Photo mode:** the game stands still, the camera goes anywhere; zoom, depth of field, looks, signs and player on or off, pictures larger than the screen.
8. **A native version for the Steam Deck and Linux that stands alone:** one download with its own installer that builds the game there, from the player's own copy, without a Windows PC and without the Windows version. Proven from an empty folder on a real Steam Deck, in Desktop and Gaming Mode, and on one other Linux. Never an add-on that needs a Windows installation. The toolkit has one: `kit/linux_setup`.
9. **No stutter.** Shaders are made before they are needed. A hitch is counted and written into the log with its cause. Measure on a fresh installation, not only on a PC that knows the game already, with and without each upscaler.
10. **Fast on weaker PCs too.** Find out which thread holds the frame back ([PLAYBOOK.md, step 9](PLAYBOOK.md)), then measure each cure in the same place before and after: mean, the slowest hundredth, the longest frame, with six and with four cores only. **Measure unlocked** (`TMX_FPS=unlimited TMX_VSYNC=0`), never against the refresh rate of your screen, and write beside each number what held the picture back: which thread, the graphics card, the screen or the toolkit's own limit of 240. A number close to a limit says nothing about the speed.
11. **Real surround sound, 5.1 and 7.1**. The source is the game's own mix before anything is folded together: the game is told how many speakers the player really has (2, 6 or 8) and mixes for them itself; its channels go to the speakers unpacked and unchanged. Nothing is ever made up: channels that a game leaves empty stay empty, and the guide says what the game has (5.1 only, or 7.1 too).
   - A row "Speakers": Automatic (what the PC's output is set to), Stereo, 5.1, 7.1. A game that asks only at its start says that the change needs a restart. With stereo speakers or headphones nothing is lost: centre and rears are folded in at the usual strength. Films and music files with more channels: the same.
   - Another output, plugged in or chosen while playing, gets the right number too. On Linux and the Steam Deck as well (HDMI, dock).
   - Shown by a recording of all eight channels out of a real match: for each channel how often and how loud, the rears not a copy of the front, a sound that goes round the player goes round the speakers, and the stereo sound the same as before, bit for bit. And by the ears of somebody who has such speakers.
12. **The field of view and wide pictures change everything together:** world, weapon, hands, sights and marks, in the campaign and in multiplayer. Each camera of a picture is logged at 100 and at 130 %; one that does not change stands on a list with its reason.
13. **The speed that version 1.0.0 has to have**.
   - **PC** (strong card, 4K, original look, no upscaler, no limit): **never under 120 pictures a second**, in the heaviest places of the game, in play: the slowest second counts, not the mean. Loading is left out; a single late picture is a hitch and falls under point 9.
   - **Steam Deck** (1280x800, as installed): **60; the mean of the heaviest place never under 58.** The Steam Deck version belongs to 1.0.0, not to an update.
   - Where it is not reached: take work away from the thread that holds the picture back, on the processor or by moving it to the card. Which of the two is decided by measuring on both: on the Deck processor and card share one small supply of power, and its card is weak. How the game looks and plays never changes for it.
   - Shown by the heaviest places by name, found by going through the whole game and not guessed, with the slowest second, the mean and what held it back, on both machines.
14. **Every game keeps a list of its slowest places** while it is played, for everybody and without a setting: level, position and direction, pictures a second and what is usual there, the longest picture, what held it back, draws, size and limit. It is saved with a report. So players find the heavy places that your own tests do not know.

## 6. Tests and release
1. The number 1.0.0 is for the finished, public version only. Everything before it is "test 1", "test 2" and so on. **A number is given once:** a changed file gets the next number. The program shows its number in the menu and in every report, and a tester's message is answered with the newest number first.
2. Real play by an automatic player, not only timed button presses. Sound is judged by what really goes out.
3. Controllers are listed honestly: tried with a real one, with a pretended one, or only known from a list.
4. Somebody who didn't build it reviews it and tries to prove it wrong. Then a person plays it. Nothing is published without their word.
5. **Nothing personal and no game data** in anything that goes out: program, papers, pictures, file properties, reports. A script checks it, and a planted name proves the script.
6. The game goes online only when the player asks for a download, and for the one question whether there is a new version, which can be turned off (3.12).
7. **A release is refused** as long as `standard.py release GAME_FOLDER` doesn't say "ready". **Each test version too:** `standard.py handover GAME_FOLDER` has to say "may be handed over"; the packing script asks it by itself.
8. **The public page says only what is true:** what was tried on which hardware, and what isn't there.
9. The drive stays clean: test installations and old builds go after every release. Sources, notes, recordings and evidence of unsolved faults stay.
10. Questions to the person the port is for come once and together, at the start.
11. **Compare with a real console before anybody else sees it:** main menu, films and one place of every level beside a recording that names the console. Look at water, fire, smoke, glass, shadows, sky, faces and signs one by one.
12. **What was found in one game is looked for in all others.** Go through [FAULTS_TO_LOOK_FOR.md](FAULTS_TO_LOOK_FOR.md) before every test version, and add what your players find.
13. **The first file on the release page is the game.** GitHub sorts files by name. People took our list of checksums for the game, because it stood on top. Call it something like `verify-downloads-SHA256.txt`, never `SHA256SUMS.txt`.
14. **Every version is tried as the player gets it:** from the packed file, installed, started the way a player starts it, from the menu into a level. Test scripts use the same start switches as the player's start. The proof names the checksum of the packed file.
15. **Every change of place is made at least 20 times:** film to level, level to film, menu to level, level to level, with the film seen to its end and skipped, at 30 and at the highest rate, with all cores and with four. The report says "M of N".
16. **A player's report is enough to find the fault.** It holds the logs, what every thread waited for at a standstill, the settings, and the tape: what the game got from the controllers and the mouse in the last minutes, nothing that somebody typed. Tried once for each game: a stop made on purpose, the report read with `kit/tools/read_report.py`, the tape played again with `kit/tools/replay.py` up to the same place.

## 7. Upscaling
1. One row: **Off, FSR 3, FSR 4, DLSS, XeSS**, each in its newest version. No FSR 1 or 2, not even for the time being. All four need the movement of every pixel, the depth and the picture without signs; a game that can't give these yet has no upscaling row. FSR 3 is built in, so every card has one. The others are fetched inside the game on the player's click, from the maker's own address, checked by checksum, with the maker's licence shown first. Details: [UPSCALING.md](UPSCALING.md).
2. Quality steps with the makers' own names and factors, counted from the display resolution, with the resulting size beside them.
3. DLSS only: its model ("preset") can be chosen.
4. While one is on, internal resolution and your own edge smoothing are grey: it does both.
5. Menus, signs and texts are drawn at full size on top.
6. Look at the makers' pages before each release: always the newest version.
7. **Ship no file of the upscalers' makers,** neither program nor library. A part that nobody could try on a fitting card is offered as "Beta".

## 9. RecompLauncher
1. **Before every release** check `recomplauncher.json` with exactly the archive you upload: `python kit/tools/check_easy_setup.py --online THE_ZIP`. It uses the launcher's own newest rules.
2. `"opens": "game"` beside `program` in `start`, if Play goes straight into the game.
3. After the release: their developer hub, "Check Your File". The Easy Setup tag appears once their site has read the release, which can take a day.
4. One real try in the launcher: the finished archive, from "Add to Library" to the first picture.
5. The launcher keeps a game's data in `recompdata` inside its folder. Use the same folder in your own setup, or a copy that is already set up is asked to be set up again.
6. **Trophies:** send the game's own list right after `hello` (`native_list` in `kit/runtime/src/launcher_channel.*`), start the game once from the launcher, then mark story steps and the end on their website and send it for review. Leave out what needs servers that are gone.

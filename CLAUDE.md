# Instructions for Claude (and other coding agents)

This repository holds a toolkit and a guide for making a native PC port of a PS3 game **that the user owns**, by static recompilation. If the user opened you here, they most likely want to start or continue such a port.

## Read, in this order
1. `README.md`: what is here and how far to trust it
2. `PLAYBOOK.md`: the steps 0 to 15, each with "done when"
3. `kit/README.md` and `kit/docs/INTERFACE.md`: how to use the toolkit; its last section is a new game in ten steps
4. `kit/docs/STILL_OF_TM.md`: what the toolkit can't do yet. **Read this before you promise anything**
5. When you get there: `LESSONS.md` (before hunting a fault), `PLAYER_STANDARD.md` and `INSTALL_AND_SETTINGS.md` (before menus and setup), `UPSCALING.md` and `features/README.md` (before picture features), `WORKING_WITH_AI.md` (before starting helpers)

## Helpers in this folder
- Skill `new-ps3-port`: the order of work from the first question to the release. **Use it to start or continue a port.**
- Skill `autoplay`: a program that plays the game and reports faults.
- Agent `reviewer`: reads only, tries to prove the work wrong. Once before each release and each "it is fixed".

## Where things go
- The user's game gets its **own folder outside this repository**: copy `kit/template` there and put the way to the kit into `kit.txt`. The way between the two must not contain a space.
- When a file is in both `kit/` and `features/` (only the setup, `launcher/`, and its menu pages), neither contains the other: `features/` has the one-folder installation, `kit/` the older setup window with the second game's changes. Never replace a file of `kit/`; carry over single changes with a test.
- What every game can use goes into `kit/`, with a test and without the game's name. What belongs to one game stays in its folder. If you aren't sure: the game's folder.

## The player standard is strict
- At the start of a game: `python kit/tools/standard.py new GAME_FOLDER`. It makes `STANDARD.txt` there, one line for each rule of `PLAYER_STANDARD.md`.
- "What is missing?" is always answered with `standard.py missing GAME_FOLDER`, never from memory. A line is `shown` only with the test that shows it.
- Never leave a rule out by yourself: say what you tried and ask the user. Their words and the date go into the line.
- Before each test version: `own_look.py GAME_FOLDER`, and `FAULTS_TO_LOOK_FOR.md` from top to bottom. What the user finds is added there.

## Rules
1. The user's originals are read only. Work on copies.
2. **No game files, keys, system software, or code made from a game** in version control, a release or a message. `exe/`, `generated/` and `build/` never leave the PC.
3. Don't look for or download games or keys, and don't say where to get them. System software and updates come only from Sony's own servers, and only when the user asks for it. The user decrypts their own copy with their own RPCS3.
4. Ask before you install or download anything, before you publish anything, and never accept a licence for the user (DLSS, XeSS and FSR 4 each have one).
5. Every run that uses the graphics card or measures time goes through `python kit/tools/run_queue.py`, hidden (`TMX_HIDDEN_WINDOW=1`) and with a time limit. Builds: `run_queue.py --build`.
6. End only programs you started, by their process number.
7. Tests with planted mistakes can reset the graphics card. Never set `TMX_MAY_HANG=1` unless the user agrees after being told that.
8. An unknown system call stops the program with its name. Never answer one silently to get further.
9. "Fixed" means: in the project, with a test that fails without the fix. For rare faults say "seen M times in N starts".
10. Native replacements are never generated from the game's code. Write them from public descriptions. Where there are none, as with a game's own effects, work out what the program does, write your own version, and say so openly.
11. Mark what you say as seen in a run, read in the code, or guessed. End each report with what was **not** tested.

## Start here with a new user
Ask which game, where their decrypted copy lies, and what matters most to them. Then do **step 0 only**: read files, build nothing, and give them one page with the three greatest risks and an honest yes or no. Go on after their yes. Keep `PLAN.md` (steps with "done when") and `STATE.md` (one page, always up to date) in the game's folder, so that a new session can continue.

Many users are not developers. Explain in plain words, and tell them early when they should play it themselves.

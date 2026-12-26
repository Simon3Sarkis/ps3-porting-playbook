---
name: new-ps3-port
description: Start or continue a native PC port of a PS3 game the user owns, with the toolkit in this repository. Use when the user names a PS3 game to port, asks how to begin, or wants to go on with a port that has a STATE.md.
---

# A new PS3 port, from the first question to the release

Read `CLAUDE.md` first; its rules hold here. This page is the order of work. The details stand in the files it names.

## If there is a STATE.md in the port's folder
Read it and `PLAN.md`, say in a few sentences where things are and what comes next, and go on there.

## Otherwise
1. **Ask four things, together:** which game (title, title id, update version); where the user's own decrypted copy lies; which folder on a large, fast drive the port may use (no space in the path); what matters most (frame rate, DLSS, HDR, Steam Deck, simple installation).
2. **Check the PC:** Python with `numpy`, `capstone` and `Pillow`; then `python kit/tools/where.py clang-cl`, `vcvars`, `shader-tools`. Name what is missing and ask before installing.
3. **Step 0 of `PLAYBOOK.md`:** the survey. Read `kit/docs/STILL_OF_TM.md` beside it. Give the user one page: size, engine, what the toolkit lacks for this game, how it counts time, the three greatest risks, an honest yes or no. **Read only, build nothing, and stop there.**
4. **After the user's yes, prove the toolkit on this PC:** copy `kit/template` to the port's folder (outside this repository), write the way to the kit into `kit.txt`, and run the tests that need no game (`kit/README.md`, last section).
5. Make the checklist: `python kit/tools/standard.py new GAME_FOLDER` (the 68 rules of `PLAYER_STANDARD.md`; only the user can leave one out).
6. Write `PLAN.md` and `STATE.md`, put the port's folder under version control with a `.gitignore` for `exe/`, `generated/`, `build/` and all game files, then follow steps 1 to 15.

## Which features when
| Feature | After step | Read |
|---|---|---|
| Any frame rate | 8 | `PLAYBOOK.md` step 11, `kit/runtime/src/rate.h`, tests as an example in `features/any-frame-rate` |
| Effects on the graphics card | 8 | `PLAYBOOK.md` step 10, `features/effects-on-the-graphics-card` |
| FSR, DLSS, XeSS | effects on the card | `UPSCALING.md` |
| HDR, colour, photo mode | effects on the card | `features/README.md`, `kit/runtime/parts` |
| One-folder installation, Configuration program, guide | 6 | `INSTALL_AND_SETTINGS.md` |
| Trophies, RecompLauncher, saves from RPCS3 | 13 | `kit/docs/INTERFACE.md`, `features/README.md` |
| Steam Deck | 7 for a first look | `PLAYBOOK.md` step 14 |

## While working
- When a file is in both `kit/` and `features/` (the setup), neither contains the other. Carry over single changes with a test; never replace the file.
- Install the first good version at once, and let the user play early: at the first scene that draws, when the frame rate is unlocked, when the setup exists.
- Before "fixed", "finished" or a release: the agent `reviewer`.
- Before every test version: `standard.py missing`, `own_look.py`, and `FAULTS_TO_LOOK_FOR.md` from top to bottom.
- What this game teaches goes back into the toolkit, with a test and without the game's name.

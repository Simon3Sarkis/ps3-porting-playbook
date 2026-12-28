# PS3 porting playbook and toolkit

How to turn a PlayStation 3 game **that you own** into a native PC program by static recompilation: the tools we made for it, the order of the steps, how to tell that a step is finished, and the mistakes that cost us the most time.

It comes from our own ports. Two are released:

1. **Twisted Metal (2012)**, source: [twisted-metal-2012-pc-recomp](https://github.com/Simon3Sarkis/twisted-metal-2012-pc-recomp). The game's PowerPC and SPU code is translated to C++ ahead of time. The system layer and the Vulkan renderer were written for the project. It is not based on RPCS3 or ps3recomp. The setup window, pause menu and overlay started from the ReXGlue SDK.
2. **Killzone HD**, source: [killzone-hd-pc-recomp](https://github.com/Simon3Sarkis/killzone-hd-pc-recomp), made with the same tools.

Other ports are being made with it now. They show which lessons are general and which are not.

If you use another toolkit, most of the guides still apply: the hard parts are waiting, timing, testing and the picture, not the translation.

**The toolkit itself is here too,** free under the GPL-3.0. It grows with our own ports, and we keep adding what they teach us.

| | What is in it |
|---|---|
| [`kit/`](kit/README.md) | **The toolkit:** translators for the PS3's main and helper processors, the system layer, the Vulkan renderer, DLSS, FSR 3, FSR 4 and XeSS, HDR and colours, any frame rate, trophies, sound, films, saves, controllers, the one-folder setup for Windows, a standalone setup for Steam Deck and Linux, tests, and an empty game to start from. What is new: [`kit/docs/CHANGES.md`](kit/docs/CHANGES.md) |
| [`features/`](features/README.md) | What isn't in the toolkit yet: support for several versions of a game; and examples of the parts a game brings itself (saves from RPCS3, picture effects, camera, view distance, photo mode) |
| [PLAYBOOK.md](PLAYBOOK.md) | The way from the disc to a release in steps 0 to 15, each with "done when", tests and what went wrong |
| [INSTALL_AND_SETTINGS.md](INSTALL_AND_SETTINGS.md) | How players install the game (one folder, one button), the settings program outside the game, why both are simple, and how to give your game the same |
| [UPSCALING.md](UPSCALING.md) | How DLSS, FSR and XeSS get into a port, and what their licences allow |
| [LESSONS.md](LESSONS.md) | What happened, why, and the rule we took from it |
| [PLAYER_STANDARD.md](PLAYER_STANDARD.md) | **The full list of what a player should get,** strict and numbered. `kit/tools/standard.py` turns it into your game's checklist and refuses a release while something is open |
| [FAULTS_TO_LOOK_FOR.md](FAULTS_TO_LOOK_FOR.md) | What players found in our ports and our tests didn't |
| [WORKING_WITH_AI.md](WORKING_WITH_AI.md) | How we worked with several AI agents on one PC, and which rules that needed |
| [CLAUDE.md](CLAUDE.md), `.claude/` | What Claude Code reads by itself when you open this folder: rules, a skill that starts a new port, one that lets a program play the game, and an independent reviewer. In Claude Code, just type `/new-ps3-port` |

## What it can and can't do today

**Honest first:** this is not a button that turns a disc into a PC game. Each game needs work of its own, usually a lot of it.

- **27 December 2026: six faults cured that another user of this toolkit found** ([jeremybris](https://github.com/jeremybris), top of [`kit/docs/CHANGES.md`](kit/docs/CHANGES.md)). If you already have a port made with it: build the tools again, translate again and compile again, because one of them is in the translator. Not measured yet: what that costs on a Steam Deck. The cure for Intel cards was only tried with a stand-in for the driver.
- **Since the evening of 25 December 2026 it holds what our ports have learned.** Twisted Metal 1.0.0 translates with it to exactly the same program and plays; the second port runs with it at the same speed as with its own copy. HDR, the upscalers and photo mode were tested in Twisted Metal itself, not yet again from this toolkit, and nobody independent has reviewed the joined toolkit yet.
- Without a game, the sources compile and the tests that need no game pass. Nothing is drawn without a real game.
- **Steam Deck and Linux:** the standalone setup is in `kit/linux_setup` ([how it works](kit/docs/LINUX_SETUP.md)). It installed our first game on a real Steam Deck from an empty folder, without a Windows PC. On another Linux only Ubuntu 24.04 was tried, without a real graphics card. The Linux side of the game program itself is still in Twisted Metal's source (`steam-deck/`).
- Some menu, controller and setup files still carry things of Twisted Metal. [`kit/docs/STILL_OF_TM.md`](kit/docs/STILL_OF_TM.md) lists them all, and what a game can't do yet.
- **The one-folder setup is in `kit/launcher` since 26 December 2026** and was tried with two games, on one PC so far. A few of its tests still name the first game's files.

## What you need

- Your own copy of the game, decrypted by your own RPCS3.
- A Windows PC with a Vulkan graphics card and a lot of free space on a fast drive.
- Visual Studio 2022 (the free Build Tools are enough) with "C++ Clang tools", Python 3 with `numpy`, `capstone` and `Pillow`, Git Bash, and for the shaders MSYS2 with shaderc, glslang, SPIRV-Tools and the Vulkan validation layers. `kit/tools/where.py` finds them, or tells you what is missing.
- An AI coding assistant, unless you want to write a great deal of C++ yourself.

## Use it with your AI assistant

Download or clone this repository, open the folder in Claude Code, Codex or another coding agent, fill in the brackets and paste this. It only starts the survey: the agent reports back before it builds anything.

```text
You are helping me make a native PC port of a PS3 game I own, by static recompilation, with the toolkit in this folder.

Game: [TITLE, TITLE ID, UPDATE VERSION]
My copy, already decrypted with my own RPCS3 (read only): [FOLDER]
Folder for the port and everything you make: [FOLDER ON A LARGE, FAST DRIVE, NO SPACES IN THE PATH]
My PC: [PROCESSOR, GRAPHICS CARD, MEMORY]
What matters most to me: [FOR EXAMPLE: RIGHT GAME SPEED AT ANY FRAME RATE, DLSS, STEAM DECK, 4K]

Read CLAUDE.md first and follow it, then the files it names, in its order. Its rules hold from the first minute.
Use the guides as experience from two other games, not as facts about mine. Check everything in my game.

Start with step 0 of PLAYBOOK.md only. Read files, build nothing. Then stop and give me one page:
- engine and middleware, number of programs and SPU programs, how SPU jobs start
- how the game counts time, and what that means for higher frame rates
- what the toolkit already has for this game, and what is missing (system functions, SPU features, picture formats)
- which of the features (DLSS, FSR, XeSS, HDR, photo mode) are realistic here, and what each needs first
- the three greatest risks, and an honest yes or no: is this game a good one to start with?
- what you need from me

After my yes, make PLAN.md (the steps, each with "done when") and STATE.md (one page, always up to date) in the port's folder. Then go on step by step, and tell me early when I should play it myself.
```

**To go on in a new session**

```text
Read CLAUDE.md here, then STATE.md and PLAN.md in [FOLDER OF THE PORT]. Tell me in a few sentences where we are and what comes next. Then go on with the next step.
```

**To add DLSS, FSR and XeSS** (once the game's effects run on the graphics card)

```text
Read UPSCALING.md and features/README.md. Tell me first which of the inputs it needs my game already has (colour before the film curve, depth, motion, a mask for smoke) and how we get the missing ones. Then start with FSR 3, prove it with recorded scenes, and add the others after that. Never accept a maker's licence for me and never put NVIDIA's or Intel's files into the project.
```

**For a second opinion** (in a fresh session that knows nothing of the work)

```text
Review this work. Only read, change nothing. Try to prove it wrong.
What to read: [FILES, LOGS, TEST RESULTS]
What is claimed: [FOR EXAMPLE: THE FREEZE WHILE LOADING IS FIXED]
Also check: is anything in the sources generated from the game's code? Which tests were not repeated?
List your findings by weight, each with file, line and evidence, then what you could not check.
```

**Would you rather write your own tools?** That is how ours began. Use only the guides then, tell your agent not to read `kit/` and `features/`, and to work from public descriptions of the hardware.

An AI makes mistakes with great confidence. [WORKING_WITH_AI.md](WORKING_WITH_AI.md) shows which ones it made here, and nothing replaces playing the game yourself.

## The ten things that save the most time

1. **Begin with a toolkit that never names a game,** and put what the new game teaches back into it. Translators, system layer, renderer, speed and setup were about 60 % of the work on the first game, and most of that can be used again.
2. **Read before you run.** Middleware, SPU programs, sleeps, everything that counts frames: reading needs no graphics card and finds faults that runs miss.
3. **Collect evidence from the first start.** A full dump of a game that stands still, with SPU memory and stacks. We explained two rare freezes from dumps. A third fault left only a log line, and we never found its cause.
4. **Let one queue enforce the rules** for the graphics card, time limits and disk space. Rules that were only written down were broken within hours.
5. **Try every test on a good build first.** About 23 of the last 28 "failures" in our joining list were faults of the tests or of the test round.
6. **Join all parts from the first day**, in version control.
7. **Plan for any frame rate from the start.** About 580 lines had to change, but they fall into a dozen kinds you can search for.
8. **Map one frame, then move SPU picture effects straight to the graphics card.** We wrote 13 effect programs twice, first for the processor, then for the card. The card version took us from 50 to 73 FPS to over 220.
9. **Make waiting a part of its own,** for Windows and Linux.
10. **Install a safe version first, then improve it in short rounds.** Let somebody who didn't build it look before you say "fixed".

And one that costs nothing: **let a person play early.** In one evening the first player found six things that no test had shown.

## How far to trust this

- The numbers come from one PC (Ryzen 9 9950X3D, RTX 4090) and one Steam Deck, and from a few games. Your game will differ.
- "(our conclusion)" marks what we believe but have not proven.
- Neither port is finished. Where something is still open, it says so.
- Most of the code and these texts were written by AI (Claude, through Claude Code), directed and played by a human. See [WORKING_WITH_AI.md](WORKING_WITH_AI.md).

## Helping

It gets better with every game somebody tries. Found a missing system call, a new shader form, a lesson? See [CONTRIBUTING.md](CONTRIBUTING.md).

## Bring your own game

This repository holds tools and texts only: no game files (single instruction words of Twisted Metal stand in some tests), no code made from a game, no system software, no keys, and no hints where to get a game. The only addresses in it are those of the makers themselves: Sony for its system software and game updates, the RPCS3 project, and the makers of the upscalers, fetched when the player presses a button. Everything here assumes your own copy of the game.

## Thanks

- [K2XPC](https://github.com/dodoflump/K2XPC), the Killzone 2 port, for showing that a PS3 game can run this way with a renderer of its own. We took ideas, not code.
- [jeremybris](https://github.com/jeremybris), who ported other games with this toolkit, found six faults in it and described each one so well that we could show it here before curing it.
- [RPCS3](https://rpcs3.net), [envytools](https://github.com/envytools/envytools) and the [nouveau](https://nouveau.freedesktop.org) project, whose public descriptions of the hardware made this possible.
- The [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), with parts of [Xenia](https://github.com/xenia-project/xenia), where the setup window, pause menu and overlay of our ports come from.

PlayStation is a trademark of Sony Interactive Entertainment. This project is not connected with Sony or with the makers of any game named here.

## Licence

- **The toolkit** (`kit/`, `features/`): [GPL-3.0](kit/LICENSE), with an [additional permission](kit/LICENSE-ADDITIONAL-PERMISSION.txt) for DLSS, XeSS and FSR. If you publish a port made with it, you publish its source under the GPL too, never the game's files or code made from them. Parts of other projects keep their licences: [kit/NOTICE.md](kit/NOTICE.md).
- **The guides:** [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Use and change them, and say where they come from.

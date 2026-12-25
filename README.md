# PS3 porting playbook

How to turn a PlayStation 3 game into a native PC program by static recompilation: the order of the steps, how to tell that a step is finished, and the mistakes that cost us the most time.

It comes from two ports made with our own tools:

1. **Twisted Metal (2012)**, source: [twisted-metal-2012-pc-recomp](https://github.com/Simon3Sarkis/twisted-metal-2012-pc-recomp). The game's PowerPC and SPU code is translated to C++ ahead of time. The system layer and the Vulkan renderer were written for the project. It is not based on RPCS3 or ps3recomp. The setup window, pause menu and overlay started from the ReXGlue SDK.
2. **A second, unreleased port**, made with the same tools. It showed which lessons were general and which were not.

If you use another toolkit, most of this still applies: the hard parts are waiting, timing, testing and the picture, not the translation.

| File | What is in it |
|---|---|
| [PLAYBOOK.md](PLAYBOOK.md) | The way from the disc to a release in steps 0 to 15, each with "done when", tests and what went wrong |
| [LESSONS.md](LESSONS.md) | What happened, why, and the rule we took from it |
| [PLAYER_STANDARD.md](PLAYER_STANDARD.md) | What a player should get from a finished port, with a checklist |
| [WORKING_WITH_AI.md](WORKING_WITH_AI.md) | How we worked with several AI agents on one PC, and which rules that needed |

## Use it with your AI assistant

Works with Claude Code, Codex or any other coding agent that can read files and run commands. Fill in the brackets, then paste this as your first message. It only starts the survey: the agent reports back before it builds anything.

The prompt asks for **tools of your own**: translators, system layer and renderer written for your project, not a port on top of ps3recomp or an emulator. That is how our two ports were made, and it is what this playbook is about. It is much more work, but you understand every part and can change it for your game. If you only want to get a game running soon, an existing toolkit is the shorter way.

```text
You are helping me make a native PC port of a PS3 game I own, by static recompilation, with tools we write ourselves.

Game: [TITLE, TITLE ID, UPDATE VERSION]
My copy, already decrypted with my own RPCS3 (read only): [FOLDER]
Work folder for everything you make: [FOLDER ON A LARGE, FAST DRIVE]
My PC: [PROCESSOR, GRAPHICS CARD, MEMORY, WINDOWS OR LINUX]
What matters most to me: [FOR EXAMPLE: RIGHT GAME SPEED AT ANY FRAME RATE, STEAM DECK, 4K]

Read these first, completely and in this order:
https://github.com/Simon3Sarkis/ps3-porting-playbook
1. README.md  2. PLAYBOOK.md  3. LESSONS.md  4. PLAYER_STANDARD.md  5. WORKING_WITH_AI.md
Use them as experience from two other games, not as facts about mine. Check everything in my game.

We build our own tools from scratch:
- a translator for the main processor (PPU) and one for the helper processors (SPU), from the game's machine code to C++, ahead of time
- a system layer that stands in for the PS3: memory, threads, files, SPU threads, sound, saves, controllers
- a renderer of our own with Vulkan, planned for this game, that later takes over the game's picture effects on the graphics card
Do not build on ps3recomp, RPCS3 or another port, and do not copy or rewrite their code. Work from public descriptions of the hardware and from what my game does. General libraries (Vulkan headers, SDL, a shader compiler) are fine if their licences allow it: list them for me first.
Keep the tools free of the game's name, so that they can serve a second game. What belongs to the game lives in its own folder.
Prove each tool before the next one stands on it: every instruction the game uses against an independent model, whole test programs with a known result, recorded SPU jobs and frames. Plant mistakes on purpose to see that the tests notice them.

Rules from the first minute:
- Never change or delete my originals. Work on copies, and only in the work folder.
- No game files, keys, system software or code made from the game in version control, in a release or in anything you send out. Set up .gitignore before the first commit.
- Don't look for or download games, updates, keys or system software. If something is missing, tell me what it is.
- Ask me before you install or download anything, and before anything is published.
- Note where every fact and every library came from, with its licence.
- Test runs are hidden and silent, have a time limit, and go one at a time through one queue. End only programs you started yourself.
- No test on my graphics card that can hang it. If the driver resets, stop and tell me.
- Never answer an unknown system call silently. Stop with its name.
- "Fixed" means: in the project, with a test that fails without the fix.
- Mark what you say as seen in a run, read in the code, or guessed. End every report with what was NOT tested.

Start with step 0 of PLAYBOOK.md only. Read files, build nothing. Then stop and give me one page:
- engine and middleware, number of programs and SPU programs, how SPU jobs start
- how the game counts time, and what that means for higher frame rates
- which system functions and SPU features the game needs, so how large our system layer has to be
- what the renderer must be able to do, and in which order you would write the tools
- the three greatest risks, and an honest yes or no: is this game a good first one for tools of our own?
- what you need from me

After my yes, make PLAN.md (the steps, each with "done when") and STATE.md (one page, always up to date), so that a new session can go on at any time. Then go on step by step, and tell me early when I should play it myself.
```

**To go on in a new session**

```text
Read STATE.md and PLAN.md in [WORK FOLDER], then the rules in README.md of https://github.com/Simon3Sarkis/ps3-porting-playbook. Tell me in a few sentences where we are and what comes next. Then go on with the next step.
```

**For a second opinion** (in a fresh session that knows nothing of the work)

```text
Review this work. Only read, change nothing. Try to prove it wrong.
What to read: [FILES, LOGS, TEST RESULTS]
What is claimed: [FOR EXAMPLE: THE FREEZE WHILE LOADING IS FIXED]
Also check: is anything in the sources generated from the game's code? Which tests were not repeated?
List your findings by weight, each with file, line and evidence, then what you could not check.
```

An AI makes mistakes with great confidence. [WORKING_WITH_AI.md](WORKING_WITH_AI.md) shows which ones it made here, and nothing replaces playing the game yourself.

## The ten things that save the most time

1. **Keep a toolkit that never names a game.** Translators, system layer, renderer, speed and setup were about 60 % of the work on the first game, and most of that can be used again.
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

- The numbers come from one PC (Ryzen 9 9950X3D, RTX 4090) and one Steam Deck, and from two games. Your game will differ.
- "(our conclusion)" marks what we believe but have not proven.
- Neither port is finished. Where something is still open, it says so.
- Most of the code and these texts were written by AI (Claude, through Claude Code), directed and played by a human. See [WORKING_WITH_AI.md](WORKING_WITH_AI.md).

## Bring your own game

This repository holds text only: no game files, no code made from a game, no system software, no keys, and no hints where to get them. Everything here assumes your own copy of the game.

## Thanks

- [K2XPC](https://github.com/dodoflump/K2XPC), the Killzone 2 port, for showing that a PS3 game can run this way with a renderer of its own. We took ideas, not code.
- [RPCS3](https://rpcs3.net), [envytools](https://github.com/envytools/envytools) and the [nouveau](https://nouveau.freedesktop.org) project, whose public descriptions of the hardware made this possible.
- The [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), with parts of [Xenia](https://github.com/xenia-project/xenia), where the setup window, pause menu and overlay of our ports come from.

PlayStation is a trademark of Sony Interactive Entertainment. This project is not connected with Sony or with the makers of any game named here.

## Licence

The texts are under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/): use and change them, and say where they come from.

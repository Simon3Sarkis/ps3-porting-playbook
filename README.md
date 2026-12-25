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

# Installation and settings: how it looks, works, and why it is simple

What a player of our first port does, how it is built, and how you give your own game the same. The code for every game is in `kit/launcher`; the first game's own version is in [`features/setup-and-configuration`](features/setup-and-configuration). The Configuration program is in `kit/launcher/config`.

## What the player does

1. **Put everything into one folder,** in any order and with any names:

   | | |
   |---|---|
   | needed | the port's download, unpacked |
   | needed | their own copy of the game, decrypted: an `.iso` or a folder with `PS3_GAME` |
   | needed | RPCS3, just as it was downloaded (`.7z`) or as a folder. It decrypts the game's program on their PC, once |
   | needed | Sony's PS3 system software (`PS3UPDAT.PUP`), if their RPCS3 doesn't have it yet |
   | optional | the game's update files |

2. **Start the program.** One window looks through the folder by itself and shows a line for each thing: found, missing or optional, with a plain sentence when something is wrong.
3. **Press INSTALL.** For our first game it usually takes 5 to 15 minutes. It can be stopped and goes on later. Then the game starts, and from then on the program opens the game at once.

That's all. No command line, no Python, no compiler to install, no folders to choose.

**Something missing?** "Get what is missing" fetches RPCS3, the system software and the update from their makers, only when the player presses it. **The game itself is never downloaded, and nothing says where to get one.**

## Why it is built this way

| Decision | Reason |
|---|---|
| One folder instead of several "browse" buttons | Players don't know which file is which. The program does: it looks inside the files, not at their names |
| The window says what is wrong in a sentence | "Another edition", "is encrypted", "is an archive, unpack it first", "one part is missing" each need another step from the player |
| The game's code is made on the player's PC | The download holds no code or data of the game |
| The compiler comes with the download | The port must install on a PC without developer tools |
| Everything stays in one place | The installation, saves and settings lie in one folder, plus shortcuts. Only photos go to the player's Pictures folder. No administrator, no registry entries |
| A new version finds the old one | The button then says UPDATE. Saves and settings stay |
| Repair is built in | A damaged file is named and made again instead of a crash nobody understands |
| No launcher in front of the game | After the installation a double click opens the game |

## Settings outside the game: "GAME Configuration"

A small program of its own, beside the game and in the Start menu, with the game's name and icon.

- It shows **all PC settings**, with SAVE, RESTORE DEFAULTS and CLOSE, and asks when something isn't saved.
- **It is the way out when the game shows no picture** after a change: close the game, RESTORE DEFAULTS, SAVE.
- **It never writes while the game runs.** Game, setup and Configuration share one lock. SAVE reads the file anew and puts in only what was changed here.
- A damaged settings file is kept beside a repaired one.
- **One table of settings** (`launcher/src/options.cpp`) feeds the game's own pages, the Configuration program and RecompLauncher. A second list would go wrong sooner or later.
- What only works in the running game (fetching an upscaler, teaching a controller) is grey there and says why.

There is no settings window over the running game. If the game's own menus can take pages, the same settings stand there too, in the game's look, and take effect at once.

## Give your game the same

1. **What is general, and in `kit/launcher`:** finding and checking files, one-folder search, fetching, unpacking, installing, repair, update, the Configuration program's `config.cpp` and `game.h`, the guide maker, the release checks.
2. **What you replace:**

   | File | With |
   |---|---|
   | `game.txt` in your game's folder | title, title id, checksums, files that every good copy has |
   | `launcher/config/example.cpp`, `game.h` | a file like it: name, rows your PC can grey out |
   | `launcher/config/config.rc`, `launcher/launcher.rc` | your names, version and icon |
   | `launcher/src/options.cpp` | your table of settings |
   | `launcher/look/` in your game's folder | your look: colours, lettering, pointer, setup window (`make_setup_look`). `own_look.py` says what is missing |
   | `launcher/src/where.h` | the name of the lock and folders |
   | `runtime/src/menu_texts.cpp`, `game_menus.cpp` | your words, and how pages get into your game's menus |
   | `launcher/packaging/README.txt`, `guide/twisted_metal/` | your texts and pictures |

3. **The guide with pictures:** `launcher/packaging/guide/make_guide.py YOUR_FOLDER` makes a PDF from a page list (`en.py` is ours, as an example) and pictures you take. One real, large picture for each step, taken in neutral folders. Our own pictures aren't here, because they show the game.
4. **The release:** `tools/make_release.ps1` puts the package together, `launcher/packaging/check_release.py` and `look_private.py` search it for game files, for the upscaler makers' files, and for your name and folders. Plant your name on purpose once, to see that it is found.
5. **Test it like a stranger:** only the packed file, a new folder with foreign letters, an empty PATH. Then delete and damage every file in turn, stop it half way, install over an older version, and install without internet.

6. **A fault report that is easy to send:** SAVE A REPORT in the Configuration program makes one small file, without names, folders or parts of the game. It has to work after a failed installation too. Never ask testers for a picture of the memory: it holds the game.
7. **Steam Deck and Linux:** [`kit/docs/LINUX_SETUP.md`](kit/docs/LINUX_SETUP.md).

**Ask your assistant:**

```text
Read INSTALL_AND_SETTINGS.md, kit/launcher and kit/docs/INTERFACE.md. Give my game the same installation: one folder, one INSTALL button, repair, update, and a Configuration program outside the game with SAVE and RESTORE DEFAULTS. Tell me first which files you replace and what you need from me (name, icon, colours). Then build it, and test it from the packed file in an empty folder.
```

These files still name Twisted Metal in many places and don't build by themselves; `launcher/fonts` and `launcher/third_party` are in `kit/`, and your game needs an icon of its own.

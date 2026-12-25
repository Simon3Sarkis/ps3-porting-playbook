# Features that are not in the toolkit yet

Working code from the Twisted Metal port, as it stood while its version 1.0.0 was being finished (25 December 2026). It is made to be general, but it still has to be moved into `kit/`. Until then: **read it, take it over by hand, or let your AI assistant do that.** These folders don't build by themselves. They need the renderer, menus and settings around them; the places where they hook in are listed below. The paths inside each folder are those of the port.

| Folder | What it does | What your game has to bring |
|---|---|---|
| `setup-and-configuration` | **the installation as players get it:** one folder, one INSTALL button, repair, updates, the Configuration program outside the game, settings pages inside it, fault report, the maker of the PDF guide, the release script and its checks | see [INSTALL_AND_SETTINGS.md](../INSTALL_AND_SETTINGS.md) |
| `upscaling` | FSR 3 (built in), FSR 4, DLSS and XeSS (fetched by the player) | see [UPSCALING.md](../UPSCALING.md) |
| `effects-on-the-graphics-card` | the game's picture effects as compute shaders instead of SPU programs, with tests. The base for upscaling, HDR and photo mode | your game's own effects; ours are the example |
| `hdr-and-colour` | real HDR with calibration, exposure, contrast, colour | see below |
| `photo-mode` | the game stands still, free camera, depth of field, pictures up to 4 times the window's size | a file like `photo_game.cpp` |
| `any-frame-rate` | time steps, frame limits, a cap on very long frames, drives that compare speeds at many rates | the list of places that count frames |
| `camera-distance-wide` | camera options, view distance, wide pictures, removing old TV borders | addresses in your game |
| `faster-drawing` | vertices kept on the card instead of copied in every frame | nothing, but test it: off until proven for your game |
| `sound-output` | choice of the output device, a watch that counts every hole in the sound | nothing |
| `sound-night-mode` | quieter loud parts, louder quiet parts | nothing |
| `controllers` | the newest input layer: the device used last leads, teaching an unknown pad, adaptive triggers, mouse | your game's actions |
| `skip-logos-and-films` | skip at the start and by holding a button | where your game waits |
| `trophies` | the game's own trophies from the player's own copy, with notice and page | the conditions come from the game itself |
| `recomplauncher` | reports trophies to RecompLauncher (written from its public paper), makes its settings list | a name in the launcher's catalogue |
| `saves-from-the-emulator` | offers to copy the player's saves from RPCS3; never moves or changes them | title id |
| `several-versions-of-a-game` | one source for the disc and all its updates | your addresses |
| `record-and-replay-spu-jobs` | tools that record SPU jobs and play them again, and tests of rare timing faults | recordings from your own copy |
| `port-versions-of-toolkit-files` | files that are in `kit/` too, as the port has them: cures and speed that `kit/` lacks, but **without** some things only `kit/` has | - |

**`kit/` and the port have grown apart.** `kit/` knows system calls, raw SPUs and older library forms that the port never needed. The port has cures and speed that `kit/` lacks. Neither contains the other. So **never replace a file of `kit/` with one from here**: compare the two and carry over single changes, with a test.

The next larger step for this repository is to bring both together in `kit/`, piece by piece, each proven with a real game.

`*_game.cpp`, `places.h`, the effects and the scenes in the tests belong to Twisted Metal and are here as examples. The effects were worked out from what the game's own SPU programs do and then written anew as shaders. That isn't clean-room work, and we say so. Addresses in these files hold for that game's version 1.06 only. The whole port, with everything these files hook into, is in [twisted-metal-2012-pc-recomp](https://github.com/Simon3Sarkis/twisted-metal-2012-pc-recomp); its public source is brought up to 1.0.0 when that version is released.

## HDR: how it works
1. **The last effect is written twice:** once as ever in 8 bits, once as light without an upper end (16-bit floats). Above white the film curve goes on in a line instead of being cut off.
2. **Signs and scene stay apart.** A copy of the finished scene is kept before signs are drawn, and its alpha says at the end how much of the scene can still be seen. So both get a brightness of their own, and nothing is guessed.
3. **To the window** as HDR10 or scRGB, bent into the display's peak with all three colours alike, so the hue stays.
4. **Windows is asked first.** The driver may offer HDR10 also while HDR is switched off for the display. No HDR there: the old way, untouched.

A game has to say where its finished 3D picture is, and its last effect has to write the light picture. Look for where the game limits its light before its film curve: the uncut light is what counts. Signs must be drawn with blending that alpha can follow.

## Photo mode: how it works
- Standing still is the game's own pause, if that goes on drawing the scene. If not, you need a time step of 0.
- Only the camera is another one: ours from the beginning to the end of each picture, then the game's own again.
- Large pictures need no tiles. The same picture is drawn 16 or 64 times, each time shifted by part of a pixel, and put together. No seams.
- **Put back what changes only because another camera looks:** exposure, "was seen" marks, random numbers that drawing takes. To find these, compare the memory after a plain pause with the memory after a visit of the same length.
- Known gap: in one arena a room is black when the player's car isn't in it. The game itself leaves it out.

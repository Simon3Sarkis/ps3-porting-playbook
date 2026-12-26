# What changed in the kit

## 25 December 2026: two games in one
From the first game's 1.0.0: HDR with calibration, colours, upscaling by FSR 3, FSR 4, DLSS and XeSS (the makers' side), trophies with messages and their page, skipping of films, RecompLauncher's channel, night mode, choice of the sound output, adaptive triggers, the pointer that follows the last device, a pause that really stands still, two controllers that are one, quicker drawing. From the second game's tests 1 to 10: raw SPUs, two programs in one port, one window for both, reports in main memory, Configuration program, `TMX_RING=ram`, a shelf with four places, asking ahead for what is hidden, repairs of SPU programs, exact sound of films.

**What a game has to do that used the kit before**
1. Translate again. The main program comes out the same (checked with both games, byte for byte).
2. `launcher/src/options.cpp`, if the game has its own: it needs `Settings::read` (copy the function from the kit's file).
3. `natives.txt`: old lines stay as they are. New: whole functions, pieces, `closely`, `entry` (head of `tools/spu/natives.py`).
4. New entries of `game.h`, all may be missing: `players`, `triggers`, `in_play` and `paused` (only together), `spu_place`. Trophies: `trophies::game::servers, part, counted`. Skipping: `skip::what_plays`.
5. `rate.h`: `moment_begins()` once a picture gives even motion; without it every picture is shown at once, as before.
6. The words `fsr1` and `upscale::simple()` are gone.
7. `patches.txt` knows `hit`: it asks `code_hook` with the address + 80000000 and makes the call if `c.pad0` is 1 then.

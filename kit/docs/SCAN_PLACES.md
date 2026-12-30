# The scan of the heaviest places

`tools/scan_places.py` visits every place of a list by itself, looks all around, measures and makes a ranking. It sees places, not fights, and its numbers are for finding: the number that is told to somebody comes from `speed.py`, alone on the PC.

    python slot.py --share --minutes 10 python tools/scan_places.py GAME.py OUT --places all --sizes small --worst 5:plain4k,dlss --minutes 9
    (again until it ends with 0; 3 means there is more to do)
    python tools/scan_places.py --table OUT --with OLDER/scan.json

`small` (1280x720, no upscaler) shows what the processor needs, `plain4k` what the card needs. These are names of the game's own file; the table says for each what it was.

**Always scan with an upscaler too** (`--worst`). In one game a player had 50 instead of 240 FPS and nobody here could reproduce it: only with DLSS, FSR 3 or XeSS on does `moves.cpp` look for what moved, and it compared each moving draw with every draw of its kind in the last picture (13.6 of 16.1 ms). Every speed test had run without an upscaler. Look at the end of the line in the table: it names what really ran. A chosen DLSS without its files silently becomes FSR 3 (`TMX_UPSCALERS=FOLDER` says where they lie).

**A still view shows no fights.** The scan stands and looks. Many beings that move, shots, explosions and smoke are not in its numbers; the drops above came in fights. A good ranking is no proof that a level is fast: play it too, with an upscaler.

What other programs do at the same time lowers the numbers: above `--calm` processors (8) a place is measured again, at most three times, and what stays above is marked with `!`.

**Confirm the worst places alone** (`slot.py` without `--share`, a new OUT). In that game, 29 December 2026: beside others 11 of 22 measurements had more than 20 long pictures (up to 306 ms) though only 3 to 10 processors were busy elsewhere; alone four of these places had none (longest 16 ms). Alone, checkpoint 21/1 with DLSS: 1.0.2 154 FPS, with the cure 269. So a still view can show such a fault where enough moves in sight, but only with an upscaler.

One place takes about a minute for each way.
 Keep `OUT/scan.json` of each released version: `--with` says what became slower. Compare only scans made on the same PC with the same load beside them ("other" in the table).

## What a game has to bring: one file GAME.py (outside of the kit, it knows this PC)

| Name | What |
|---|---|
| `NAME`, `HELP` | name of the game; what the scan does to the game that no player has (stands above every table) |
| `PLACES` | list of texts, one for each place, e.g. `"20/1"` (level/checkpoint) |
| `SIZES` | `{"small": {variables}, "plain4k": {variables}, "dlss": {variables}}`: the ways of measuring |
| `Run(folder, place, size, seconds)` | starts the program hidden, silent, without controllers, in the new folder `folder`, at `place`; it must end by itself after `seconds` |
| `run.R`, `run.log`, `run.speed` | the folder, the file of `TMX_LOG`, the file of `TMX_MEASURE` (paths) |
| `run.wait()` | presses its way until somebody plays; True or False |
| `run.playing()`, `run.alive()` | does somebody play now; does the program still run |
| `run.where()` | `{"at": [x, y, z], "yaw": degrees, "pitch": degrees, "checkpoint": n}` or None |
| `run.look(yaw, pitch)` | turns the view to there (called 25 times a second; also the moment to keep the player alive and to close a page to read) |
| `run.picture()` | takes a picture, gives its path (only for `--pictures`) |
| `run.close()` | ends the program that it started, and no other, and deletes what it wrote |
| `run.go(place)` | optional: changes the place while the program runs, True when somebody plays there. Without it every place is a start of its own |
| `run.cpu()` | optional: seconds of a processor the program has had so far; with it the table says how much OTHER programs kept busy. Without it the column is the whole PC |
| `run.memory()` | optional: MB the program holds (for `--stay`) |
| `wait_turn()` | optional: False when nothing may be started now (the person the port is for plays) |

The start needs `TMX_STATS=1`, `TMX_MEASURE`, `TMX_LOG`, `TMX_FPS=unlimited`, `TMX_VSYNC=0`, `TMX_RATE_MOST=2000` (else everything ends at 240) and the `set =` lines of game.txt.
With `game.in_play` filled in by the game (without it only `run.playing()` at the end of a place tells): a direction in which a menu, a page or a film came up does not count, and the round is made again.

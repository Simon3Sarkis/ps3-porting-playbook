---
name: autoplay
description: Build, improve and run a program that plays a ported game by itself (levels, fights, menus) and reports crashes, freezes, slow frames and places where it can't get on, so that the user has less to test by hand. Use when asked to play a game through, tour all levels, or prove "no stutter" over a whole game.
---

# Autoplay: a program that plays the game

**You don't play. You write the program that plays,** then read its log and pictures and improve it. We did this with these tools; it found faults that tours of every level had missed. The lessons are in `LESSONS.md`, section 8.

## How it is built
    game memory --read--> SENSE --> DECIDE --> ACT --pad / mouse--> the port's normal input

- It reads the running game's memory, writes nothing into it, and acts only through the port's own input. So it meets what a player meets.
- **SENSE:** own place, view, health, ammunition, goal, enemies, menu or film or loading. Prove each value: change it in the game in a known way and see the number follow, also after a restart.
- **DECIDE:** a short list of states, highest first: loading, menu, dead, in danger, enemy, something to use, walk to the goal, stuck.
- **ACT:** send a turn once and wait until it has arrived. Give it human limits: 0.2 s to react, limited turning speed.

## Finding the way
1. The game's own knowledge: the map its characters walk on, solid things, names of areas and checkpoints.
2. A recorded route of points, not of timed buttons.
3. Feeling along, then a look at pictures of the stuck place.

**Stuck?** Suspect the port as well: a door that never opens can be a real fault. Compare with console footage.

## Two kinds of runs, never mixed
| Kind | Allowed | What it proves |
|---|---|---|
| clean | only the controller | a player can get through |
| aided | refilled health, jumps to a level | the level loads, looks right and runs; **not** that it can be won |

## Steps, one after the other
1. Tour: every level for 1 to 2 minutes. 2. Sense. 3. One room, ten tries. 4. One level, aided then clean. 5. All levels with the changes between them. 6. Other difficulties, frame rates, wide pictures, controllers.

## What it reports
For each level: kind, end reached, runs, time, deaths, longest standstill and its place, crashes, frames over 33 ms with cause, shaders built in play. **"Not run" is its own word.** Two settings are compared in turns, with at least ten runs a side for anything about fights.

Always left for a person, and say so: how it sounds, how it feels, whether it is too hard, whether a picture is beautiful.

## Rules
Hidden and silent runs through `kit/tools/run_queue.py`; a test copy with its own saves, never the user's; offline only, never against other people; logs and pictures stay on the PC.

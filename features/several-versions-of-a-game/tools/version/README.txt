THE OTHER VERSIONS OF THE GAME (1.00: the disc without its update; 1.01, 1.02, 1.04, 1.05: with an older one) - one source for all

Every address of the game in this source is the one of update 1.06. That address is the NAME of the place. Where it is in the other versions stands in the lists that make.py writes:
  tools/ppu/patches_100.txt ..   the lines of patches.txt with the places, old words and registers of that version, and behind them =NAME. One file for each: 100, 101, 102, 104, 105
  runtime/src/places.h           the addresses that the runtime uses, one column for each version: AT(0x17DFD70) is the place in the program that runs, one read from a table. An address that is not in the list does not compile. 0: that version has no such place
                                 CAR(0x4CE0), PLAYER_(0x8E94), MENUS(15140): places in the game's structures. Only 1.00 has them elsewhere; the matcher finds them by the instructions that use them
                                 WORD(0x671540): the instruction that stands at that place in the version that runs, looked at before something is changed there
The runtime tells the version by the entry address of the translated program (places_for in places.cpp). The translated code of 1.06 is the same as without all this, byte for byte; code_hook gets the NAME in every version, so rate.cpp and the others have one `case` for all.

WHEN SOMETHING CHANGES (a line in patches.txt, hooks.h, a new address in runtime/src: write it as AT(0x...)):
  python tools/version/make.py V106.elf FOLDER 1.00=V100.elf 1.01=V101.elf 1.02=.. 1.04=.. 1.05=..      about five minutes; read what it lists under "to look at"
  python tests/version/version_test.py V106.elf 1.00=V100.elf 1.01=..                                   seconds; notices a line that is in one list only, a check word that does not fit, an address without AT, and SPU programs that are not the same
  python tests/rate/rate_test.py . V104.elf                                                             the same checks as for 1.06, with the list for the version that is given
FOLDER then holds parts of the game: never give it away, like exe/ and generated/.

HOW SURE THE PLACES ARE (23 December 2026), measured with 1.00. The matcher lays both programs beside each other, function by function and instruction by instruction, without looking at strings, constants and tables of functions; with those it was judged:
  97.7 % of the instructions of 1.06 have a place. Functions: 20029 exactly the same, 8968 by their order, 370 by what calls them, 105 moved, 881 not there (1 % of the instructions)
  calls that were kept back, in functions that are the same: 30085 right, 1 wrong; in changed ones 41699 right, 170 wrong. Strings: 1380 right, 0 wrong
  a program with planted changes, where the answer is known, three times: 0.2 to 0.5 % of the given places wrong; at the kinds of places that patches.txt uses 1652 right, 1 wrong, and of 101 "not there" 7 wrong
So no list of 580 may be believed unread. All of 23 December was read: every place whose word is another one than in 1.06 (152), every constant that a rule reads (263, all the same), every register that rate.cpp uses (55 places), who reads and writes each of the 63 data addresses.
make.py writes A (whole function the same), B (the place is certain, something around it changed), C (look at it), - (no partner). The 9 in HAND were found by reading. The 4 in NONE need no cure: 1.00 does it once instead of twice or not at all.
The versions between are nearer to 1.06: 99.0 % (1.01), 99.1 (1.02), 99.3 (1.04) and 99.6 % (1.05) of the instructions have a place, 5 to 15 places a version are "to look at", all of them places that were read for 1.00. Their lists were not read line by line.

THE PROGRAMS OF THE SPUs are the same 42 in all versions, byte for byte, only somewhere lower. tools/scan/spu_programs.py gives them the names and places of 1.06 whatever it reads, so generated/spu is the same for all; spu_place() in places.cpp takes the difference off again.
SAVED GAMES are shared: 1.00 and 1.06 read what the other one wrote (shown with a story at 33 %). Not tried with the versions between.

ANOTHER EDITION OF THE DISC, or a program that nobody has seen: no list, and none can be made on the player's PC, because the matcher needs the program of 1.06 beside the other one. The setup says so.
NOT IN HERE: tests/rate/test_only.cpp, rate_drive.py and rate_phases.py work with 1.06 only.

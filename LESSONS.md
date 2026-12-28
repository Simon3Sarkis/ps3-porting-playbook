# Lessons: mistakes that cost time

What happened, why, and the **rule** we took from it. "(our conclusion)" means not proven.

## 1. The graphics card and the PC

**1.1 Test mistakes reset the graphics card.** Tests that build wrong shaders or addresses on purpose ran on the real card: more than 30 driver timeouts in one night, and a slow desktop until a restart.
**Rule:** no planted mistake that can hang, or reach outside its memory, runs on the card. Check those on the processor or by validation messages. Every shader loop has a fixed upper limit.

**1.2 It happened again hours after we banned it.** The ban was a text, and the test list wasn't read before it was started. **Rule:** the queue enforces bans, not a document. After one lost device, stop everything and look for the cause.

**1.3 A lost card said nothing.** Only "sending commands failed". **Rule:** the report about a lost device (last commands, memory just freed, the driver's fault data) belongs in the first version of the renderer.

**1.4 Memory given back while the card still used it.** **Rule:** tell the renderer first, wait for the card, then free it.

**1.5 The desktop became slow, and we said the PC was fine,** because we had only looked at processor load. Ended programs were still held by the driver. **Rule:** believe the report. Measure what a person feels: the desktop's frame rate, the disk queue, stuck programs.

**1.6 Drives filled up** by 50 to 100 GB an hour from run folders. **Rule:** look on the first day at what one run leaves behind, and let the queue delete it. Never delete through a junction: the real files go too.

**1.7 One hanging program held the queue.** **Rule:** every run has a time limit, and a run that hits it says "this is not a result".

**1.8 Long runs with Vulkan's validation layer all failed,** 8 of 8, while runs without it were fine for much longer. We don't know why. **Rule:** use the layer for short runs and recorded frames.

**1.9 The game's own setup started 32 compilers** and starved everything beside it. **Rule:** every program that compiles, the shipped setup too, reads one limit.

**1.10 The virus scanner deleted our test program,** three times. **Rule:** if a program vanishes, look there first. Never switch the scanner off by script.

## 2. Measuring

**2.1 The same program was once faster, once slower.** Other programs, other clocks, other starting places. **Rule:** compare in turns, A B A B. Best: switch the variant inside one running program every 1.5 seconds. Never compare with a number from another day.

**2.2 Means hid stutter.** The mean was 33.69 ms, but 26 frames took over 42 ms. **Rule:** always give the slowest 1 % and the longest frames.

**2.3 Good numbers hid uneven motion.** FPS, slowest 1 % and longest frame were all fine, yet a player at once felt the game "speeding up and down". Each of those numbers looks at the time between frames. The eye sees where things are, against the moment they are shown.
**Rule:** for each frame, record the time step the game was given, how far camera and player moved, and when the frame came out. The cause in our first game is still open.

**2.4 The first guess about the slow part was not enough.** **Rule:** make the map of one frame before optimising anything.

**2.5 Endless comparing** of variants that differed by 0.1 %. **Rule:** write down before the first run what would decide it, and how many runs are allowed.

**2.6 One run is a hint, never a number.** We had to take several figures back. If two runs of the same program lie further apart than the difference you ask for, the answer is "not known", not "about the same".

**2.7 Our best figure for watts came from a version that left work out.** **Rule:** beside every number for speed or watts stands a count of the work done.

## 3. Tests that prove nothing

**3.1 Steps said "right" though nothing had happened.** Three long drives "passed" after the car was lost. **Rule:** each step states a minimum of work, such as seconds in a match, and fails below it.

**3.2 A count that nobody feeds always says zero.** A script counted sound gaps by a log line that this build never wrote. Zero looked like good news. **Rule:** a count of faults has to show in the same run that it can count. "Found nothing" and "did not look" must never print the same.

**3.3 Random numbers from a tame range.** A native routine was wrong for shading values above about 2,900. The test drew values up to 3. **Rule:** random tests go to and beyond every limit in the code.

**3.4 Planted mistakes "noticed" by the linker,** or by a test that was always red. **Rule:** first the right program passes each test alone. A planted mistake counts only if it compiled and the test itself refused it.

**3.5 Two truths.** The button test had its own table of keys, the game used another. **Rule:** a test uses the program's table, not a copy.

**3.6 Rare faults were called bad luck.** One freeze came once in about 800 to 1,500 starts. **Rule:** count every start in one table with version, load and result. Say "seen M times in N starts", never "gone". For a fault you found, make a build that provokes it, and try it without and with the cure.

**3.7 "Fixed" in the notes, not in the project.** **Rule:** "fixed" means in the main tree, with a test that fails without the fix.

**3.8 Key presses by the clock came too early** on a busy PC. **Rule:** scripted input follows the log or the game's state, never the clock.

**3.9 A larger resolution "passed", but nothing was sharper.** **Rule:** test the aim, not only the switch.

**3.10 Most red steps were faults of the tests.** About 23 of the last 28. The scripts ran together for the first time in the big round, at night. **Rule:** run each step once against a known good build first.

**3.11 A random test missed a shortcut's fault,** because its memory was so small that every page was watched at once. **Rule:** a random test needs room that nobody has touched yet.

**3.12 Ten runs refused to start and nobody noticed for an hour.** Windows takes `F30a` and `f30a` for the same folder. **Rule:** a series says at its end how many of its runs exist.

## 4. The game's threads against ours

Most of our hardest faults come from one difference: on the console some steps are "practically at once". On a PC any thread can lose its processor in between.

**4.1 The start that hung.** We reported a frame as shown before we had read the commands behind it. Separately, the game overwrote a jump on which our reader still slept. 9 of 12 starts hung without a frame limit, 0 of 72 after the fix.
**Rule:** report only what is read and done. Wherever the game writes over something the chip has "surely" read, wait for the reader.

**4.2 The cure gave up after 0.1 s,** too short under load. **Rule:** a wait that gives up needs a long limit and a loud line in the log.

**4.3 A lost wake-up.** A value was compared and read in two steps. **Rule:** compare the value that was read once. Every sleep can be woken by the thing it waits for, and has a time limit as well.

**4.4 A fixed sleep instead of a real wait** made loading take 2.5 to 10 s instead of 0.1 s on the Deck. **Rule:** wait for the event itself.

**4.5 Our runtime put a computing SPU to sleep.** "No command for a while" was taken for waiting, but a sound decoder gives no commands either. A 5 ms job rested up to 5.5 s. **Rule:** conclude "it waits" only from something the program did.

**4.6 A freeze inside the physics library's job queue.** A helper finds nothing to do and signs off a moment later. If the main thread adds a job in that gap, it still counts the helper, starts nobody, and waits for ever.
**Rule:** ask every job queue: who still counts somebody that has already gone? Our cure is a net: the waiting thread looks every 2 ms whether a job lies there and nobody is counted. In a test build that holds every helper in the gap it saved the game 21 times in one match.

**4.7 Memory that is used again after a fixed number of frames is a clock.** While loading, the game started SPU jobs whose descriptions it overwrote two frames later. On the console two frames are 67 ms, at 144 FPS they are 14.
**Rule:** look for work that is started and never waited for. The higher the frame rate, the closer it gets to the edge.

**4.8 A wait that counts jobs is no wait.** Our first cure for 4.7 waited until "as many jobs are done as were pushed before". A later job that ended first was counted in place of an older one. **Rule:** a counter says how many, never which. Wait for all of them, or for the very job.

**4.9 The compiler removed the game's waiting.** A loop that reads a word again and again, with an empty delay function in it, became a single read. It crashed far away from there. **Rule:** protect such loops from the first translation on.

**4.10 The game's own mistake looked like ours.** The second game sometimes stood still in one kind of place. One of its SPU programs gives back a memory block that doesn't exist. Mostly that does no harm, by chance.
**Rule:** for a standstill, record the state from the start and look for the **first** wrong state, not at the moment it stops.

**4.11 With a dump solved, without one not.** One freeze was explained within half an hour from a full dump. A sound fault left only a log line and is still open. **Rule:** never end a standing game before a full dump, with SPU memory and stacks. A watcher should do this by itself.

**4.12 A short sleep was long.** `usleep(40)` really took about 515 microseconds. **Rule:** measure the system's sleeps on the first day.

**4.13 A game without a lock relies on the chip being quick.** The second game writes its menu into the same memory for every frame and only sleeps a little before. We read it 10 ms later instead of 1, and 1 frame in 150 was torn. **Rule:** the time from "commands released" to "vertices read" is part of being right, not only of speed.

**4.14 Less load made fights slow.** Raw SPUs watched a count of jobs without a pause. We let them sleep until the game raises it. But it does so in two places, and only one of them woke the SPU. In a fight the queue behind the other filled up, the game slept 30 ms at a time for it, and 34 pictures in a row came at 7 a second.
**Rule:** search the whole program for **every** store that writes the word. A profile shows mostly the common one (our conclusion). Test in a fight too.

## 5. Pictures

**5.1 One register was ignored and everything was too dark.** **Rule:** log every unknown register with its first value, also harmless ones. The chip starts with the library's values, not with zeros.

**5.2 Letters missing for half a second,** because only samples of a texture were compared. **Rule:** no samples. Let the system report written memory, and look **after** a wait, not before it.

**5.3 Hunting a fault that the console has too.** The camera sinks into the ground on a PS3 as well. The other way round, a black floor looked right until footage showed a lit one. **Rule:** compare with the console first, level by level.

**5.4 "The newest value there is" was good for the sun and wrong for characters.** Visibility answers were allowed to be one frame old, and characters vanished. **Rule:** what the game reads itself is exact. Save the waiting by answering all questions at once.

**5.5 Reading beyond memory gave zeros without a word,** and the world turned blue. The chip adds addresses in 29 bits. **Rule:** no address outside memory without a line in the log.

**5.6 "Colour lies there, so depth is off" was only half of it.** With every colour masked, the depth is what that memory gets: a shadow map. **Rule:** a shortcut for a contradiction in the registers names both cases and tests both.

**5.7 An empty texture slot points at address 0, and that can be the screen.** We fetched the whole picture back from the card for 128 bytes, five times a frame. **Rule:** list every wait for the card with its cause, also when the speed is still good.

**5.8 The expensive part was not drawing.** Of 26 ms, 15 went into bringing pictures back, asking about written pages and destroying images. **Rule:** sample the drawing thread before making draws faster.

**5.9 Values change between the pieces of one draw.** The same small object three times, each with its own place. We drew at the end, with the last place for all three. **Rule:** when something changes while pieces are waiting, draw the pieces first.

**5.10 "Alpha is 0" means "0 or less".** A target without floats cuts to 0..1 before the comparison. We compared the raw number, and a whole kind of object vanished. **Rule:** compare as the target stores it.

**5.11 After a change that must not change pictures,** draw the same recorded frames with the old and the new renderer and compare to the pixel. It takes a minute and says more than any look.

**5.12 A memory a little larger than the largest program.** The chip keeps 544 instructions for vertex programs, one program has 512 at most. The second game loads 527 at once. Ours went round and spoiled the first program, so a floor was missing in one level. **Rule:** a counter that goes over the end is a line in the log.

**5.13 A missing thing is found by its picture.** Put all textures that a recorded frame uses on one sheet, with the draws that use them. The thing was there, so it was asked for and lost by us, not forgotten by the game.

**5.14 One piece of memory, two shapes.** Shadow maps and glow share it in every frame. **Rule:** what is cleared or wholly overwritten needs nothing from before. The rest can change its shape on the card.

**5.15 An old answer belonged to another lamp.** A count of visible pixels that wasn't there yet was answered with the count that its place had held before. But the game gives the places to its lamps in turn. 1,748 of 2,395 late answers were wrong by more than a fifth, the glow became far too strong, and the picture went white beside a fire. **Rule:** an old answer may only stand in for a new one if both belong to the same object. The same address doesn't prove that.

## 6. Things tied to the frame rate

**6.1 There is no single switch.** About 580 lines had changed in the end. **Rule:** plan the search by kinds ([PLAYBOOK.md, step 11](PLAYBOOK.md#11-unlocked-frame-rate)).

**6.2 Rounding makes real advantages.** A machine gun fired up to 25 % faster. A pause of 0.08 s is 0.1 s at 30 FPS and 0.083 s at 120. **Rule:** let time run in every frame, but let timers end only where they would end on the console, or keep the remainder.

**6.3 "Ready" was said too early.** An hour later a weapon proved about 5 times too strong at 144 FPS. **Rule:** each "yes" names what was not tested. Mark every change "measured", "only run" or "only read".

**6.4 Cures can do harm.** One measured worse than nothing. Another would have halved a weapon's speed. **Rule:** nothing goes in on reading alone if it can be measured.

**6.5 A hook that never ran looked like a cure.** It hung in the function that resets the clock, not in the one that counts it. **Rule:** before comparing, prove by a number that the hook runs as often as it should.

**6.6 Two runs say nothing about a fight.** The same script gave the player 0 and 735 points of damage at the same rate. **Rule:** at least ten runs a side, a mean and its spread, and what the enemies do, not only how it ends.

**6.7 A step that is counted twice.** At a change of animation the game added the height of the new pose after its first step, then walked the same way again. At 30 FPS the sum was right. At 120 some jumps were only half as high, and the characters ended below the floor. Nothing in it is a constant or a counter.
**Rule:** look at everything that is worked out once "from where we are now". Compare whole movements at both rates, not speeds.

**6.8 A formula that fitted was still the wrong cause.** It matched in 40 of 40 cases, and the cure changed nothing. **Rule:** before building a cure, read the value at the suspected place while it happens. A hardware watchpoint named the guilty function within a minute, three times.

**6.9 The answer lies in the game's own clock.** The second game has one structure with its clocks and one function that counts timers down, used in 375 places. **Rule:** find that structure first, then all its readers, and follow each value to its **last** use. One use lay 180 lines behind the load. It was where every enemy chooses its target.

**6.10 The game plays a recorded controller.** One scripted scene moves by a recording with one entry per frame. At 120 FPS it was over after a quarter of the time. No constant and no counter gave it away. **Rule:** compare scenes that run by themselves too, by places at fixed times.

**6.11 Above 60 pictures a second, button presses were lost.** The speed of the game was right, but at 120 only 2 of 14 short presses fired the gun, at 144 only 1. The game reads the controller on a thread of its own every 16 ms and takes the input over once a picture. A new press got lost when a picture had no fresh look. With a pause that follows the rate, two looks a picture, it was 14 of 14. **Rule:** after a change of the rate, count short presses at every rate too, not only speed.

**6.12 The rate stopped at 90.** Set before the start, 120 came. Raised step by step in the running game, it stayed at 90: the game has two frame timers, and we knew one of them only by the value it starts with. After the first change it was a stranger. **Rule:** count the game's timers, know each again at every value you may have given it, and test the change in the running game, more than once.

## 7. Release

**7.1 It worked only on the builder's PC.** **Rule:** test from the packed file, in a new folder with foreign letters, with an empty PATH. Start the packed program after every join.

**7.2 A damaged file was called good.** **Rule:** delete and damage every single file in turn.

**7.3 Ways to lock yourself out:** the keyboard set to "nobody", a page that waits for a key when only a controller is there. **Rule:** menus always listen to every device, and every wait ends by itself.

**7.4 We built a launcher and dropped it.** **Rule:** show a sketch of the way from double click to game before building it.

**7.5 A person played late, and found in one evening what 75 test steps had not.** Three of the six points were no faults by our tests' measure at all. They were what a player wants. **Rule:** let somebody play when the first scene draws, when the frame rate is unlocked, and when the setup exists. Write their words down before anybody explains them.

**7.6 The quick parts never ran in the packed game,** because program and library each had their own copy of a variable. **Rule:** the log says at each start which quick parts are in use, and a test reads it.

**7.7 Tests left 74 files with build paths in the finished release.** **Rule:** the release check runs last, and no test writes into the release.

**7.8 Five keys were accepted and refused at the next start.** **Rule:** write, start again, compare.

## 8. A program that plays the game

For the second game we wrote a program that plays by itself: it finds the way, acts, and reacts to what happens. It found faults that no tour had shown.

**8.1 It stays outside the game.** It reads the running game's memory, writes nothing into it, and acts through the port's own input. So it meets what a player meets.

**8.2 Look into the game's data before writing a search.** The map that the game's own characters walk on, the solid things of the level, and the names of areas left in the data are the plan of the level, in order.

**8.3 Don't learn walls from being stuck.** A closed door or an open menu was "learnt" as a wall and shut the real way. Work out from the solid things where the floor is and whether a body fits.

**8.4 Send a turn once and wait for it.** It arrives 18 to 102 ms later. Correcting before that makes the view swing.

**8.5 Two kinds of runs, never mixed.** Without help: a proof that the game can be played. With help, such as refilled health: only "the level runs to its end". The result says which.

**8.6 The judge names the reason.** Reached or not, time, deaths, the longest standstill and its place, slow frames and their place, and whether the game crashed or was stopped by us.

**8.7 When it is stuck, suspect the port too.** Three faults of the port came out on the first evening this way. But an aid makes faults of its own: refilling the health of a dying player left them neither dead nor alive.

**8.8 What it can't judge:** how it sounds, how it feels, whether it is too hard, whether a picture is beautiful. That stays with a person.

**8.9 Work offline first.** Keep each level's map in a file and a small tool that walks a way over it without the game. A run takes minutes, the same question offline a second.

**8.10 A level is played to its end when the next one has begun,** not when the last place was reached.

## 9. The setup on other people's PCs

**9.1 "Install again" deleted what it still needed.** Files that the translators had laid beside the programs were on nobody's list. The made-up game of our tests wrote nothing there, so every test was right. **Rule:** a made-up game does everything a real one does.

**9.2 Repair deleted first and fetched afterwards.** **Rule:** what is damaged stays until the new one takes its place. Write down the last step before you do it, so that it can be done again from any point.

**9.3 A folder that holds more than the disc.** Everything lying in it was counted as the game, and when the player cleaned up, the game asked for a repair at every start. **Rule:** only what the disc really has is the disc.

**9.4 An update could delete a file of the player's** that had the name and size of one of ours. **Rule:** delete only what your own list says you made.

**9.5 The place was asked for twice.** The log that already lay there made the folder "taken", and a second one came. **Rule:** choose once, when INSTALL is pressed.

**9.6 A damaged file was called "not found",** because two lines that both say what is wrong were joined with "or". **Rule:** damage every file once and read the words the player gets.

**9.7 The report was missing when it was needed most:** after a failed installation. **Rule:** try the fault report after every kind of failure.

**9.8 Build folders were in the finished programs,** through `assert` and `__FILE__`. **Rule:** `-DNDEBUG`, `-ffile-prefix-map`, and a search of the finished file.

## 10. Speed: ask what the time is spent on

**10.1 Asking was dearer than writing.** One game sets its shaders' constants by about 2,000 small writes a picture, and before each one we asked Windows what else had been written there: 9 to 11 of 18 ms. Our own statistic counted only a part of it. **Rule:** samples of the thread with true call chains, before believing your own counters.

**10.2 "It reaches 144 without the edge smoothing" was wrong.** Leaving that work out had also left out the glow. **Rule:** when you switch something off to see what it costs, look at the picture and name everything that is gone.

**10.3 Rules of an unknown effect show in made-up pictures.** We put steps, bumps and discs in the place of the scene and let the game's own SPU program smooth them. That showed in an hour what recorded scenes had hidden. And compare first: two games carried two different versions of the same well-known program.

**10.4 We measured what we had thought of.** Clock, driving, jumping and shots were right at every frame rate; the fog and the stairs were not. **Rule:** let a tool compare everything in memory at two frame rates (`kit/tools/rate_scan.py`), then measure whole movements by hand.

**10.5 A test program that ends in the middle looks right.** In a game without films, our system tests stopped at the 21st of 151. The lines before it said "right", so nobody noticed. **Rule:** the runner knows how many tests there are before it begins, names the one that ended the program, and goes on with the next.

**10.6 Nobody had seen the shaders before.** In 189 s of play, 298 pipelines were made while a draw waited. We knew one kind of archive, this game packs its shaders in its own. Now we catch each where the game opens it: at a first start the waiting fell from 5.11 s to 1.46, and to 0.34 with states learnt from earlier play. **Rule:** for stutter, look at first draws early. The log says how many shaders were found beforehand, and zero is a warning.

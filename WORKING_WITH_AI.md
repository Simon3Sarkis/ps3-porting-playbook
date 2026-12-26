# Working with AI agents on a port

Most of the code of these ports was written by Claude through Claude Code: one lead session, and several agents that each work on one part. A human chooses the goals, makes the decisions and plays the game. This page is what that needed. Most of it would hold for a team of people too.

## What the human does
- Chooses the game and brings their own copy.
- Decides what a player should get, and what must never change.
- Gives permission for anything that leaves the PC: repositories, releases, posts.
- Plays early and often. No script replaces that.

## Rules from the first minute
1. The human's originals are read only.
2. No game data, keys or code made from a game in version control or in a release.
3. Nothing is copied from projects without a fitting licence. Note where each idea or file came from.
4. Every run goes through one queue (`kit/tools/run_queue.py` is a small one). The human's own use of the PC always comes first.
5. Hidden is the default: no window, no sound.
6. End only programs you started, by process number and never by name.
7. No unknown system call is answered silently.
8. "Fixed" means: in the project, with a test that fails without the fix.
9. Every report has a "not tested" list. The reports without one looked better than they were.

## What can run side by side
The graphics card is the narrow place, not the number of agents. At the worst moment 30 runs waited for it.
- At most about three agents that need the card for long. (our conclusion)
- Any number of readers beside them. Three agents read all 553 changed lines of one night in about an hour, and found 8 wrong ones.
- Give out work that needs no card first.

More agents also use up a plan's limits quickly. Eight at once nearly emptied ours in one night. What works for us now is **one agent for each game**, with no helpers of its own, long tests as plain scripts (they cost nothing), and no agent that only waits.

**Several games, one toolkit.** For one evening three agents changed the same toolkit folder at once, and a test version was built with another agent's half-finished work in it. Since then:
- Each agent has its own copy (`git worktree`), records there as often as it likes, and hands over only finished, tested work in one piece, after taking in what the others have finished.
- What a person gets to play is built from a recorded version, never from a folder somebody is working in.
- A released game stays on the version it was proven with until it gets an update.
- Every night a plain script saves everything that can't be made again to another drive, builds every game with the newest toolkit and plays a short hidden piece of each. If one is wrong, it names the changes since the last good night.

## The brief of an agent
An agent doesn't see your conversation. Its first message holds:
1. The goal in one sentence, and what "done" means, in numbers.
2. What is known, what was tried and failed, which files to read.
3. Its own folder, and the list of files it owns. Everything else is read only.
4. All rules above, in full.
5. Limits: compile jobs, longest run, number of comparisons.
6. Tests: each one can fail, and has been seen to fail.
7. A note file that it keeps up to date, so that another one can go on at any moment.
8. The form of the report: summary, tests with numbers, pictures it looked at, **not tested**, open points, assumptions.

## Joining
- One joiner, from the first delivery on, always the whole tree.
- After each join: all tests, one real start, and a start of the **packed** program.
- One owner for each file and each table. Two agents once built the same menu rows.
- Use version control from the start. We passed parts around as scripts at first and paid for it.

## The independent reviewer
Before a release, and before anyone says that a hard bug is fixed or a goal is reached, a fresh agent looks at it. It only reads, and it tries to prove the work wrong.
- Give it the files, the claims and the rules. **Never** your opinion, your reasons, or what others found.
- Always ask two things as well: is anything in our sources generated from the game's code? Which tests were not repeated?
- Answer every finding: fixed, or shown to be wrong.

It pays off. In one round it found eight faults that nobody inside had seen. It also found game-derived code in our own source.

## Notes
- Two files: **STATE**, one page, always rewritten (what is installed, running, waiting, undecided), and **LOG**, only added to. One long diary put outdated bans beside valid ones.
- Tools and notes live in the project from the day they are written, not in a temporary folder.
- Mark what you know: *seen in a run*, *read in the code*, or *guessed*.

## What AI got wrong here
- It said "ready" after the planned tests, not after looking for what nobody had planned.
- It trusted a zero from a test that had never counted anything.
- It took a rare freeze for bad luck for many hours.
- It named times that slipped by hours, because the estimate left out what each test still brought to light.

Most of the rules above exist because of these.

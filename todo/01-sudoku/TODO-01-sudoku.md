---
schema_version: 1
id: sudoku
domain: 01-sudoku
status: active
title: "TODO-01 -- Sudoku"
---

# TODO-01 -- Sudoku

> **Goal:** Puzzles with one solution, levels named by the reasoning they need, hints that explain, equal to the approved design and complete.

> **Current state:** Measured 2026-12-17 at `2c7cba6`. `engine/engine.c`, `src/main.c` and `tests/engine_tests.c` are the template program. The design approved on 2026-12-17 is in `design/`; it replaces the one of 2026-12-16. Its puzzles of the three upper levels are stand-ins. Nothing here waits for Impossible OS.

## Inputs

- [Design contract](../../design/SPEC.md), [live design](../../design/sudoku.html), [frames](../../design/frames/) and [every element](../../design/layout.json).
- Impossible SDK `docs/specs/2026-11-23-interface-and-apps-design.md`: where a feature belongs. `sdk.json`: its commit.
- `tools/sdk_needs.json` and `tools/sdk_ready.py`: the SDK controls each window section waits for. Such a row becomes ready by itself when the SDK stamps them.

## Outcome

- Every puzzle has one solution, needs its level's reasoning and never a guess.
- Every state of `design/` passes against the built program in both themes.
- A puzzle, settings and statistics survive a restart. Preserve damaged bytes separately and start clean per design/SPEC.md Keeping.

**Adjacency:** list=not-applicable (there is one puzzle, not a collection); document=not-applicable (nothing is printed or sent); settings=applicable @ D01 T01 §21; reporting=applicable @ D01 T01 §20; notifications=not-applicable (a game never interrupts); permissions=not-applicable (it reads and writes only its own file in the user's folder); audit=not-applicable (no shared record exists); exchange=not-applicable (no data is worth moving); reverse=applicable @ D01 T01 §6

**Adjacency rationale:** Undo is the reverse of every step; Reset, start again and a new puzzle ask first.

## Implementation Order

| Order | Section | Deliverable | Depends On | Status |
| ----- | ------- | ----------- | ---------- | ------ |
| 1 | §1 | Solver | -- | [x] |
| 2 | §2 | Human techniques | §1 | [x] |
| 3 | §3 | Generator and five levels | §2 | [x] |
| 4 | §4 | Puzzle of the day | §3 | [x] |
| 5 | §5 | Entering one's own puzzle | §3 | [x] |
| 6 | §6 | Moves, notes and colours | §1 | [x] |
| 7 | §7 | Hints in three steps | §2, §6 | [x] |
| 8 | §8 | Statistics and the kept puzzle | §6, §4 | [x] |
| 9 | §9 | Native frames and layouts against the design | -- | [x] |
| 10 | §10 | Selenium UI and the colours of the contract | §9 | [x] |
| 11 | §11 | Window, first row and foot | §9, §10, §3 | [x] |
| 12 | §12 | Windows 11 title bar | §11 | [x] |
| 13 | §13 | Grid | §11, §6 | [x] |
| 14 | §14 | Digit keys and tools | §13 | [x] |
| 15 | §15 | Playing by pointer, touch and keyboard | §14 | [x] |
| 16 | §16 | Messages: hint, check and result | §15, §7, §8 | [x] |
| 17 | §17 | Level and More menus | §15, §4, §5 | [x] |
| 18 | §18 | New puzzle and pause | §16, §17 | [x] |
| 19 | §19 | One's own puzzle in the window | §18, §5 | [x] |
| 20 | §20 | Statistics and help | §8, §17, §19 | [x] |
| 21 | §21 | Settings | §8, §19, §20 | [x] |
| 22 | §22 | The puzzle that waits | §8, §18 | [x] |
| 23 | §23 | Screen reader | §19, §20, §21, §22 | [x] |
| 24 | §24 | Small windows and maximise | §23 | [x] |
| 25 | §25 | Every scale, contrast and size | §24, §19, §21, §20, §12 | [x] |
| 26 | §26 | Endurance, notices and the archive | §23, §25, §29, §32 | [ ] |
| 27 | §27 | The operator's look | §26 | [ ] |
| 28 | §28 | Drawing only what changed | §25 | [x] |
| 29 | §29 | Speed and resource limits | §28 | [x] |
| 30 | §30 | README, pictures and docs | §16 | [-] |
| 31 | §31 | Website and drift | §32 | [ ] |
| 32 | §32 | README, pictures and docs, reviewed whole | §16 | [x] |
| 33 | §33 | Comparative responsiveness against HoDoKu | §28 | [ ] |

## 1. Solver
> **Started:** 2026-12-17T03:02:39Z

Exact solving and counting of solutions, fast, with a budget.

**Corrected 2026-12-17:** The plan review found undefined results, work limits and fixtures. Use 81 row-major bytes (zero empty, 1 to 9 given), reject any other value before shifting, and report all zero-based indices sharing a repeated nonzero digit in any unit. Test rows, columns, boxes, overlap, disjoint clashes and a duplicate-free contradiction with no clash. Never change the input.

Count to two in a single solve. Charge a node per visited board including the root and forced placements. Stop before exceeding the caller limit, with a distinct exhausted result even after one answer. Verify zero, one and multiple solutions, every clue and unit, invalid bytes, depth 81 and exhaustion before and after the first answer. Use iterative fixed storage under 2 KiB and a default 100,000 nodes per puzzle. The seeded hard set measures search branches, separate from human grades in §3. Run the independent comparison in the SDK tests and verify targeted logic mutations for propagation, counting, clashes and budget fail at runtime.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Build order:**

1. Create the reproducible corpus with `tools/make_hard.py` and an independent plain recursive search in the host tests. Done when: 10,000 distinct unique boards require at least five branch points each in the reference search.
2. Declare the result and grid in `engine/solve.h` and add `engine/solve.c` to both targets in `CMakeLists.txt`. Done when: the known hard set is solved.
3. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [x] Solve by constraint propagation and search in `engine/solve.c`. Done when: 10,000 hard puzzles made by `tools/make_hard.py` are solved within the node budget and agree with a plain search. Cheaper substitute: plain search.
- [x] Count up to two solutions. Done when: puzzles with none, one and many are told apart. Cheaper substitute: the first solution.
- [x] Name the squares that clash in an impossible grid. Done when: the table passes. Cheaper substitute: a plain no.
- [x] Stop at the budget and say so. Done when: an empty grid and a hostile one both return in time. Cheaper substitute: running on.
- [x] Commit: `engine: solver`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §1 | 7f4d445119b508df71802d11fa2404d8f453ed1c
> **Review:** `docs/reviews/d01-t01-s1.json`

## 2. Human techniques
> **Started:** 2026-12-17T03:44:47Z

The steps people use, each with its proof, from singles to chains. Levels and hints are made of them.

**Corrected 2026-12-17:** The plan review found that a right answer could conceal a wrong deduction. Declare the logical state and proof in `engine/techniques.h`, wire the shared CMake engine and verify the following independently.

Start from row-major grid bytes 0 through 9. Logical candidates are legal digit bits 1 through 9 narrowed by previous deductions, independent of notes. Reject malformed masks, duplicate givens, empty domains and missing unit digits. Distinguish invalid, local contradiction, solved, stalled, chain budget exhausted and a step. Every step places one digit or eliminates one or more candidates at a single target. Propagate placements to peers and retain other eliminations. Test eliminations leading to placement.

Choose naked then hidden singles (Easy), naked then hidden pairs (Medium), naked then hidden triples, pointing and claiming (Hard), X-wing, swordfish, XY-wing and XYZ-wing (Expert), simple colouring then alternating bivalue XY-chains (Master). Break ties by stable scan order. Colouring uses conjugate links for traps and contradictions. Limit chains to 12 peer links with a caller work bound and fixed storage. Include ordered witnesses and the digit or mask in each reason. §7 owns prose.

Test every rule with positive and near-miss fixtures, including line orientations, competing steps, invalid input and bounds. Independently reconstruct the exact action from the prior state and witness, reject corrupt proofs and verify ordering. Over 100,000 deterministic distinct grids from uniquely verified puzzles and their intermediate placements, verify all placements and eliminations against the known solution. Never count inconclusive searches. Compile targeted faults for detection, proof, ordering and progress and require runtime failures.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Build order:**

1. Write `engine/techniques.c`. Done when: every step agrees with the solver.
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [x] Write naked and hidden singles, pairs and triples in `engine/techniques.c`. Done when: no step ever removes a right digit over 100,000 grids. Cheaper substitute: singles only.
- [x] Write pointing and box-line steps. Done when: the same test passes. Cheaper substitute: leaving them to search.
- [x] Write X-wing, swordfish, XY-wing and XYZ-wing. Done when: the same test passes and each is found in a grid made for it. Cheaper substitute: fish only.
- [x] Write simple colouring and chains up to 12 links. Done when: the same test passes. Cheaper substitute: trial and error.
- [x] Return each step with its kind, its reason and its squares. Done when: a test rebuilds the conclusion from the squares alone. Cheaper substitute: a name.
- [x] Give the easiest step first. Done when: no step is given while an easier one exists. Cheaper substitute: any.
- [x] Commit: `engine: human techniques`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §2 | c2384144e58c9354ac606d83f63d8b7ba7a7ca2f
> **Review:** `docs/reviews/d01-t01-s2.json`

## 3. Generator and five levels
> **Started:** 2026-12-17T04:02:17Z

A level is named by the reasoning it needs, never by the number of clues.

**Corrected 2026-12-17:** The original plan left budgets, symmetry, required deductions and the window boundary unspecified. §5 needs generated boards for comparison. Use the following contract in `engine/make.h`, link `engine/make.c` in the shared CMake engine and call the checks in `tests/engine_tests.c`.

- Generate from a 32-bit unsigned seed and level using fixed integer operations. Bound attempts, 41 rotational orbits per attempt (centre alone), solver nodes and chain work per call, and 729 deductions per trace. Distinguish invalid input and exhaustion. Publish only after SOLVE_UNIQUE and successful grading. Test each limit including exhaustion after one answer.
- Replay from the clues through logic_next and logic_apply with persistent eliminations to SOLVED. Reject stalls, contradictions and limits. Independently check peak difficulty and every rule mapping. Hard includes both triples, pointing and claiming. Master includes simple colouring and XY chains.
- Check 10,000 distinct boards for half-turn clue symmetry and uniqueness by independent counting. Check fixed vectors on host and Windows. Plant runtime faults in seed, symmetry, uniqueness, grade, stock and budget handling.
- Start empty. Each idle call attempts one refill at the requested level, advances the seed even on failure and preserves both queued puzzles on interruption. Reject duplicate stock. Take twice in order within 50 ms per call, report empty immediately and test refill. Measure cold generation from request to validated board, 99 of 100 seeds within three seconds per level. §18 owns scheduling and presentation.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Build order:**

1. Write `engine/make.c`. Done when: every puzzle has one solution and its level.
2. Time it. Done when: each level is in its budget.

- [x] Make puzzles from a seed with symmetry in `engine/make.c`. Done when: 10,000 puzzles have exactly one solution and the same seed gives the same puzzle on every machine. Cheaper substitute: removing at random.
- [x] Set the levels: Easy needs singles, Medium pairs, Hard pointing and boxes, Expert wings and fish, Master chains. Done when: 1,000 puzzles of each level need a step of their own level and none above it. Cheaper substitute: counting clues.
- [x] Never need a guess. Done when: every puzzle is finished by `engine/techniques.c` alone. Cheaper substitute: search.
- [x] Keep a stock of two puzzles for each level, made while the program is idle. Done when: New puzzle receives one within 50 ms at every level and §18 checks the visible frame. Cheaper substitute: waiting.
- [x] Reach Master within 3 seconds when the stock is empty, or show that it is being made. Done when: the 99th of 100 seeds is in time. Cheaper substitute: an easier one in silence.
- [x] Commit: `engine: generator and five levels`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §3 | 191bb476f10711ac71499c3d385f88e8544edd3d
> **Review:** `docs/reviews/d01-t01-s3.json`

## 4. Puzzle of the day
> **Started:** 2026-12-17T05:21:41Z

One puzzle for a date, the same for everyone, without the internet.

**Corrected 2026-12-17:** The plan lacked a date mapping and streak table and counted only 3,650 days. Link `engine/daily.c` in the shared CMake engine. Call `engine/daily.h` in the native test target and plant faults separately in the mapping, generation, streak and replay.

- Accept caller-supplied Gregorian civil dates in years 1 through 9999. Reject invalid dates, future requests and exhausted generation without changing output. Use the ordinal starting at 1 on Monday 0001-01-01 as the unsigned §3 seed. Monday through Sunday use Easy, Medium, Medium, Hard, Expert, Master and Hard per design/SPEC.md. Require repeated host and Windows vectors and independently count and replay every day from 2024-01-01 through 2033-12-31, including century boundary tests separately.
- Only a solved matching game opened for today and finished on that local date earns credit. Empty becomes one, next day increments, including 29 February, and any forward gap restarts at one. Same date, earlier date, after midnight, unsolved, restored duplicate and historical replay leave the count and last credited date unchanged. A changed clock or zone uses the caller's new civil date under the same rules. Show zero after a missed day until the next credit.
- §8 and §22 persist selected date, opening date (which determines eligibility), last credited ordinal and count. Test restored state here and actual files there. §17 owns older-date selection from the day's action and §18 owns validation, cancellation, recovery and loading without credit.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Build order:**

1. Write `engine/daily.c`. Done when: ten years of days are made.
2. Count the streak. Done when: the table passes.

- [x] Make the puzzle from its date in `engine/daily.c`, Easy on Monday to Master on Saturday and Hard on Sunday. Done when: 3,653 days each have one solution and their level. Cheaper substitute: one level.
- [x] Keep the streak of days in a row. Done when: a missed day, a changed clock, a new time zone and 29 February pass. Cheaper substitute: counting puzzles.
- [x] Let an older day be played without changing the streak. Done when: the table passes. Cheaper substitute: today only.
- [x] Commit: `engine: puzzle of the day`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §4 | 1dd62646637ff89fc9c46a7ccab5e5c6a67e6cde
> **Review:** `docs/reviews/d01-t01-s4.json`

## 5. Entering one's own puzzle
> **Started:** 2026-12-17T05:54:48Z

A puzzle from a newspaper, checked before it is played.

**Corrected 2026-12-17:** The plan left uncertain results, paste fixtures and integration unspecified. Expose `engine/own.h` to §19, link `engine/own.c` in the shared CMake engine and run checks in the native test executable.

- Validate the 81 bytes without mutation. Forward every §1 clash index for live entry. Test overlapping and disjoint duplicates in all units, correction and a contradiction with no clash. Use the exact Start messages in design/SPEC.md and design/sudoku.html. Empty has multiple solutions. Reject invalid data and exhausted search before or after one answer separately.
- Publish a playable solution and difficulty only for SOLVE_UNIQUE followed by successful §3 grading. Refuse already complete, unsupported logic, invalid grading and exhausted grading distinctly while preserving input. Compare 200 distinct puzzles per level and plant runtime faults in each behaviour.
- Parse at most 4096 ASCII bytes with explicit length. Count exactly 81 digits or dots. Zero and dot are empty. Ignore only space, tab, CR and LF. Reject short, extra, oversized or invalid text including embedded null with specific reasons, preserving output. Require at least 20 exact table cases across compact, separated, mixed, blank, line-ending, boundary and refusal forms.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Build order:**

1. Write `engine/own.c`. Done when: each answer is right.
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [x] Check a typed grid in `engine/own.c`. Done when: none, one and many solutions, two alike and an empty grid each get the contract's answer. Cheaper substitute: accepting all.
- [x] Read a grid from pasted text of 81 signs, with dots, zeros, spaces or lines. Done when: the table of 20 forms passes and other text is refused with a reason. Cheaper substitute: typing only.
- [x] Name its level. Done when: it agrees with the generator's for 1,000 puzzles. Cheaper substitute: none.
- [x] Commit: `engine: entering one's own puzzle`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §5 | b3101b5bc51e970b8ed3fe981d426bbbba4f1dca
> **Review:** `docs/reviews/d01-t01-s5.json`

## 6. Moves, notes and colours
> **Started:** 2026-12-17T04:36:49Z

The state of a puzzle in play, with every step reversible.

**Corrected 2026-12-17:** The original tests missed history branches, incomplete notes, feedback and clock transitions. Apply Rules and Messages in `design/SPEC.md` to the following checks in `engine/game.c`.

- Certify the solution with §1. Check every full grid with both settings, keep an incorrect one playable and stop only at the exact answer. Manual Check counts wrong entries and selects the first in row order. Immediate feedback on a locally legal mistake follows the current setting. Mark duplicate entries in all three units, never clues, and clear stale clashes on correction and undo.
- Refuse clue edits and notes on occupied cells with the exact messages. Toggle notes. Clear the target notes and remove the placed digit from peers. Fill replaces annotations with every legal candidate on each empty square. Cycle orange, green, violet and none without changing digits or notes, including a tint over a fixed clue.
- Retain the latest 1,000 edits. Undo and redo each including selection and finished state. Only a new edit discards redo, including a tint or fill. Test empty history, wrap, refusals and branching. Measure exact elapsed milliseconds before the first move, across pause and resume, completion, undo and redo, without rewinding time.
- Compare results, selection, digits, notes, colours and history depths after each of a million mixed actions against an independent model. Exercise each transition separately and require runtime failures for targeted faults.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Build order:**

1. Write `engine/game.c`. Done when: a random script equals a plain model.
2. Undo it all. Done when: the first grid is back.

- [x] Place and erase digits and notes in `engine/game.c`, and clear a placed digit from the notes of its row, column and box. Done when: a million random moves equal a plain model. Cheaper substitute: no clearing.
- [x] Protect the clues. Done when: every way to change one is refused with the contract's words. Cheaper substitute: silence.
- [x] Undo and redo every step with notes, colours and the chosen square. Done when: any 1,000 steps undone and redone give the same states. Cheaper substitute: digits only.
- [x] Fill in all notes as one step. Done when: each note is a digit that its row, column and box allow, and one undo takes them back. Cheaper substitute: 81 steps.
- [x] Colour a square in three colours. Done when: colours are undone, kept and never touch a digit. Cheaper substitute: a picture.
- [x] Check all entries, or each as it is made. Done when: the first wrong one is named and a right grid says so. Cheaper substitute: comparing with one's own solution.
- [x] Count the time, stop it in pause and at the end. Done when: a clock given by the test drives it. Cheaper substitute: the system's clock.
- [x] Commit: `engine: moves, notes and colours`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §6 | 4a309d3ca0e9d9091cedb29e2c5923de49e7be64
> **Review:** `docs/reviews/d01-t01-s6.json`

## 7. Hints in three steps
> **Started:** 2026-12-17T06:25:28Z

Where, why, what. A hint never gives more than was asked.

**Corrected 2026-12-17:** The original checks could pass a solution lookup, repeated elimination or stale action. Link `engine/hint.c` in the shared engine and exercise `engine/hint.h` in the native target. Apply design/SPEC.md Messages as follows.

- Show only location with Why?, then a whole-sentence reason with Show digit, then the placement with Place it or exact eliminations with Remove notes. Disclosure leaves the board alone. Verify text, actions, witnesses and resulting candidates against independent premises for all 14 rules and plant faults in reasons, placements and removals.
- Keep proven exclusions separately from notes. A single reversible edit advances logic even with absent, partial or filled notes. Test consecutive eliminations through placement, undo, redo, selection changes, stale edits and replacement. Revalidate before applying.
- Report first wrong square and count before any hint in both modes, including locally legal mistakes, clashes, multiple errors and a full wrong board. Test correction. Bound all work and distinguish paused, solved, malformed, contradictory, stalled and exhausted requests without publishing actionable steps or changing the game.
- First location disclosure counts as hint use even without placement and survives undo and restart. Wrong-entry feedback and Fill do not count. §§8 and 22 own immediate saving and reading back usage and logical progress. §16 owns both final actions.

**Phase:** 1
**Needs:** none
**Surface:** no
**Threat model:** the engine runs in a program and in a kernel: no system call, no floating point, no unbounded loop; every input, seed and stored byte is untrusted; one thread per game or calculation.

**Build order:**

1. Write `engine/hint.c`. Done when: a puzzle of each level is finished by hints.
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [x] Give the place, then the reason, then the digit in `engine/hint.c`. Done when: 1,000 puzzles of each level are finished by following hints alone. Cheaper substitute: the digit.
- [x] Write the reason in the words of the contract for each kind of step. Done when: each kind has its sentence and names the right squares. Cheaper substitute: one sentence.
- [x] Explain steps that only remove notes. Done when: the notes to remove are named and one key removes them. Cheaper substitute: passing over them.
- [x] Say first when an entry is wrong. Done when: no hint is ever built on a wrong entry. Cheaper substitute: a hint all the same.
- [x] Commit: `engine: hints`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §7 | f841cc48347d2150cf6cfa2753d911c1a8572722
> **Review:** `docs/reviews/d01-t01-s7.json`

## 8. Statistics and the kept puzzle
> **Started:** 2026-12-17T06:51Z

**Corrected 2026-12-17:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-17T06:51:33Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s8-chain1.md`.

What is counted, and the bytes that keep it.

**Corrected 2026-12-17:** The original checklist omitted failure handling, version compatibility and credit rules. The Outcome now reflects the approved clean start after damage. Use the following contract.

- Count each puzzle session once, including after redo and restart. A fresh puzzle starts uncredited. All origins count by grade. Fill and wrong-entry warnings are hint-free, first disclosure is not. Keep integer milliseconds, floor the average and distinguish no records. Check 500 completions across all levels against an independent model, including duplicates, undo, restored games, older dates, midnight, missed days and streaks through §4.
- Link the shared engine codec in CMake. Bound lengths, validate checksum, fields, puzzle identity, clues, grades, dates, history including undo and redo, selection, logical progress, settings, elapsed time, usage, credit and statistics before publishing. Exercise wrap, branching and subsequent hints. Rebase the clock stopped until play resumes. Refuse every truncated prefix and invalid data even with recomputed checksum. Exercise 100,000 random files. Retain compatible unknown fields byte for byte. Protect incompatible versions from quarantine and replacement. Plant counting, validation and preservation faults separately.
- Use the SDK user's local Sudoku folder and one stable save file from any working directory. SDK D07 T01 §23 is requested in Heliograph 1797490285981216-11292f. Link the adapter in the app and native tests. Serialize read, classification and quarantine or final replacement under its crash-released path guard, with distinct staging names. Re-read inside the guard to protect future versions and merge only unknown fields, never game data. Publish on close. Test two actual processes, overlapping reads and writes and both close orders against exact winning snapshots.
- Distinguish missing, damaged, incompatible and transient failures. Preserve previous bytes and retry on folder, read, access, sharing, allocation, full disk, write, flush or replace errors. Never replace damage until safely moved without overwrite to .damaged or a numbered sibling. Verify repeated starts, collisions and move failure. Test uninterrupted saves, first save and replacement under 200 kills at actual write, flush and rename boundaries, verifying complete bytes and successful subsequent saves. Include real file recovery, forward compatibility, restored gameplay and planted replacement and recovery faults in SDK tests. §22 owns visible notifications.

**Corrected 2026-12-17:** The re-plan review distinguished process restart from confirmed Start again. Confirming starts a new uncredited session with no hint use. Cancel leaves both flags unchanged. Restarting the application preserves both. Include these cases in the model.

- Adopt a green SDK with D07 T01 §23 in its own pin commit before building the file adapter, verifying the pinned storage probe and SDK build. The engine codec is independent.
- Require immediate save on changes including first disclosure without a move, and a final save on close. An unresolved initial read blocks publication until the original game, settings and statistics have been recovered. Inspect a bounded header first, protecting oversized future versions even across retry and close.
- Inject each directory, access, sharing, allocation, read, disk, write, flush, replacement and quarantine failure separately. Verify exact old bytes, returned error, retained unsaved data and retry. Return a distinct successful quarantine outcome once for §22, distinct from a failed move and later clean starts. The Windows test wrapper must run the real file tests including two processes and interruption, with no missing or skipped cases accepted for completion.

**Resumed 2026-12-18:** SDK D07 T01 §23 shipped in 702bdfc, stamped at a0b42bb. The green implementation was adopted in eced34b for Heliograph 1797580671510660-9b60db.

**Resumed 2026-12-18:** Adopted SDK file observers and disk-full injection at 8f2a47d in c684e60 and cancellable close at 102c395 in 34ee779. Heliograph 1797620275731105-bbc35b and 1797623833701155-19eab6 fulfill requests 1797587050617943-ab4851 and 1797587050631349-a99068. The window now vetoes a failed close. The Windows fixture exercises four publication stages and partial disk exhaustion.

**Phase:** 1
**Needs:** storage, recovery
**Surface:** no
**Threat model:** Untrusted files can be missing, truncated, corrupt, oversized, locked, read-only, inaccessible or from a newer version. Allocation, directory creation, reading, writing, flush, replacement and quarantine can fail, including full disk. Two processes can race and either can die at any point during a save. The portable engine uses bounded storage, no system calls and no floating point.

**Build order:**

1. Write `engine/store.c`. Done when: every broken file is survived.
2. Write `src/store_file.c`. Done when: a kill leaves the old or the new file.

- [x] Count solved puzzles, those without a hint, best and average time for each level, and the streak of days. Done when: a script of 500 puzzles gives the numbers of a plain model. Cheaper substitute: a total.
- [x] Write the format with a version and a checksum in `engine/store.c`. Done when: puzzle, entries, notes, colours, steps, clock, settings, daily dates, last credited day, count, hint usage, logical progress and statistics read back equal. Cheaper substitute: plain text with no check.
- [x] Read any bytes in `engine/store.c`. Done when: each cut-off prefix and 100,000 random files give a clean start or the data and never a crash. Cheaper substitute: trusting the file.
- [x] Keep what a newer version wrote and this one does not know. Done when: an unknown field is still there after a save. Cheaper substitute: dropping it.
- [x] Replace the file in one step in `src/store_file.c`. Done when: killing the program at 200 random moments leaves the old or the new file. Cheaper substitute: writing in place.
- [x] Set a damaged file aside as `.damaged` and say so once. Done when: the program starts clean and the old bytes are kept. Cheaper substitute: deleting it.
- [x] Let two copies of the program share the file. Done when: the last one closed wins whole, and no mixture is ever read. Cheaper substitute: a lock that stops the second.
- [x] Commit: `engine: statistics and the kept puzzle`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-18 | §8 | 7073c27cc256a34619ab212ab9b791a013790e5f
> **Review:** `docs/reviews/d01-t01-s8.json`

## 9. Native frames and layouts against the design
> **Started:** 2026-12-17T02:33Z

**Corrected 2026-12-17:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-17T02:31:54Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s9-chain1.md`.

The design is in `design/`. This is the tool that will judge the built program. The program's own side, the start that shows one state, comes with its window.

**Phase:** 0
**Needs:** none
**Surface:** no
**Threat model:** Python 3 in WSL drives our own Windows program. Concurrent checks use private fresh scratch directories per invocation, never reuse captures or follow output links or special files. Expect launch failures, crashes, locked files, partial writes, full disks, hanging children and different Chromium versions.

**Corrected 2026-12-17:** The plan review found that a combined fixture could hide theme drift and a crop could hide a size error. Use the following capture and refusal tests in `tests/test_check_native.py` under the Acceptance rules of `design/SPEC.md`.

- Resolve `--program` or Sudoku.exe on PATH, convert output paths for Windows and pass canonical state slugs. Check the exact calls for a multiword subset and all 28 captures by default. Reject unknown states before launch.
- Each invocation writes only `<state>-<theme>.png` and `layout.json` keyed by state with scalar ink and fill. Require identical size and ordered items except for these colours, paired dark then light. Test drift in either theme and each colour field.
- Reject incorrect full frame and layout sizes before either crop. Test both switches with changes inside and outside the selected pixels and elements, plus absent and ambiguous names.
- Fail nonzero naming state and theme on launch, exit, scratch or read errors. Test success followed by missing, corrupt or partial output and valid output followed by a failing exit. Retry in new scratch. Remove temporary captures on exit.
- On Windows exercise a hanging fixture with a child and record both PIDs. Verify both gone after timeout and bounded cleanup. Use a short deadline in tests and 30 seconds normally.
- For a rejected image verify a readable difference PNG in scratch with the changed pixel marked. Report missing or unreadable inputs and failed difference writes explicitly.
- **Corrected 2026-12-17:** Check the absolute box before cropping a shifted subtree. Test PNG truncation after pixel data, concurrent isolated outputs, links and FIFOs for both files, a crashed Windows parent with surviving child, launch and allocation errors, locked reads, full disks and failed difference writes. Require bounded cleanup and named errors.

**Build order:**

1. Write `tools/check_native.py`. Done when: it refuses a wrong frame.
2. Run the design's own check. Done when: every state matches.

- [x] Run `python3 design/check_design.py` and `--symbols` from a clean checkout. Done when: all 28 frames and their layouts match and every symbol is the SDK's. Cheaper substitute: one screenshot.
- [x] Write `tools/check_native.py <state...>`, which runs the program once for each state and theme with `--design-state <state> --theme <theme> --out <folder>`, joins what it wrote and calls `design/check_design.py --candidate`, with `--below-title` and `--within` passed on. Done when: a stand-in program that copies the design's own frames and layout passes. Cheaper substitute: comparing with its own last frame.
- [x] Stop a run that hangs, with its children, after 30 seconds. Done when: a stand-in that sleeps is reported by state and leaves no process. Cheaper substitute: waiting.
- [x] Refuse what is missing or wrong. Done when: a missing state, a wrong size, an element moved by a pixel, an erased text and a colour three steps off each fail by name in `tests/test_check_native.py`. Cheaper substitute: a score.
- [x] Write the difference picture of a failed state to the scratch folder. Done when: its path is in the output. Cheaper substitute: a plain no.
- [x] Commit: `tools: native frames and layouts against the design`

**Test checkpoint:** `python3 design/check_design.py` prints that all frames and layouts match, and `python3 -m unittest tests.test_check_native` passes.

> **Verified:** 2026-12-17 | §9 | 6e5083f447ca51576327c00f15d2832fa5afed30
> **Review:** `docs/reviews/d01-t01-s9.json`

## 10. Selenium UI and the colours of the contract
> **Started:** 2026-12-17T03:18:23Z

One typeface and one table of colours, so that no page brings its own.

**Corrected 2026-12-17:** The plan review identified incomplete measurement and appearance tests and a dependency on the later window. Exercise the production modules in a Windows test program linked by `CMakeLists.txt` alongside Sudoku, using SDK appearance snapshots. The window delivers live snapshots in §11, playing preserves the game in §15 and settings restore the override in §21. Test missing faces, wrong palette entries, incorrect composition and ignored changes independently.

Measure the approved page in Chromium for every character and size, including Light, and verify actual embedded glyphs, line heights and tabular digits. Check all colour roles, alphas, stops and named SDK resources independently. Contrast overrides explicit choice, which overrides system theme. Refresh system accent slots without changing fixed colours. Check transitions into and out of contrast on the next draw. Active Mica uses 80 percent over a known background, active opaque or refused backdrop uses the complete gradient, and inactive uses the solid base. Compare the whole gradient.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Colours" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** read every word and number at a glance.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Embed the faces. Done when: each weight measures as in the design.
2. Write the colour table. Done when: no other file names a colour.

- [x] Embed Selenium UI Light, Regular, Semibold and Bold from Impossible Fonts with its licence in `assets/fonts/`. Done when: the advance of every character in `design/layout.json` is within a quarter pixel of the page's. Cheaper substitute: a system font.
- [x] Write the colours and gradients of `design/SPEC.md` "Colours" for dark, light and contrast in `src/colours.c`. Done when: a test finds no colour value in any other file of `src/`. Cheaper substitute: a colour where it is used.
- [x] Draw the window's surface over Mica, opaque when transparency is off and solid when inactive, in `src/surface.c`. Done when: both forms equal the contract's fill at 20 points. Cheaper substitute: a flat grey.
- [x] Apply the system's theme, contrast and accent snapshots while running in `src/colours.c`. Done when: each change is in the next frame and nothing typed or played is lost. Cheaper substitute: a restart.
- [x] Commit: `window: typeface, colours and surface`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-17 | §10 | 409fdd66f1e8ca0b7fed38278d05dffa0e65fc00
> **Review:** `docs/reviews/d01-t01-s10.json`

## 11. Window, first row and foot
> **Started:** 2026-12-17T07:12Z

**Corrected 2026-12-17:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-17T07:12:11Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s11-chain1.md`.

The frame of every state.

**Corrected 2026-12-17:** The initial plan omitted startup, command dispatch, a footer mode, capture failures and proof of live rendering. Apply these checks from design/SPEC.md and design/sudoku.html lines 247 to 261.

- Wire src/main.c, src/window.c and CMake to a normal interactive SDK window. Verify launch, repaints, close and nonzero failures on startup or drawing errors. Exercise theme, contrast, activation, transparency, refused backdrop and DPI changes on the next paint. Adopt a green SDK with D07 T01 §22 (Heliograph 1797491544057994-3129c9) for activation. Test fixed capture separately.
- Compare the row, reserved grid, tools, digits, message and footer before, during and after messages at heights 656 and 752. Keep the grid still. Bind the heading to all grades, Puzzle of the day and Your puzzle. Show elapsed minutes and seconds with fixed digit advances, including rollover, stopped time, idle updates and visibility (§15 clock, §21 setting).
- Verify focus both ways in Difficulty, Pause, New puzzle, More order. Show focus for keyboard only. Check hover, press, cancellation, release outside, disable and re-enable. Skip disabled Pause when solved or entering. Deliver commands once for keyboard, mouse, pen and touch. §§17 to 19 own their actions.
- Show Solved, Your own puzzle, locked digit, Writing notes or selected row and column in that order of precedence. Count occupied cells for progress out of 81 and own-puzzle count, empty cells for remaining. Test entry, erase, notes, lock, undo, redo, completion and a wrong full grid.
- Build a separate capture target for Playing. Reject invalid, duplicate, incomplete or unknown switches, themes or states and any capture options in the release target without writing. Use a fresh caller-owned output directory as in tools/check_native.py. Refuse collisions, locked or inaccessible targets, short writes and full disks with nonzero status and no stale success. Verify repeated output in both themes at 100 and 150 percent desktop scale.
- Run tools/check_native.py playing --program with --within separately for each implemented control, timer and footer component in both themes. Check actual SDK icon identities, sizes and ink. Plant separate text, box, colour, missing ink, symbol substitution and progress faults. §§12 to 22 own the remaining surfaces and states.

**Corrected 2026-12-17:** Verify tools/sdk_ready.py --pinned toolbar after adoption for activation and tooltips (SDK D05 T01 §14, Heliograph 1797491695889748-3851db). Test hover labels Difficulty, Pause (P) and More and their dismissal. Check Enter and Space for each enabled focus target, repeats, focus loss mid-press and mixed contacts. Cancel without firing. Default tools/check_native.py to Sudoku-capture.exe and separately test Sudoku.exe refusal.

**Requested-by:** impossible/apps 1797672328605141-9589df

**Resumed 2026-12-19:** SDK build 50495773832 passed all seven jobs at ced4706. Sudoku adopted that stamped successor of 8f96dfb in 8b29610 for request 1797692402915589-6a5020. The pinned toolbar probe and 79 tests passed. Use the SDK DefaultToolTipStyle and ToolTipService for Difficulty, Pause (P) and More. Activation and authored symbol grids came through requests 1797546137037691-c2484b and 1797555081253444-318632. The earlier 144 DPI desktop produced identical repeat captures at 96 DPI.

**Phase:** 2
**Needs:** display-session, toolbar
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Layout" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** see at once how the puzzle stands.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files. Capture arguments may be malformed. Output may be inaccessible, locked, occupied or full and writes may be partial.

**Build order:**

1. Deliver live appearance changes to the §10 renderer and write `src/window.c`. Done when: the row and foot of Playing are right.
2. Walk it by keyboard. Done when: the order of focus is the contract's.

- [x] Lay out the window by `design/SPEC.md` "Layout" in `src/window.c`. Done when: the size equals `design/layout.json` with and without a message. Cheaper substitute: a fixed window.
- [x] Draw level, time, pause, New puzzle and More in the first row. Done when: each digit keeps its place and every level's name fits. Cheaper substitute: moving digits.
- [x] Draw place, progress and squares to go in the foot. Done when: each of the contract's five texts appears when it should. Cheaper substitute: one text.
- [x] Start in one state with `--design-state` and `--theme`, with the clock stopped, no motion, transparency off, 96 DPI and grey text smoothing verified in capture mode, and leave its per-theme frame and element list as §9 specifies in `--out`. Done when: a release build refuses it, two runs give the same bytes, and name, box, text, type, radius, ink and fill come from the live element tree in the notation of `design/layout.json`. Cheaper substitute: a list written by hand.
- [x] Draw that window at 96 DPI whatever the scale of the desktop, with its client area from y = 32 until the title bar is hosted. Done when: a desktop at 150 percent gives the same frames. Cheaper substitute: refusing to run.
- [x] Draw symbols with the SDK's icon control from the pinned SDK. Done when: `python3 design/check_design.py --symbols --pinned` passes. Cheaper substitute: copied outlines.
- [x] Raise the program from tier 0 to tier 1 in `app.json` and `CMakeLists.txt` with the first window call. Done when: the build's measured tier equals the declared one (the SDK refuses more than is used). Cheaper substitute: the highest tier.
- [x] Commit: `window: first row and foot`

**Test checkpoint:** Require all listed native component comparisons and negative tests against committed executables, with omissions failing. Also require `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-20 | §11 | 5372dc43d06b431d2cb2c4291b2e4f81c443d88a
> **Review:** `docs/reviews/d01-t01-s11.json`

## 12. Windows 11 title bar
> **Started:** 2026-12-21T09:24Z

**Corrected 2026-12-21:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-21T09:21Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s12-chain1.md`.

The SDK's title bar, with the program's icon and name, and nothing drawn in its place.

**Requested-by:** impossible/apps 1797846268522489-9c8497

**Adopted 2026-12-21:** Sudoku 5e4182e pins SDK 87808d7 for request 1797856106540580-0a00b2. It contains the D05 T01 §27 stamp 2e4c619 and passed all seven jobs of Build 50787369211. The pinned caption probe returned ready and the Sudoku build passed 83 tests including 23 Windows checks. CI 50804156268 passed. This supersedes the initial 99e09c4 pin in 5d2d16d for 1797842865000258-619085.

**Corrected 2026-12-21:** Host the pinned TitleBar in src/window.c with the embedded identity/icon-64.png through its compact icon API and set the host window icon. Use the native caption metrics and device pixel hit test from src/main.c. Preserve the 450 by 656 DIP starting client, 32 DIP title and first row position. Recompute on DPI, size, theme and activation changes. Check active and inactive icon opacity, title, drag clearance and contrast.

**Corrected 2026-12-21:** Verify Playing, All notes and Colours and lock in both themes using tests/capture.c through the production renderer with full layouts and no title exclusion. Keep the system buttons native. Verify the live host boundaries, drag, system menu, snap, minimise, maximise, restore, close and save veto in tests/storage/transactions.py and tests/live_window.c. Use the private desktop for local windows. Any walk needing an interactive shell must use an isolated hosted Windows session. Exercise hit tests across 96 to 288 DPI, cancellation and setup failures. Never report synthetic routing as a physical walk. No change to the approved design or saved data format.

**Corrected 2026-12-21:** The six first plan findings require native close and Alt+F4 veto on publication failure, verification of pending and previous bytes through retry and reopening, consistent full-client coordinates for live and captured content, and explicit shell outcomes. Exercise both closes with dirty moves during write, disk-full and replacement failures. Test the actual first-row controls, tooltip and locked grid taps at changed DPI. Remove --below-title in tests/test_window.py once full captions are available and reject displaced or absent captions. Verify icon, title, client and button hit boundaries, single and double click, right-click, pen and touch routing, Alt+Space navigation and dismissal, cancellation without movement, and double-click maximise and restore. Require a native hosted walk for shell outcomes. Fail closed or repair after caption, metric, icon or sizing refusal. Check the host icon separately and verify tertiary title, half-strength image, plain background and reactivation with transparency on and off. SDK request 1797844932837603-ad2238 covers the unsupported compact image slot. A left header would force 48 DIP at this pin.

**Corrected 2026-12-21:** A runtime paint, caption or scheduling failure must respect the save veto. Prove a dirty move survives failed publication during a display failure and is read back after retry. Before completion require the actual compact Brand image capability in tools/sdk_needs.json alongside the title bar stamp and verify it at the green pin. Record both Windows and WSL checks on the committed work.

**Phase:** 2
**Needs:** display-session, caption

**Parked 2026-12-21:** SDK response 1797878260750140-bcc4d0 to 1797844932837603-ad2238 identifies the compact picture API in db31808. The caption probe now requires icon_picture as well as the stamp. The menu pin 8fd6187 (Sudoku 86f7588) lacks it. Keep third-party until an SDK build containing the API passes. Adopt that green commit and verify the pinned probe. Supply a borrowed premultiplied im_picture, IM_ICON_NONE and a 2 DIP left inset for the compact Brand icon. Route IM_TITLE_ICON to IM_CAPTION_ICON. Native host icon, minimise, maximise, restore, save veto and display failure checks pass. The six full frames still fail on missing chrome. Resume with the production SDK caption and full-client input, full layouts and host walk before the one design check and review round. Both plan reviews and advisory are complete.

**Resumed 2026-12-22:** SDK 9cd7ce7 (Sudoku 1ab5d81) carries the compact picture API and its Build is green, so `third-party` is met and removed. Both pinned probes, caption and menus, return ready.
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Window" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** know the window, move it and close it.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files, the disk is full, writes or replacements fail, and startup or display changes can fail. Python tests own isolated temporary roots and bounded child trees on the SDK private desktop. No user file or shared settings are modified.

**Build order:**

1. Adopt the SDK commit that meets the Need. Done when: the build passes on it.
2. Host the title bar. Done when: the window behaves as any other.

- [x] Build with an SDK that has the Windows 11 title bar, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned caption` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [x] Host the title bar with the icon from `identity/` and the title Sudoku in `src/window.c`. Done when: icon, title and the first row of the page are where `design/layout.json` has them. Cheaper substitute: a painted strip.
- [x] Leave minimise, maximise, restore, close, snap choices, system menu and drag to the host. Done when: the walk over each passes by pointer, touch and keyboard. Cheaper substitute: a button of our own.
- [x] Show the inactive window as the contract does. Done when: an inactive window has the plain surface and the paler title. Cheaper substitute: one look.
- [x] Compare the states that are built with the title bar in them. Done when: `python3 tools/check_native.py` passes for each of them without `--below-title`. Cheaper substitute: the rest of the window.
- [x] Commit: `window: the Windows 11 title bar`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` and the WSL command `python3 tools/check_native.py "Playing" "All notes" "Colours and lock"` both exit 0 after the commit. Verify rejection of a missing and a displaced caption and that new tests fail when their production change is reverted.

> **Verified:** 2026-12-22 | §12 | eb3a9ab999dab534c6a8e7ed43f277a6bb58facf
> **Review:** `docs/reviews/d01-t01-s12.json`

## 13. Grid
> **Started:** 2026-12-19T23:59Z

The grid as approved, in all its states.

**Corrected 2026-12-20:** The checklist omitted precedence, overlays, capture setup and proof of incremental work. Follow design/SPEC.md "Grid" and design/sudoku.html lines 140 to 143, 258 and 271 to 272. Use the live game and its preferences in the window. Recreate the four approved states through the test-only capture program, including notes before the final Playing edit, labels, note weights, tints and message height. Emit geometry and styles from the same grid used for paint. Test the orange hint ring, hover, selected clashes, locked notes, same and peer toggles, own entry, high contrast and clue protection. Show differences by luminance, weight and underline as specified. §15 owns editing input, §16 hint actions, §19 own puzzle entry and §25 adaptive text.

**Corrected 2026-12-20:** Exercise shared half-open cell boundaries, seams, outside points and the 32 DIP client offset across scales from 96 to 288 DPI. Check hit and focus against an independent oracle at a million points. Verify cached incremental output byte for byte against fresh full renders after 1,000 deterministic random scripts, including theme, scale and state changes. Count actual repainted squares, including zero on unchanged frames and only affected squares on local edits. Prove recovery after cache or drawing failure. Require the four native comparisons and the one-pixel rejection in the test suite without changing acceptance limits.

**Corrected 2026-12-20:** The first plan missed five checks. Keep circle, triangle and square corner marks distinct even with identical fills, and remove them on clear (SPEC line 70). Render keyboard-only focus around the selected square, including edge and hint cases, and test pointer takeover, loss and restoration. Feed mouse and pen motion through the live event callback, checking affected cells on enter, move, leave, cancel and focus loss. Toggle Mark clashes off and on with the same duplicate board and check warning ink and underline. Force a grid drawing fault through the actual paint callback, retry once from an empty cache with a full repaint, preserve the game and compare the next incremental edit. If the fresh draw fails, close with nonzero status as in §11.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Grid" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** see what fits where.
**Treatment:** own drawing: the grid is the program's own picture.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Write `src/grid.c`. Done when: the grid states pass.
2. Draw only what changed. Done when: both ways give the same frame.

- [x] Draw clues, entries, notes and the lines between boxes in `src/grid.c`. Done when: the grid of the states Playing and All notes passes in both themes. Cheaper substitute: digits only.
- [x] Draw the chosen square, its row, column and box, the same digit and its notes. Done when: each can be told from the others without colour. Cheaper substitute: one shade.
- [x] Draw clashes underlined and colours under the digit. Done when: the grid of the states Clash and Colours and lock passes. Cheaper substitute: a red digit.
- [x] Use one geometry for drawing, hit testing and focus. Done when: a million points agree. Cheaper substitute: two.
- [x] Draw only squares that changed. Done when: 1,000 random scripts equal a full redraw. Cheaper substitute: everything.
- [x] Commit: `window: the grid`

**Test checkpoint:** `python3 tools/check_native.py "Playing" "All notes" "Clash" "Colours and lock" --within "Sudoku grid"` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel.

> **Verified:** 2026-12-20 | §13 | b4d88349a2809a59e363890051a43a0e8f2f7c23
> **Review:** `docs/reviews/d01-t01-s13.json`

## 14. Digit keys and tools
> **Started:** 2026-12-20T02:06Z

Six tools, nine digits, and how many of each are left.

**Corrected 2026-12-20:** The checklist omitted the live command path, gesture boundaries, disabled state rules and verification outside the three captures. Follow design/SPEC.md Keys and design/sudoku.html lines 144 to 145 and 252 to 261. Use the SDK button drawing and the six pinned symbols. Bind Undo, Redo, Erase, Notes, Check and Hint to the game and saved session. §16 owns the message and hint steps. §15 owns ordinary square selection and play shortcuts. Count remaining digits from actual entries after each edit and history change, including excess duplicates. Respect Count digits left, Notes, solved, own entry and pause states. Check all fourteen reference layouts for tool states, and native captures for the three checkpoint states.

**Corrected 2026-12-20:** Test mouse, touch and pen press ownership, drag out and return, leave, cancel, focus loss, disabled keys, scale changes and input interleaving. Use SDK double-click events, the 470 ms hold and Shift with either digit block. Verify deadlines, repeats, release suppression, unlocking, lock replacement, active ring and foot, protected clues and occupied squares, persistence and undo after locked placements. Run the live callback on the private desktop and reject a one-pixel layout displacement. The SDK request 1797732372338422-2e2855 covers local calendar dates for restored daily games and §18. Never infer a local credit date from UTC.

**Corrected 2026-12-20:** The plan review found eight gaps. Exercise production callback releases for all fifteen buttons. Check ordinary placement and replacement, adding and removing notes, erasing either, selection and history through undo and redo, and the effects of Check and Hint. Carry fixed, occupied, automatically marked wrong and full incorrect results to the message consumer. Refusals preserve board and history. Keep disabled digits disabled for lock gestures and placements too. At nine occurrences clear the lock. Undo restores availability without relocking. Prove stationary long press on an idle live window with no clock wakeups, cancellation of its deadline, keyboard traversal, visible focus, activation and cancellation. Compare rendered tool state and command eligibility against all fourteen layout fixtures in an executable test, including covered boards.

**Corrected 2026-12-20:** Test interrupted writes, disk exhaustion, flush and replace faults and concurrent publication using the storage integration suite. Keep the last complete save and retry dirty edits. Credit a completion before publishing it, once across history and restart. If the local date is missing or credit fails, refuse the completing move without losing earlier progress and allow retry. Test the restored daily game and the locked final digit.

**Phase:** 2
**Needs:** display-session, keypad

**Parked 2026-12-20:** Round finding 3 needs physical Shift and keypad identity from Impossible SDK D07 T01 §43 (request 1797796229640266-fb5c6d). Update src/keys.c lock_shortcut to use the new event fields and test translated navigation keys with both Num Lock settings, repeats and dedicated navigation. The plan, design check and round have run. Resume with this fix, gates, done-when checks and completion review.

**Resumed 2026-12-22:** SDK ae350ce6 is adopted in 8755e93 and tells physical Shift and the keypad digit. `src/keys.c` `lock_shortcut` uses both.

**Resumed 2026-12-20:** SDK ce40759 adopted in 5adc6bf for request 1797792411686777-939ac6. Verify restored daily completion through the live callback across midnight, including read failure, retry and single credit after reopening. The one design check is recorded in ef40595.
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Keys" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** enter without looking away from the grid.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Write `src/keys.c`. Done when: both rows pass.
2. Press and leave each. Done when: nothing happens.

- [x] Draw undo, redo, erase, notes, check and hint with their states in `src/keys.c`. Done when: every state of `design/layout.json` has the right ones disabled and on. Cheaper substitute: always enabled.
- [x] Draw each digit with the number left. Done when: the number is right after every move and a finished digit is disabled. Cheaper substitute: no number.
- [x] Lock a digit by a double click, a long press or Shift with the digit and place it square by square. Done when: each way passes, the foot says so, and the same again or Escape ends it. Cheaper substitute: a mode without a sign.
- [x] Act on release and not after leaving. Done when: leaving a pressed key does nothing. Cheaper substitute: acting on press.
- [x] Commit: `window: digit keys and tools`

**Test checkpoint:** `python3 tools/check_native.py "Playing" "All notes" "Colours and lock" --below-title` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel.

> **Verified:** 2026-12-22 | §14 | 40d7fea091c5456c4b60c6c05ce61f2cc457be2b
> **Review:** `docs/reviews/d01-t01-s14.json`

## 15. Playing by pointer, touch and keyboard
> **Started:** 2026-12-22T01:18Z

Verify that a live appearance change preserves the typed and played state (§10).

**Corrected 2026-12-22:** `src/play.c` turns a key into a command and holds no state. `src/window.c` routes keys and presses to it, `src/keys.c` says which commands are open, and `src/main.c` performs each command once, for the key and for its button alike. Two commands are new: the square to choose and the colour of the chosen square. Every edit goes through `save_edit`, so an accepted edit whose save fails stays pending as §12 and §14 prove, while a refused move changes nothing. The selection is view state: it is saved with the next edit and starts no clock.

**Corrected 2026-12-22:** Arrows go round within their row or column and may repeat; every other playing key except undo and redo acts once per press. Alt with a key, and Ctrl with any key but Z and Y, stay with Windows. Shift with a digit stays the lock of §14. While a square or button is held no key plays. A press chooses on release and only on the square it began on, for mouse, touch and pen. With a digit locked the same tap also places it when the square is empty. Clues can be chosen and refuse changes with the message of §16. In pause only P and Escape act, Escape resumes and never pauses. On a solved puzzle the arrows, C, undo and redo still act and nothing else edits. Own entry keeps notes, hint and colour off (§19).

**Corrected 2026-12-22:** The proofs. `tests/play_tests.c`: every key with first press and repeat, every edge of the grid, the three devices, a press that leaves its square, held input, pause and solved. `tests/live_window.c` through the production window callback on the private desktop: notes and entries by both key blocks with each erasing key, C round its four values, unchanged board, history, notes mode and lock through dark, light, contrast, inactive and opaque appearances, and the whole puzzle solved by mouse, touch, pen and keyboard with no time taken by looking and a stopped clock at the end. A removed rule must fail one of them. The walk in the build order is this live test. Real keys and pointers on a hosted runner stay with `tests/native_input.py`, which gains a digit typed into a chosen square.

Every key the help names, and nothing that surprises.

**Corrected 2026-12-22:** After the plan review. Undo after the last number opens the puzzle and its clock again, redo finishes it, and it is credited once. A last number without a local date is refused: board, history and save stay as they were, and the same key finishes it once the date can be read. An accepted edit during a full disk, an interrupted write, a failed replacement or the end of the process keeps the last complete save, through the storage boundary that `tests/storage/transactions.py` proves for every route.

**Corrected 2026-12-22:** A press on a square is dropped by focus loss, a DPI change, minimising, the session lock, cancel, leave and a drag to another square, also when it comes back after a cancel. Another contact neither ends nor moves it. The live test asserts for each shortcut what it changed: selection, board, notes, history, hint, pause and colour, with a protected clue, notes over a number, a digit with none left, a redo branch cut by a new move, and a colour on a clue undone and redone. The words for refusals are §16's. The clock must read more than zero after a first move and time, stand still in pause, go on after it and stand still at the end, and choosing or a refusal must not start it.

**Corrected 2026-12-22:** `src/play.c` joins every target of `CMakeLists.txt` and `tests/storage/CMakeLists.txt` that has `src/keys.c`, `tests/window_tests.c` calls `play_tests`, and the native input workflow must be green on the candidate.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Keyboard, touch and screen reader" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** play without thinking about the controls.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Write `src/play.c`. Done when: a puzzle is solved in each way.
2. Record the walk. Done when: it passes.

- [x] Choose by click, tap and arrows that go round the edges in `src/play.c`. Done when: the walk passes. Cheaper substitute: stopping at the edge.
- [x] Enter with 1 to 9 of both key blocks and erase with Delete, Backspace and 0. Done when: each passes in and out of notes. Cheaper substitute: one block.
- [x] Act on N, H, P, C, Ctrl+Z and Ctrl+Y, and Ctrl+Shift+Z. Done when: each equals its button. Cheaper substitute: some.
- [x] Start the clock with the first move. Done when: looking at a new puzzle takes no time. Cheaper substitute: at once.
- [x] Solve a whole puzzle in each way. Done when: pointer, touch and keyboard each fill the grid and stop the clock. Cheaper substitute: one way.
- [x] Commit: `window: playing`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit, the native input workflow is green on it, and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-22 | §15 | 20cf27efa3a416251d34e94c5f4b1b93535fe722
> **Review:** `docs/reviews/d01-t01-s15.json`

## 16. Messages: hint, check and result
> **Started:** 2026-12-22T17:35Z

**Corrected 2026-12-22:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-22T01:23Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s16-chain1.md`.

One place under the keys says what matters now.

**Corrected 2026-12-22:** `src/message.c` owns the words shown, their lines and the buttons under them. `src/main.c` gives it the engine's answer after each command, and `src/window.c` lays it out between the digits and the foot. One message stands at a time: the next one replaces it. Choosing a square, undo, redo, an edit, a colour and Close take it away; notes on or off, the lock, pause, focus and appearance leave it. The words are those of design/SPEC.md "Messages", which this section completes for a new best time, a hint without a step and a day's last number without a date.

**Corrected 2026-12-22:** Hint goes through `save_hint`, `hint_next` and `save_apply_hint`: where, why, the digit or the notes, then the change, with one history step that undo and redo take back and bring again. It turns notes off when it places a number. A wrong entry is said first and chosen. A hint that no longer fits the board starts again at where. A step whose save fails stays pending as every edit does. Check, a full grid with errors and a wrong number under "Check as I go" say what they found and choose the first wrong square. Refusals of a clue and of notes over a number have their sentence. The end says the time and the best time of the level from the statistics that were just credited, also after a restart with a finished puzzle. A puzzle of one's own has no best time.

**Corrected 2026-12-22:** Text wraps at words inside the card, up to the longest reason the engine writes (HINT_TEXT). Each line adds 20 to the card and to the window; the grid, tools and digits keep their place to the pixel. The window follows only while it has the page's own height, so a maximised, snapped or resized window keeps its size. When the screen has no room the window stays as it is. Buttons are reached by Tab after the digits and by Enter or Space, by mouse, touch and pen, keep the focus from step to step, and give it back to the grid when they go.

**Corrected 2026-12-22:** Statistics and New puzzle under the result send the same commands as their menu entry and button; what they open is built in §20 and §18, and a test here receives each command. Proofs: `tests/message_tests.c` for the words with none, one and several errors, best, equal, slower and own puzzle, wrapping at every width of line, a word longer than a line, and which command shows which button; `tests/live_window.c` for the three steps by pointer and keyboard with exact board, notes, history, undo and redo, a failed save, a stale hint, and the client height before and after with the same grid pixels; `tools/check_native.py` for Hint, Clash and Solved in both themes with the whole title bar.

**Corrected 2026-12-22:** After the plan review. The result makes no claim that the save cannot prove: a time equal to the best on record, first, better, tied or reopened, says "That is your best Easy time.", and a slower one names the best. After undo the clock goes on, so finishing or redoing again shows the clock's new time against the same record, credits nothing twice, and a restart shows the same sentence. After a reset of the statistics (§20) only the time stands.

**Corrected 2026-12-22:** `save_apply_hint` answers a refused last number with `HINT_REFUSED`, apart from an invalid hint and from an accepted step whose save fails. The hint then stands at Place it, the sentence about the date is shown, and the same button finishes the puzzle once the date is there. Tests cover it by hand and by hint, with board, history and credit unchanged by the refusal.

**Corrected 2026-12-22:** What each answer of the engine shows: where, why, digit and notes their text with its button; a wrong entry the words of Check, the first wrong square chosen and no hint used; a stalled or exhausted search "No next step was found."; an invalid hint or a board that contradicts itself "This hint could not be shown."; solved and paused nothing. All but the first kind have Close alone and no ring. The live test goes through them, Close at every step, automatic checking on and off, a clue, notes over a number and a full wrong grid, each with the exact sentence and the chosen square. Every command that keeps or takes away a message is asserted, as are Tab order, Enter and Space, the focus from step to step and back to the grid, and one activation per press for touch and pen.

**Corrected 2026-12-22:** The client grows by exactly 96 for one line and 20 for each further line, and returns, in the live window; a hand-sized and a maximised window keep their size. Nothing in the card lies outside it. Scrolling what the screen has no room for is §24's, and the height of a line under larger Windows text is §25's, which reads it from one place in `src/message.c`. `tests/capture.c` accepts Hint and Solved and builds them from the engine's own answers. `src/message.c` joins every target that has `src/play.c`, `tests/window_tests.c` calls `message_tests`, and the checker's planted one-pixel shift must fail each state.

**Corrected 2026-12-22:** After the second plan review. Check, Hint and a full grid choose the first wrong square; "Check as I go" speaks of the number that was just entered and leaves its square chosen, also when an earlier one is wrong. Place it turns notes off only once the number stands: a refused, stale or unfinished step leaves them on. The copy that a last move is tried on belongs to the open save, so that memory cannot run out between the move and its credit, and "no date" is said for no other reason. Whether a level has a record is read from its count of solved puzzles, never from a best time of zero. A window that was sized by hand or snapped while a message stood follows messages again once it is back at the page's own size.

**Corrected 2026-12-22:** Proofs of that. `tests/live_window.c` finishes the day's puzzle by hand and by a hint, takes the last move back, lets the clock go on by more than a minute, does it again and opens the save again, and reads both sentences each time with one credit; it reads a record of zero and none; it checks two wrong numbers with automatic checking on; and it holds notes on through a refusal and a stale hint. `tests/storage/transactions.py` gives the window half of each screen at each scale, brings a message and takes it away with the same bounds, and restores it, and does the same with a window sized by hand while a message stood.

**Corrected 2026-12-22:** After the first review. The buttons under the result become the command of the button in the row and of the menu's entry before anything receives them. A credit that is refused for another reason than the date says "This result could not be saved.", which design/SPEC.md "Messages" names. A message that found no room is tried again once the window was moved or the screens changed. When a message goes, the keyboard's ring returns to the grid. The card has the contract's outline, and a held orange button the letters of every held button. `tests/live_window.c` compares the drawn grid with and without a message, all but its round corners, through which the background shows. **Corrected 2026-12-22:** After the completion review. `tests/live_window.c` asks for a hint with mouse, touch, pen and keyboard on a board where the reasoning ends, on one whose notes exclude the answer and on one that lost a clue, checks that the engine answers stalled, invalid and contradictory, and reads the sentence, Close alone, no ring, the same chosen square and no hint counted. The program gives every search the whole budget; the live test gives it none on a board that needs a chain, so that the engine answers exhausted, and reads the same through the same command.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Messages" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** get help without losing the thread.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files; the disk fills or the process ends during a save; Windows text is larger.

**Build order:**

1. Write `src/message.c`. Done when: the states pass.
2. Go through a hint. Done when: the three steps are read back.

- [x] Show where, why and the digit one by one in `src/message.c`. Done when: the state Hint passes and pointer and keyboard activate Place it and Remove notes with exact changes, undo and redo. Cheaper substitute: the digit.
- [x] Show what Check found. Done when: none, one and several wrong entries each have the contract's words. Cheaper substitute: a red grid.
- [x] Show time and best time at the end, with Statistics and New puzzle. Done when: the state Solved passes and a better time is told as such. Cheaper substitute: a dialog over the grid.
- [x] Grow the window for a message and keep the grid where it is. Done when: no square moves by a pixel. Cheaper substitute: covering the keys.
- [x] Commit: `window: messages`

**Test checkpoint:** `python3 tools/check_native.py "Hint" "Clash" "Solved"` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel. `python3 ../SDK/tools/prove.py .` exits 0 after the commit, and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-22 | §16 | 8e4408bcb50ca5ef060fa2a2e23fae61018a80d0
> **Review:** `docs/reviews/d01-t01-s16.json`

## 17. Level and More menus

> **Started:** 2026-12-22T17:35Z

**Corrected 2026-12-22:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-22T02:42Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s17-chain1.md`.

Two menus hold all that is not the puzzle itself.

**Corrected 2026-12-22:** `src/menus.c` owns both menus: their entries, where they stand, and the command each sends. The SDK's `im_menu` presenter owns hover, press, arrows, Home, End, first letters, touch panning and scrolling. Its rows are the caller's, so the menu takes the rectangles of the contract (rows of 32 with 2 between them, the line between groups, the hints at the right, 4 from the edge of the window) when it is opened by mouse, pen or keyboard, and rows of the SDK's touch minimum of 40 when opened by touch. The menu is drawn here with the contract's own fill, shadow and symbols, which the presenter's drawing cannot take. A menu that does not fit scrolls. No second menu control is written here.

**Corrected 2026-12-22:** Level shows the check mark on the level of this puzzle, and on none for the day's or one's own. Puzzle of the day has today's date as its hint and starts today's puzzle. Its date, and the Right arrow on that entry, open the calendar of design/sudoku.html line 197 in `src/calendar.c`: Monday first, today filled, the chosen day ringed, a month before and after, no day after today and none the engine has no puzzle for. Without a local date the entry is disabled. The contract drew this calendar and did not say where it opens; this section adds that to design/SPEC.md "Menus".

**Corrected 2026-12-22:** Fill in all notes, Colour this square and Start this puzzle again act here, through the saved session and one history step each for the first two. Fill is disabled when the puzzle is solved or no square is empty, Colour while the page is covered, Start again when nothing was entered. Start again asks with the SDK's content dialog: "Start this puzzle again?", "This clears your entries, notes and time.", Start and Cancel; Cancel, Escape and closing the window keep everything, and a failed save leaves the old game. Clues, level, day and settings stay, and the puzzle can be credited again only as `store_restart` allows. The levels, the day with its date, Enter your own, Statistics, How to play and Settings each send a command with their value to one handler, and a test receives each; §18 to §21 build what they open.

**Corrected 2026-12-22:** One menu is open at a time. A press outside closes it and does nothing else; a press on its own button closes it. Escape closes it and gives the focus back to its button, and an entry chosen gives it back to the grid. Alt alone, pressed and let go, puts the focus on the level button and once more takes it away; from there Left and Right go between the two buttons, Down, Enter and Space open. With a menu open, Left and Right go to the other menu, except where the calendar opens and closes. Alt with Space and Alt with F4 stay with Windows. No key plays on the grid while a menu, the calendar or the question is open. Losing the focus, minimising, a change of scale and a lock of the session close menus and calendar; a change of theme or contrast draws them anew. The clock goes on behind a menu and stands still behind the question.

**Corrected 2026-12-22:** Proofs: `tests/menu_tests.c` for the entries and their states in every kind of puzzle, every rectangle against the contract, a small window that scrolls, the days of months with 28 to 31 days, a leap year, the first and the last day that can be chosen; `tests/live_window.c` for every entry by mouse, touch, pen and keyboard with the command and value received, every way to close, Alt, and Start again with Cancel, Start, a failed save and a restart of the program; `tools/check_native.py` for both states in both themes with the whole title bar.

**Corrected 2026-12-22:** After the plan review. Start again is one transaction in `src/store_file.c` (`save_restart`): the restarted session is made and written beside the old one and takes its place in the program only when the file has it. A full disk, an interrupted write, a failed replacement or an ended process leaves the whole old session, in the program and in the file; the question stays with "This could not be saved. Try again." above its buttons, and Start tries again. Restart clears entries, notes, colours, proven exclusions, history, time, hint use, the message, a hint, a locked digit and notes mode, and chooses the first empty square. It keeps clues, answer, origin, level, seed, both dates, settings, statistics and the days in a row. It is offered when the history holds a step, entries, notes or colours stand, or the puzzle is solved: a game undone to its start still has steps to redo.

**Corrected 2026-12-22:** Fill and Colour are proved by what they do: the candidates of each empty square, the colour going round its three and none, one step of history, undo, redo, the saved file read back, the chosen square kept, no step when the notes are already complete, and no hint counted. An open menu does not cover the page. Colour is disabled only while the game is paused, a clue puzzle is being typed in or no square is chosen; `tests/capture.c` draws both menu states over a page that is not covered.

**Corrected 2026-12-22:** The calendar opens on the month of the puzzle's own day, or of today, with that day in focus. Left and Right go by a day, Up and Down by a week, Page Up and Page Down by a month, Home and End to the ends of the week, all kept within the first and last day; Enter and Space choose; Escape or Left at the menu's entry goes back to the entry. Days that cannot be chosen are drawn disabled and take no press. Its two month buttons and each day have a name for a reader ("Tuesday 22 December 2026"). The day is read again when a day is chosen: a day after the new today is refused, midnight moves today's mark at the next drawing, and a lost date closes the calendar and disables the entry. Mouse, touch, pen and keyboard each cross a month and a year in the tests. **Corrected 2026-12-22:** After the first review. The names are made here by `calendar_name`; a reader hears them through the peers of §23, which owns those of the whole program and proves each day and both month buttons with a client. Another page of the calendar ends a press that began on the last one.

**Corrected 2026-12-22:** Opening a menu cancels an outstanding press and lets no held key repeat into the grid. A press outside is taken whole, its release too, also over a digit or a square; a second contact does nothing. Dragging off an entry and letting go chooses nothing. After each way to close, the tests compare the focus, the chosen square, the board and the history. The clock is read behind a menu and behind the question.

**Corrected 2026-12-22:** A menu or question that cannot be opened or drawn ends in the display failure path of §12, tested by a failed allocation at each step. Scrolling runs on the presenter's own tick. A small window with Windows text at 200 percent is scrolled by wheel, touch and keyboard to its last entry, which is then hit where it is drawn; panning chooses nothing; an entry reached by key is always in sight. With larger text the rows grow and nothing is cut. Larger text joins the threat model. **Corrected 2026-12-22:** After the first review. At 225 percent in a window of 320 by 320, words that have no room beside them go on to a second line, a hint stands under its entry, the calendar has lower rows, short names and stays in the window when that shrinks, and the words of the question scroll above its two buttons, which stay in sight. A start that failed scrolls down to what it says.

**Corrected 2026-12-22:** The capture program sets the fixture's date, 17 December 2026, through the same function type the program uses to read the day; `src/main.c` gives it `im_clock_local_date`, and a live test with two other dates finds each on the entry and in the calendar. No date is written in production code.

**Corrected 2026-12-22:** After the second plan review, gaps 1 and 3. The replacement of the file is the moment of a restart. Ended before it, the program finds the whole old session at the next start; ended after it, the whole new one, whatever the memory of the ended program held. `tests/storage/transactions.py` ends the program before the write, before and after the replacement and after the change in memory, and compares the file with each. It compares memory and disk one by one after a failed save, after Cancel and after a retry and a new start: clues, answer, seed, level, dates, settings, unknown fields, statistics and days in a row stay, a move that was not yet saved is still there after Cancel, and the puzzle can be credited again only as `store_restart` allows.

**Corrected 2026-12-22:** After the second plan review, gap 2. A question that throws something away begins with its focus on Cancel, here and in §18, §19 and §21. Tab and Shift+Tab go round its two buttons, and only a key or press that begins on the question answers it: a repeat of a held Enter or Space, the release of the press that opened it and the second press of a double click answer nothing. The accent stays on Start, as the contract draws it.

**Corrected 2026-12-22:** After the second plan review, gap 4. A hint that was asked for counts as begun, so Start again is offered after a hint alone. Cancel keeps that it was used, and a restart clears it.

**Corrected 2026-12-22:** After the second plan review, gap 5. The day is read again at each drawing of an open menu or calendar and before a choice. A new date changes the entry and the last day that can be chosen; a choice made on the old one sends nothing and shows the new one. A clock that was set back moves the focus to the new today and takes the ring from a day after it. Without a date the entry is disabled and the calendar closes, and the entry works again when the date is back. `tests/menu_tests.c` changes the date within one open menu and one open calendar.

**Corrected 2026-12-22:** After the second plan review, gap 6. After closing, the focus is back where it was, as design/SPEC.md "Controls" says, also after an entry is chosen and after Cancel. A menu opened by press or by its button's key gives it back to that button; one reached by Alt gives it to what had it before. After Alt the first Escape closes the menu and stays on the button, the second Escape or Alt leaves. A press outside gives it back the same way. The ring returns only when the keyboard closed the menu or the question.

**Corrected 2026-12-22:** After the second plan review, gap 7. `tests/menu_tests.c` walks both menus with arrows, Home, End, first letters, Enter and Space, over disabled entries too, which send nothing; each choice sends one command. It switches menus with an entry lit, and compares the pixels of rows at rest, under the pointer, pressed, disabled and with the keyboard's ring.

**Phase:** 2
**Needs:** display-session, menus, dialog
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Menus" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** find the rest when it is wanted.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; Windows text from 100 to 225 percent; midnight and a changed clock while the calendar is open; a full disk or an ended process during a save; another program holds the clipboard or the files.

**Build order:**

1. Write `src/menus.c`. Done when: both states pass.
2. Walk them by keyboard. Done when: the walk passes.

- [x] Build with an SDK that has flyouts and menus and the content dialog, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned menus` and `python3 tools/sdk_ready.py --pinned dialog` exit 0 and the build passes. Cheaper substitute: an unpinned copy.
- [x] Open the level menu with the reasoning of each, the day's puzzle and one's own in `src/menus.c`. Done when: the state Difficulty menu passes and pointer and keyboard can select an older date through the day's action. Cheaper substitute: a list of names.
- [x] Open More with all notes, colour, start again, statistics, help and settings. Done when: the state More menu passes and a test receives the name of each entry; what it opens is proved where that is built. Cheaper substitute: buttons in the row.
- [x] Start this puzzle again after a question. Done when: clues stay, all else is cleared and Cancel keeps it. Cheaper substitute: clearing at once.
- [x] Reach and close both by keyboard. Done when: Alt, arrows, Enter and Escape act as in Windows' own menus. Cheaper substitute: pointer only.
- [x] Commit: `window: level and More menus`

**Test checkpoint:** `python3 tools/check_native.py "Difficulty menu" "More menu"` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel. `python3 ../SDK/tools/prove.py .` exits 0 after the commit, and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-22 | §17 | ccf77e73f76a1be90b76c6e34552a342c834a8d7
> **Review:** `docs/reviews/d01-t01-s17.json`

## 18. New puzzle and pause

> **Started:** 2026-12-22T17:35Z

**Corrected 2026-12-22:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-22T03:31Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s18-chain1.md`.

Nothing that was worked for is lost without a question.

**Corrected 2026-12-22:** `src/flow.c` owns what replaces a puzzle and what stops the clock. It receives what §17 sends: a level, a day, New puzzle and the pause. New puzzle asks for the level of this puzzle, or Easy after the day's or one's own; so does New puzzle in the message at the end. Enter your own asks the same question here and is received by one handler; §19 builds what it opens.

**Corrected 2026-12-22:** Making a puzzle takes up to three seconds, so none is made on the window's thread. One thread (`impossible/thread.h`) makes them and lays each result in a slot under a lock, which the window looks at on every frame of the waiting dialog, so no message can be refused or come after the window has gone. It keeps the stock of §3, two for each level, the level played last first, and begins after the first frame. A puzzle asked for while the stock has none of its level goes before the stock. The day's puzzle is always made then. Each request has a number and a result with an old number is dropped, so a cancelled or changed request never replaces anything. Closing the window does not wait for the worker.

**Corrected 2026-12-22:** Every save makes its puzzle anew today, once to read the file and once to write it, which costs from 0.1 to 3 seconds a move above Easy (measured with twelve puzzles of each level). The fix belongs to the store: `engine/store.c` takes the session whose puzzle this program has already proved, and does not make the same puzzle again; every other field is checked as before, and a file with any other puzzle is proved in full. `src/store_file.c` keeps that proof from the read at the start and from the worker, which made the puzzle itself. The credit at the end uses the same proof. Reading the saved puzzle at the start is §22's.

**Corrected 2026-12-22:** Replacing is one transaction, `save_replace` in `src/store_file.c`, as `save_restart` is: the new session is written beside the old one and takes its place only when the file has it. Statistics, the days in a row and settings stay. A refused date, a failed or exhausted making, a failed save and an ended process leave the whole old session, in the program and in the file.

**Corrected 2026-12-22:** The question of the contract, "Start a new puzzle?" with "This replaces your current puzzle and its time.", is asked when an entry, a note, a colour or a step stands and the puzzle is not solved. The clock stands still behind it; Cancel and Escape give everything back. With Start, and at once for an untouched or solved puzzle, the stock's puzzle comes. When none is ready the same dialog says "Making a Hard puzzle…", or "Making the puzzle of the day…", with a moving bar and Cancel, and nothing else can be pressed or typed; when the making or the save fails it says "This puzzle could not be made. Try again." or "This could not be saved. Try again." with Try again and Cancel. The contract drew neither; this section adds both to design/SPEC.md "Dialogs". The new puzzle has its first empty square chosen, no lock, no notes mode, no message and the clock at 00:00.

**Corrected 2026-12-22:** Pause covers the grid: the cells are not drawn, the text says "Your puzzle is hidden." and "Time stopped at 02:38.", and Resume has the focus. Resume, P and Escape go on; the menus, New puzzle, tools, digits, squares and every other key do nothing, while the caption buttons, Alt with F4 and Alt with Space stay with Windows. Going on gives the grid, its square, notes, steps, lock and message back as they were. Minimising the window, a lock of the session and a sleep of the computer pause a running clock and cancel an outstanding press; coming back does not resume by itself. They change nothing while the clock has not started, the puzzle is solved or a question is open, where the clock already stands still.

**Corrected 2026-12-22:** Proofs: `tests/flow_tests.c` for the requests, their numbers and every answer of the worker with a making that the test controls: delayed, exhausted, late, cancelled, changed to another level; `tests/engine_tests.c` for the proof in the store, that a changed clue, seed, level, date or answer is refused with it, and that no puzzle is made again; `tests/storage/transactions.py` for a replacement with each fault and an ended process; `tests/live_window.c` for a new puzzle at each level from a stock within 50 ms from the command to the painted frame, an empty stock, Cancel, the day, an older day that leaves the days in a row, pause by button, P, minimising and lock, ten minutes away with a clock the test moves, and the digits typed behind the cover; `tools/check_native.py` for both states with the whole title bar. No digit in the cover is proved by painting two different puzzles to the same pixels.

**Corrected 2026-12-22:** After the plan review. The question is asked when the history holds a step, also an undone one, when an entry, a note, a colour or a proven exclusion stands, or when a hint was shown, and the puzzle is not solved. A test takes each of these alone through each way to replace: a level, the day, an older day, New puzzle in the row and in the message, and Enter your own. Cancel gives back the board, the steps, the hint use, the lock, notes mode, the message and the clock.

**Corrected 2026-12-22:** Before the new file takes the place of the old one, an ended process leaves the whole old session; after it, the whole new one. A replacement is opened again and compared with what was made: origin, level, seed, both dates, clues, answer, no step, no exclusion, no hint, not credited, and the statistics, days in a row, settings and unknown extensions of before. It is tried with a game whose last move could not be saved, with each fault, with a second try, and with a process ended at each stage of the save.

**Corrected 2026-12-22:** The proof is held in memory only and never replaces a check of the file. A truncated, damaged, oversized, incompatible or foreign file, a second process and a failed read or flush act as §8 says, and unknown fields are kept. Two proofs are held: of this session's puzzle and of the last other one found in the file. A puzzle that another program puts there is proved in full once, and that one save can wait for the making; no move after it does. Tests give a proved puzzle with each other field wrong, and another puzzle under the same proof.

**Corrected 2026-12-22:** The day chosen is held against the local date when it is chosen and again when Start or Try again is pressed; that second date is the day it was opened. A making that ends after midnight keeps it. As §4 has it, only a puzzle opened and solved on its own day counts for the days in a row. A day that is not there yet and a missing date say "Windows gave no date for this puzzle. Try again." and leave the game. Tests cross midnight in the question, in the making and before the last number, and set the clock back.

**Corrected 2026-12-22:** When the thread cannot start or the making is exhausted, the dialog says so and Try again starts anew. Closing during a making saves the old game and ends the program at once; the thread owns no file, no lock of the file and nothing of the window. A test closes the window during a held making and measures the end. Credit for a level's and for the day's last number at Master is tested with the proof, where making is counted and must be none.

**Corrected 2026-12-22:** The scheduler is tested as it runs: it begins after the first frame, fills the level played last first, then the others, two different puzzles each, refills what was taken, tries again with the next seed after a failure, and puts a waiting request before the stock. Two new puzzles one after the other at one level differ, and neither is the one just played.

**Corrected 2026-12-22:** The dialog opens with the focus on Cancel, as every question that throws something away since §17, also while it is made, and on Try again after a failure, which throws nothing away. Tab goes round, Enter and Space press, Escape is Cancel and does nothing twice, and a key or a press that began before a change of the dialog does nothing after it. The clock stands still from the question to the new puzzle or Cancel. Try again repeats what failed: the making, or the save of the puzzle already made. The bar moves while the thread works, and with reduced motion it stands. Its three faces are drawn at 100, 150 and 300 percent, with Windows text at 100 and 225 percent and in a contrast theme, and nothing is cut.

**Corrected 2026-12-22, after the second plan review:** While a puzzle is made the window looks for it at least ten times a second, also with little motion, a hidden clock and nobody at the window. `tests/storage/transactions.py` asks for a puzzle in the real window, sends nothing more, and sees a failure told and then the puzzle come.

**Corrected 2026-12-22, after the second plan review:** Closing while a puzzle is made never waits for the making. It does wait for the old game: with a move that is not on the disk the window stays open, as §8 has it, until a save succeeds, and it closes at once then. Closing without saving is a choice that §22 offers, and nothing here makes it for the player. A test holds the file while a puzzle is made, closes in vain, lets go and closes, and finds the move.

**Corrected 2026-12-22, after the second plan review:** New puzzle in the message at the end exists only when the puzzle is solved, so it never asks. Its test is that a solved puzzle is replaced at once, at its own level, and at Easy after the day's or one's own. Each kind of progress is asked for by the five ways that an unsolved puzzle has: a level, the day, an older day, New puzzle in the row and Enter your own.

**Corrected 2026-12-22, after the second plan review:** A pause hides the message with the grid, since a hint can name the digit and a check the square. The same step of the hint with the same words and buttons is there when the game goes on. A test does it for the three steps of a hint and for a wrong digit.

**Corrected 2026-12-22, after the second plan review:** That a screen reader reads no digit under the cover is proved in §23, which makes what it reads: its item "Hold when a client asks at the wrong moment" refuses a square kept from before the pause. Here the page while it is paused holds no digit, no message and no other button than Resume, and that page is what §23 reads from.

**Corrected 2026-12-22, after the second plan review:** Cancel gives the focus back to the button that opened the question, also while a puzzle is made, and going on after a pause gives it back to what had it, by P, Escape, Enter and Space.

**Corrected 2026-12-22, after the second plan review:** Minimising, a lock of the session and a sleep each pause a running clock, let go of what is pressed and stay paused when one comes back; they do nothing before the clock has started, after the end and behind a question. While paused every other button, digit and square takes nothing by mouse, touch and pen, and neither does a key. `tests/flow_tests.c` walks all of it, and `tests/live_window.c` minimises the real window.

**Corrected 2026-12-22, after the second plan review:** Try again after a failed save writes the puzzle that was made, with the day it was made for and the day it was opened. The local date is not read again there, since that puzzle was opened before midnight. So a day's puzzle that is saved late keeps its proof, and whether it counts for the days in a row is decided by the day on which it is solved, as §4 has it. The date is read again only where a puzzle is still to be made. Tests let midnight pass and set the clock back between the failed save and Try again.

**Corrected 2026-12-22, after the second plan review:** Windows' own text size, from 100 to 225 percent, belongs to the threats of this dialog too, also when it changes while the dialog is open: the words scroll and both answers stay in sight and can be pressed, as §17 built it, and the moving bar scrolls with the words.

**Phase:** 2
**Needs:** display-session, dialog
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Dialogs" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** stop, or start afresh, on purpose.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files; the worker is late, fails or answers after the window is closing; midnight between the choice of a day and its puzzle; a full disk or an ended process during a save; a save file that is missing, truncated, corrupt, oversized, locked, from a newer version or written by another process at the same time.

**Build order:**

1. Write `src/flow.c`. Done when: both states pass and each kind of progress is asked for by each way to replace it.
2. Cancel each. Done when: board, steps, hint, lock, notes mode, message, focus and clock are as before.

- [x] Build with an SDK that has the content dialog, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned dialog` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [x] Load daily puzzles through `src/flow.c`. Done when: keyboard and pointer tests cover date refusal, cancellation, exhausted generation and retry without losing the old game, and playing an older date leaves the streak unchanged. Cheaper substitute: loading only today.
- [x] Prove a puzzle once in `engine/store.c` and `src/store_file.c`. Done when: a move, a hint and the last number at Master are saved without making the puzzle again, and a file with another puzzle is still proved in full. Cheaper substitute: trusting the file.
- [x] Schedule §3 stock during idle in `src/flow.c`. Done when: stocked New paints within 50 ms at every level, empty stock shows progress while generation runs, and forced delay, cancellation, level change or exhaustion preserves the game until successful replacement at the requested level, with retry on failure. Cheaper substitute: timing only the engine.
- [x] Ask before a puzzle with entries is replaced, by level, day, own or New puzzle. Done when: the state New puzzle passes, Cancel restores level, grid and clock, and an untouched puzzle is replaced at once. Cheaper substitute: asking always.
- [x] Hide the grid and stop the clock with the button and P in `src/flow.c`. Done when: the state Paused passes, two puzzles under a pause are the same pixels, and no digit or message is on the page that §23 reads from. Cheaper substitute: a dimmed grid.
- [x] Go on with Resume, P or Escape and take no other input while paused. Done when: the same grid, square, notes and steps are there, the time goes on from where it stopped, and digits typed behind the cover do nothing. Cheaper substitute: a new clock.
- [x] Pause when the window is minimised or the session locks. Done when: the time is the same after ten minutes away. Cheaper substitute: running on.
- [x] Commit: `window: new puzzle and pause`

**Test checkpoint:** `python3 -m unittest tests.test_window tests.test_store tests.test_store_file` exits 0 with `flow-tests` and the live window, and fails when the pause, the wake-up or the replacement is taken out of the program; `python3 tools/check_native.py "New puzzle" "Paused"` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel.

> **Verified:** 2026-12-23 | §18 | 5064d8865c083def878c6e7eff5276d63a7f76a0
> **Review:** `docs/reviews/d01-t01-s18.json`

## 19. One's own puzzle in the window

Type it in, start, and play it like any other.

**Corrected 2026-12-22:** `src/own_view.c` receives `PICK_OWN` from §17 and the answered question from §18 and owns the entry. The numbers go into a game of their own, the draft, which the window shows in place of the saved one. The saved session is not touched while one types: its file, board, steps, clock and proof stay, a closed window or an ended process leaves it as it was, and the typed numbers are then gone. Only Start with a puzzle that §5 accepts replaces it, by `save_replace` with the origin `OWN_PUZZLE`, seed 0, no dates and the level that §5 found.

**Corrected 2026-12-22:** What the contract settles: the grid is empty, the clock stands at 00:00, pause is off, all squares take clues in the ink of clues, the keys have no number left, the foot says "Your own puzzle" and "10 numbers", and Undo, Redo, Notes, Check, Hint, the colours, the lock, filling the notes and starting again are off. Erase is on for a square with a number. The title keeps the name of the puzzle that waits. The words of the place under the keys stand with Cancel and Start, Start as the action. One number is "1 number".

**Corrected 2026-12-22:** A number is given by mouse, touch and pen on a square and a digit, by the number row, by the keypad with Num Lock and by the arrows; Delete, Backspace, 0 and Erase take it away. A number over a number replaces it. Shift with a digit, a double click and a long press lock nothing here. Two alike in a row, column or box are both underlined at once in `warn`, and no longer once one is changed; the setting "Mark clashes" turns that off as it does in play.

**Corrected 2026-12-22:** Ctrl+V reads the clipboard's text through `impossible/clipboard.h` and gives it to `own_parse`. All 22 forms of §5's table fill the grid, the numbers that stood there go, and the first empty square is chosen, or the last square of a full grid. A text that is refused changes nothing and says §5's words for it. A clipboard without text says "There is no text to paste.", and one that another program holds "The clipboard could not be read. Try again.". Both sentences are added to design/SPEC.md "One's own puzzle". A held Ctrl+V pastes once. Outside the entry, and under a menu or a question, Ctrl+V does nothing.

**Corrected 2026-12-22:** Start checks on the window's thread: the slowest of 7333 sparse grids took 32 ms, and §5 bounds the search and the difficulty check. Each of its answers but the good one says its words in the same place and keeps what was typed. The next number, erasing or paste brings back "Type the numbers of your puzzle, then choose Start.". A puzzle that is accepted begins with "It has exactly one solution. Good luck." and Close, the title "Your puzzle", its first empty square chosen, no step, no lock, no notes mode and the clock at 00:00, which starts with the first move. When it cannot be saved the words are "This could not be saved. Try again.", the typed numbers and the old puzzle stay, and Start tries again.

**Corrected 2026-12-22:** Cancel gives back the puzzle that waited: board, notes, colours, steps, exclusions, hint use, chosen square, message with the step of a hint, lock, notes mode, and the clock, which goes on when it ran before and has not counted the time of the entry. It asks nothing. Escape does nothing, so that it cannot lose what was typed. A solved puzzle comes back with its result.

**Corrected 2026-12-22:** A level, the day, an earlier day and New puzzle stay open during the entry. They ask §18's question when the puzzle that waits has begun or a number has been typed; Cancel in it goes back to the typed numbers, and with Start the typed numbers and the puzzle that waits both stay until the new one is in the file: a cancelled, late, exhausted or unsaved making goes back to the typed numbers. Enter your own is off while one enters. Statistics, help and settings change nothing of the entry. Minimising, a lock and a sleep have no clock to stop here. The saved puzzle of one's own comes back at the next start with its title, says no best time when it is solved, counts once under its level as §8 has it, and does not count for the days in a row.

**Corrected 2026-12-22:** After the plan review. The place under the keys stays for the whole entry, with Cancel and Start: choosing a square, by pointer or arrows, leaves its words, and there is no Close. Both buttons are in the order of Tab at every step. Each command that is off is tested with its key, its button and its menu entry, Escape, a lock by each gesture, a held Ctrl+V, a paste in play, under a menu, under a question and under the pause, and the draft and the waiting session are compared after each.

**Corrected 2026-12-22:** The clipboard's text is taken with its length, at most 4097 bytes of it are copied and the SDK's buffer is released on every way. Empty text has fewer than 81 squares. Text that is too large for the SDK is too long, text that is no Unicode has a sign that is refused, no text is said, and every other failure could not be read. The reading itself is tested on the hosted runner with a grid, nothing, a picture, broken Unicode, ten million letters and a clipboard that another process holds; on this computer the same answers are given by the test.

**Corrected 2026-12-22:** After Start a move, the clock from that move, a hint, undo, the refusal to change a clue and the end are tried on the puzzle itself, and so is a Start that saves at the second try. Reading it again after a restart belongs to §22, which has an item for it. A setting changed during the entry (§21) acts on the draft at once and is saved with the waiting session, never with the draft; Cancel and Start keep it. §21 has the test, and here the marking of clashes is turned off and on over a draft. The capture program opens the entry and types its ten numbers by the program's commands, so that a broken entry fails the state.

**Corrected 2026-12-22:** Proofs: `tests/own_view_tests.c` for every way of entry, every answer of §5, a wrong and a held clipboard, each question and Cancel from an untouched, begun, running, hinted, locked and solved puzzle, with the whole session compared; it gives the clipboard's text itself, since the tests share the clipboard of whoever is at the computer. `tests/storage/transactions.py` for the replacement with each fault and an ended process in the entry and in the save. `tests/live_window.c` for typing, Start and Cancel with each device in the real window. `tests/native_input.py` for a real Ctrl+V on the hosted runner, where the clipboard is nobody's. `tools/check_native.py` for the state with the whole title bar.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Messages" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** play the one from the newspaper.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files; the clipboard holds no text, a picture, 10 million letters or text of an untrusted page; a puzzle without, with several or with a very late solution; a full disk or an ended process while a puzzle is typed or saved.

**Build order:**

1. Write `src/own_view.c` and connect it with `src/flow.c`, `src/main.c`, `tests/capture.c`, `CMakeLists.txt` and `tests/test_window.py`. Done when: the state passes through the program's own commands.
2. Enter a wrong one. Done when: it is explained and what was typed is there.

- [x] Enter clues by every way of entry in `src/own_view.c`. Done when: the state Own puzzle passes, mouse, touch, pen, number row and keypad each enter, replace and erase a number, and both of two alike are underlined as the second is typed. Cheaper substitute: entries only.
- [x] Paste a grid with Ctrl+V. Done when: the 22 forms of the engine's table fill the grid, each refused text, a clipboard without text and one that is held say why and change nothing, and a real Ctrl+V passes on the hosted runner. Cheaper substitute: typing only.
- [x] Start only with exactly one solution. Done when: each other answer of §5 and a failed save show their words and keep what was typed and the old puzzle, and an accepted one is read back from the file with its origin, level and clues. Cheaper substitute: starting all.
- [x] Cancel back to the puzzle that was there. Done when: board, steps, square, message, lock, notes mode, file and clock are as they were, from an untouched, a running, a hinted and a solved puzzle. Cheaper substitute: a new one.
- [x] Ask before another puzzle takes the place of typed numbers in `src/flow.c`. Done when: a level, the day, an earlier day and New puzzle ask, Cancel gives the numbers back and Start ends the entry. Cheaper substitute: dropping them.
- [x] Commit: `window: one's own puzzle`

**Test checkpoint:** `python3 tools/check_native.py "Own puzzle"` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel.

> **Verified:** 2026-12-23 | §19 | 28d782223e49886b2260d6f910f051fe751d1952
> **Review:** `docs/reviews/d01-t01-s19.json`

## 20. Statistics and help

Two dialogs to read.

**Corrected 2026-12-22:** Statistics opens from More and from the result of a finished puzzle (`SAY_STATISTICS`, §16), How to play from More. `src/reading.c` makes what they show, `src/question.c` shows it in the SDK's content dialog as it does the questions of §17 and §18, and `src/flow.c` opens and closes them. Close and Escape close them, and the page behind takes nothing meanwhile. Closing gives back the puzzle as it was: board, chosen square, history, message with its hint step or result, lock and notes mode.

**Corrected 2026-12-22:** The clock stands still behind both dialogs, as behind the questions, and goes on when it ran before. The time that passes counts nowhere. In a pause the page is covered, as design/SPEC.md has it, and neither opens. During the entry of one's own puzzle (§19) both open and leave the typed numbers.

**Corrected 2026-12-22:** The numbers are those of the saved session: `Statistics` of each level with `store_average`, the sums of solved and clean over the levels, and `daily_count` with the local date, so a day that was missed shows 0 and a clock that was set back keeps the count. Without a date from Windows the count of the file stands. Times are those of the clock, cut to whole seconds, also over an hour. A level without a solved puzzle says "Not yet"; the counts say 0. The session is read when the dialog opens.

**Corrected 2026-12-22:** Reset… asks "Reset statistics?" with "This clears all times and counts, also the days in a row.", Reset and Cancel, which Enter chooses. Cancel and Escape go back to the numbers. Reset is one transaction in `src/store_file.c` (`save_reset`), as `save_restart` is: the cleared session is written beside the old one and takes its place only when the file has it. A failed save keeps every number, in the program and in the file, and says "This could not be saved. Try again.". Puzzle, moves, clock, settings and the mark that this puzzle was counted stay, so a finished puzzle is not counted again after undo and redo. After Reset the numbers are shown again, cleared, and a result behind them shows only the time (§16).

**Corrected 2026-12-22:** Text that Windows makes larger makes the rows grow. When the dialog is higher than the page, its text scrolls between the title and the buttons by wheel, finger, arrows, Page keys, Home and End; title and buttons stay. A label that is too wide for its line wraps and its number stays at the right.

**Corrected 2026-12-22:** What How to play names is tried after the dialog is closed, with its result: N turns notes on and a digit becomes a candidate; H shows where, then why, then the digit; a double click on a digit locks it and each square pressed takes it; Ctrl+Z gives back the board of before each of these.

**Corrected 2026-12-22:** After the plan review. Where each opens: Statistics from More and from a result, How to play from More only, both also in the entry of one's own puzzle, neither in a pause.

**Corrected 2026-12-22:** The question of Reset takes only an answer that began on it, as §18 has it for the new puzzle: a held Enter, the second click of a double click, the release of a finger that pressed Reset…, a second contact, a press under a lost focus or a changed scale answer nothing. Enter alone chooses Cancel, Tab and Shift+Tab go round Cancel and Reset, Space and Enter choose the one with the focus, and Escape goes one step back: from the question to the numbers, from the numbers to the puzzle. The focus starts on Close in both dialogs.

**Corrected 2026-12-22:** After a failed save the question stays with "This could not be saved. Try again." above Reset and Cancel. Reset tries again, Cancel and Escape show the numbers unchanged, and the sentence is gone when the question comes the next time. `save_reset` reads the file again under its lock as every save does: a damaged, short or newer file and one that another process replaced come out as they do for `save_restart`, with their bytes kept as §8 has it, and unknown extensions are carried over.

**Corrected 2026-12-22:** Proofs: `tests/reading_tests.c` for the numbers of none, one and many puzzles, an average that is cut, hours, the largest values, a missed day, a date set back and no date, for the words and faces of both dialogs, and for scrolling at 100, 225 and 300 percent; `tests/flow_tests.c` for opening, closing, reset, Cancel, a stale press and a failed save with a second try, with the whole session compared; `tests/storage/transactions.py` for a reset with each fault, a damaged, short, newer and replaced file, an ended process and a second try, and the numbers read again by a new process; `tests/live_window.c` for both dialogs by mouse, touch, pen and keyboard from each place above, with the keyboard's round through the buttons and nothing done to the page behind; `tests/menu_tests.c` for the faces of the question and of the failed save at 100, 150 and 300 percent, text at 225 percent and contrast, as for §18. `tests/capture.c` reaches both states by the commands of the menu, with the fixture's numbers in the session.

**Phase:** 2
**Needs:** display-session, dialog
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Dialogs" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** see how one does, and how it works.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the files; a full disk, a failed write or an ended process in the reset; a date that Windows does not give or that was set back.

**Build order:**

1. Show rows and paragraphs in the dialog. Done when: both states match `design/frames/` and `design/layout.json`.
2. Read the numbers in `src/reading.c`. Done when: values worked out by hand, with an average that is cut and one over an hour, are shown.
3. Reset. Done when: it asks first and a failed save keeps every number.

- [x] Build with an SDK that has the content dialog, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned dialog` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [x] Show rows, paragraphs and one or two buttons in `src/question.c`, with scrolling where they do not fit. Done when: both dialogs are drawn from 100 to 300 percent and with text at 225 percent, nothing is cut, and the last line is reached by each device. Cheaper substitute: smaller text.
- [x] Show best and average for each level, solved, without a hint and days in a row in `src/reading.c`. Done when: the state Statistics passes with the fixture's numbers from the session, a new player sees "Not yet" and 0, and a missed day shows 0. Cheaper substitute: demo numbers.
- [x] Open and close both from each place. Done when: Statistics from More and a result, How to play from More, both in the entry of one's own puzzle and neither in a pause, by each device, leave everything behind as before and no time counted. Cheaper substitute: from More only.
- [x] Reset after a question with `save_reset` in `src/store_file.c`. Done when: Cancel, a default Enter and a stale press keep every number, Reset clears them in the file too and a new process shows them cleared, each fault and an ended process leaves the old or the new session whole, and undo and redo of a finished puzzle count nothing. Cheaper substitute: clearing at once.
- [x] Show the rules and the keys. Done when: the state How to play passes and each key it names has the result it promises. Cheaper substitute: a web page.
- [x] Commit: `window: statistics and help`

**Test checkpoint:** `python3 tools/check_native.py "Statistics" "How to play" --below-title` exits 0 on frames and layouts of the built program in both themes, and fails when one element is moved by a pixel, when the menu's command opens nothing and when one number of the session is changed.

> **Verified:** 2026-12-23 | §20 | 7f0b3a6cb863f7c81b651a4793382b421d3fab42
> **Review:** `docs/reviews/d01-t01-s20.json`

## 21. Settings

> **Started:** 2026-12-22T17:35Z

**Corrected 2026-12-22:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-22T05:57Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s21-chain1.md`.

Verify that a theme override from §10 survives restart and leaving contrast mode.

Each setting acts at once and is kept.

**Corrected 2026-12-22:** Settings opens from More, also in the entry of one's own puzzle (§19), and not in a pause. `src/settings.c` owns the seven settings: what each is called, where it is kept and what it changes. `src/question.c` shows them in the SDK's content dialog of §20, `src/flow.c` opens and closes it. Behind it the clock stands still and nothing takes a key or a press. Close, Escape and Enter on Close give back the board, chosen square, history, message, lock and notes as they were.

**Corrected 2026-12-22:** The six switches are the SDK's `im_toggle`, with its press, drag, Space and movement. The SDK has no combo box yet, so the theme's button is drawn as the contract has it and opens the SDK's menu with "Use system setting", "Light" and "Dark" as radio entries, the current one marked. Escape or a press outside closes that menu alone and leaves the dialog. A switch is hit on its track, and at least 40 DIPs high by touch.

**Corrected 2026-12-22:** Where each is kept and seen: theme in `prefs.theme`, for the page, the dialog and the window's frame (`im_window_set_theme_mode`); Mark clashes, Highlight the same digit, Highlight row, column and box, Count digits left and Show the timer in `prefs`, applied to the view by one function that the start of the program uses too; Check as I go in `game.auto_check` of the saved puzzle, which every new puzzle and Start again carry over. A wrong digit that stands already is not told when it is turned on; the next one is. In the entry of one's own puzzle there is no answer to compare with, so there it acts from Start on.

**Corrected 2026-12-22:** A setting is no move: history, undo, the clock, the chosen square and the statistics do not change. It is saved as every edit is: at once, and a save that fails keeps the setting in the program, stays pending and is tried again by the next save, the closing and the end of the program. The dialog is not closed by it.

**Corrected 2026-12-22:** In a Windows contrast theme the system colours stay whatever is chosen. The choice is kept, and is seen when the contrast theme ends. "Use system setting" follows a change of Windows at once.

**Corrected 2026-12-22:** Keyboard: Tab and Shift+Tab go round theme, six switches and Close, beginning at Close as Statistics does; what has the focus is scrolled into view. Space turns a switch, Space, Enter and Down open the theme's menu, arrows and Enter choose in it. Enter on a switch does nothing. A press or a key that began before the dialog, a second contact and a lost focus change nothing. Text that is larger makes the cards grow and the dialog scroll as in §20. With reduced motion a switch changes without movement.

**Corrected 2026-12-22:** Proofs: `tests/settings_tests.c` for what each setting changes and nothing else, both ways, over the view, the session and the draft, for the round of the keyboard, drag, stale press, second contact, lost focus and the theme's menu, and for the faces from 100 to 300 percent, text at 225 percent and contrast; `tests/storage/transactions.py` for each setting read by a new process, with a failed save first; `tests/live_window.c` for each setting by mouse, touch, pen and keyboard with the page behind it changed in its frame, in play and in the entry; `tools/check_native.py` for the state in both themes.

**Corrected 2026-12-22:** After the plan review. What each setting shows. Mark clashes, Highlight row, column and box and Show the timer change the page behind the dialog, in play and in the entry. Highlight the same digit changes the squares and, as its words say, the notes of the chosen digit; the notes of a locked digit stay strong, since the lock is a tool and not a highlight. Count digits left changes the page in play only: the keys of the entry have no counts with the switch either way, and Cancel or Start shows them as it stands. An exhausted digit stays unavailable without its count. Check as I go changes no square: numbers that stand are left alone, the next wrong digit that breaks no rule is told only while it is on, and after the entry it begins with Start.

**Corrected 2026-12-22:** After the plan review. Without the timer the time goes on, is saved and counts for the statistics; shown again it is the time of the whole game. Closing the dialog lets a clock run that ran before, and leaves one standing that stood.

**Corrected 2026-12-22:** After the plan review. Focus: closing the theme's menu by choice, Escape or a press outside gives the focus back to its button, and closing Settings gives it back as Statistics does. The press or key that closes the menu or the dialog does nothing under it. A change of scale, of the window's state or of the focus ends a press or a drag on a switch without turning it.

**Corrected 2026-12-22:** After the plan review. "Use system setting" is followed live: Windows' change to light, dark or contrast shows at once in page, dialog and frame with the dialog open, after it and after a restart. Light and Dark ignore Windows' light and dark and give way only to a contrast theme. The button's words and the marked entry are always the kept choice.

**Corrected 2026-12-22:** After the plan review. Saving: the file has a setting before the dialog is closed. While another program holds the file, the file stays whole with the old settings, every change made meanwhile stays pending, and the next change, move or the closing writes them all. §8's rules hold for a full disk, a failed replacement, an ended process and a damaged, newer or replaced file. In the entry the waiting puzzle in the file is the same before and after each of these.

**Corrected 2026-12-22:** After the plan review. Proofs, besides those above: `CMakeLists.txt` and `tests/test_window.py` build and run `settings-tests`, `tests/capture.c` has the state reached through `flow_command` with `PICK_SETTINGS`, and `tests/live_window.c` opens it from More by each device, which fails when the dispatch in `src/flow.c` or `src/main.c` is taken away.

**Corrected 2026-12-23:** After the second plan review. The frame that Windows draws is part of the theme. The comparison with the drawing leaves the title bar out because Windows draws its buttons, so `test_frame_theme` in `tests/storage/transactions.py` asks Windows itself: the frame is dark or light as chosen, at once after each choice in the menu, with Windows' own setting under "Use system setting", and after a restart. `tests/settings_tests.c` holds a change of Windows while the dialog is open and the end of a contrast theme.

**Corrected 2026-12-23:** After the second plan review. A hidden timer counts. `test_hidden_time` plays with the timer hidden over a save and a restart, shows it again and finishes: the time is that of the whole game, and the statistics get the same.

**Corrected 2026-12-23:** After the second plan review. Saving a setting is tried against each fault of §8 with real settings, in play and in the entry of one's own puzzle: a failed flush, a failed replacement and a full disk (`test_settings`), and a program that is ended while it saves, a damaged file and one that a newer Sudoku has put there (`test_setting_over`). The file is then either the old one or the new one, byte for byte, a newer one is never touched, and what was not saved is saved by the next save that works.

**Corrected 2026-12-23:** After the second plan review. Mark clashes and Check as I go do not know each other. All four combinations are tried with a wrong digit that also stands twice and with a full grid that is wrong: the clash is marked only with the first, the digit is told only with the second, and the message of a full grid comes with both off as well.

**Corrected 2026-12-23:** After the second plan review. The way from the menu to the dialog is held by `tests/live_window.c`, which presses More and its entry Settings with mouse, touch, pen and keys. The capture opens the dialog by its command and cannot see a menu that sends another one. The checkpoint below says so now.

**Phase:** 2
**Needs:** display-session, settings
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Dialogs" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** make it one's own.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the files; a full disk, a failed replacement, an ended process, a damaged, newer or replaced file while a setting is saved; Windows' theme changes with the dialog open; a contact that began before the dialog or a second one beside it.

**Build order:**

1. Write `src/settings.c` and show it in the dialog. Done when: the state Settings passes.
2. Turn each one both ways. Done when: the page and a new process show it.
3. Open the theme's menu. Done when: the three themes are chosen by each device.

- [x] Build with an SDK that has switches, menus and the content dialog, by moving `sdk.json` to a green commit in a commit of its own when the pinned one lacks it. Done when: `python3 tools/sdk_ready.py --pinned settings` exits 0 and the build passes. Cheaper substitute: an unpinned copy.
- [x] Show theme, clashes, check as I go, both highlights, digits left and timer in `src/settings.c` and `src/question.c`. Done when: the state Settings passes, and from 100 to 300 percent with text at 225 percent nothing is cut and every switch is reached by each device. Cheaper substitute: a menu of ticks.
- [x] Apply each at once with one function in `src/settings.c`. Done when: the frame behind the dialog shows theme, clashes, both highlights with the notes, digits left and timer both ways and nothing else in it changes, and Check as I go tells the next wrong digit only while it is on. Cheaper substitute: a restart.
- [x] Change the theme in play with the menu of the theme's button. Done when: page, dialog and window frame change, grid, clock, history and chosen square do not, a choice made in a contrast theme is seen after it, and "Use system setting" follows Windows with the dialog open and after a restart. Cheaper substitute: a new puzzle.
- [x] Keep all seven through `save_publish`. Done when: each is read by a new process while the dialog is still open, a save that failed keeps the old file and both of two changes until the next save or the closing, and Check as I go is carried to a new puzzle and to Start again. Cheaper substitute: some.
- [x] Change a setting while a puzzle of one's own is typed. Done when: it acts on the draft as said above, the file has it with the waiting puzzle, and Cancel, Start and a restart keep it. Cheaper substitute: settings closed during the entry.
- [x] Commit: `window: settings`

**Test checkpoint:** `python3 tools/check_native.py "Settings" --below-title` and `python3 -m unittest tests.test_window tests.test_store_file` exit 0. The first compares frames and layouts of the built program in both themes and fails when one element is moved by a pixel and when one switch stands the other way. The second fails when the entry Settings of the menu sends another command or none, and when the window's frame does not follow the theme.

> **Verified:** 2026-12-23 | §21 | 36dfbc196ba363778d62310ca5cabee0eb7a7588
> **Review:** `docs/reviews/d01-t01-s21.json`

## 22. The puzzle that waits

Close the window in the middle of a puzzle and find it there again.

**Corrected 2026-12-22:** Most of it stands since §8: every move, first hint, setting, new puzzle and reset is written at once by `save_publish`, and the closing writes the clock. This section adds what a person sees of it: the state after an ended process, the place of the window, what is told when a file is damaged, newer, held or cannot be written, and a start that never waits without a window.

**Corrected 2026-12-22:** What comes back: clues, entries, notes, colours, chosen square, undo and redo, the time, hint use and the notes a hint took, title, level or date, statistics, days in a row and the seven settings. A message, an open menu or dialog, the lock and the notes switch do not. A finished puzzle comes back with its result. The clock stands and starts with the next move. An ended process loses at most the time since the last save, so the pause, a minimised window, the lock of Windows and `IM_SESSION_END_QUERY` save the time as well.

**Corrected 2026-12-22:** The place of the window is taken before every save and at the closing, from `im_window_get_placement`, into the fields of `Preferences` that §8 has kept for it. `x` and `y` are the frame's corner in device pixels, `width` and `height` its size at 96 DPI, 1 by 1 for the page's own size, which follows the message as it does now, and 0 by 0 for never kept. The top bit of the sixteen of `width` says maximised. No byte of the format changes. `src/place.c` turns one into the other.

**Corrected 2026-12-22:** The window opens at the kept place through `im_window_set_placement`, which puts it whole inside the nearest screen that is still there, also after a change of scale, and it is put there again when the title has its height. A place of an older or foreign file that Windows refuses is left out, and the window opens where Windows puts it.

**Corrected 2026-12-22:** The start. Reading proves the puzzle by making it again, a median of 254 ms and up to 1.3 s for Hard, so it runs in a thread of its own that owns the `SaveFile` until it is done. The window opens when it is done or after 300 ms, whichever is first. In the second case it shows the empty page with the dialog "Opening your puzzle…" and a ring that turns, with Close alone, and it already has its place and theme, which the reader gives out once checksum and fields are checked and before the puzzle is proved. Closing then ends the program and changes no file.

**Corrected 2026-12-22:** A file that cannot be read after the retries of `save_startup`, because another program holds it or access is refused, opens the empty page with "Your puzzle could not be read. Another program may be using it.", Try again and Close. A file of a newer version says "This puzzle was saved by a newer Sudoku. It is kept as it is. Update Sudoku to open it." with Close alone. In both nothing is written, and no other puzzle is shown that could be taken for the person's own.

**Corrected 2026-12-22:** A damaged file. At the start: "Your saved puzzle was damaged and could not be opened. A copy was kept." as the message under the keys of the new Easy puzzle. While playing: "The saved file was damaged. A copy was kept, and your puzzle is saved again." Each file is told of once, through `save_take_notice`; a second one waits until the first message is gone. A message of play is never overwritten by it.

**Corrected 2026-12-22:** A save that fails while playing: "Your last changes are not saved yet. Sudoku keeps trying." stands as the message as soon as there is no other, until a save succeeds or it is closed; closed, it comes back with the next save that fails after one that succeeded. Each change tries again at once, and without one it is tried every five seconds without waiting for a lock, so that the window never stands still for it. When a newer Sudoku has written the file meanwhile, the message is "A newer Sudoku has changed the saved puzzle. Your changes here are not saved." and nothing is tried again.

**Corrected 2026-12-22:** The closing. When the last save fails, the window asks "Close without saving?" with "Your last changes could not be saved.", Close and Cancel, Enter being Cancel. Close ends the program with the exit code 1. Today the window only refuses, so a full disk or a newer file makes it impossible to close. Windows' own end of the session asks nothing.

**Corrected 2026-12-22:** A new player has a new Easy puzzle of its own seed, no entry, no time, "Not yet" everywhere and no message. Two starts with unlike seeds have unlike puzzles.

**Corrected 2026-12-22:** Proofs: `tests/place_tests.c` for the place both ways over scales, negative corners, maximised and refused values; `tests/flow_tests.c` for each message, dialog, retry and closing over each result of a save; `tests/storage/transactions.py` for an ended process after a move, a note, a colour, a hint, a hint's removal and a finished daily, each read by a new process and undone there, for own puzzles from the restart to the credit, and for each fault of §8 seen by the page; `tests/live_window.c` for a window that opens at the place of the last one, inside the screen when the place is off it, for a slow start and for the closing dialog by each device.

**Corrected 2026-12-22:** After the plan review. The start. The reader asks before it moves a damaged file, and the closing answers it under the same lock. A closing before that ends the program with the saved file and its copies untouched; one after it is not carried out, and the window stays with the new puzzle and the words about the copy, so that nobody loses the news. Where Windows gives no thread the file is read before the window opens. Until checksum and fields are read, for example while another program holds the file, the window has the place and the theme Windows gives it, and takes the kept ones once, when they are known. A reader that ends after the closing ends with the process and touches no window. Try again reads anew only when the last reading has ended, and can be repeated.

**Corrected 2026-12-22:** After the plan review. A copy and a save are two things. While playing, the words about a damaged file wait until the puzzle is saved again; before that the words about unsaved changes stand.

**Corrected 2026-12-22:** After the plan review. A session that writes no more. After Close in "Close without saving?", and once a file of a newer version was seen, `SaveFile` is sealed: no edit, hint, setting, pause, retry, closing or late save writes, also when the newer file is gone or the disk has room again. With a newer file the puzzle can be played to its end; a new puzzle, Start again and Reset say "This could not be saved. Try again." and change nothing, and the closing asks.

**Corrected 2026-12-22:** After the plan review. No waiting while playing. An edit, a hint, a setting, a pause and a retry take the lock at once or not at all. A lock that another program holds is tried again every 250 ms and is told of only after two seconds; every other failure is told of at once and tried again every five seconds. All changes meanwhile are in the one state that is written. Only the start, the closing and what a dialog's button asks for wait for the lock, two seconds at most.

**Corrected 2026-12-22:** After the plan review. Under a finished puzzle "Solved in 3:05." stays, and the words about the file stand in the place of its second sentence until they are no longer true or, for a damaged file, until the message goes.

**Corrected 2026-12-22:** After the plan review. The dialogs are those of §18 to §20, with their round of Tab, held keys, second contact, touch and pen, and nothing behind them takes a key or a press. The focus begins on Close in Opening and in the newer file, on Try again in the unreadable one and on Cancel in "Close without saving?". Escape is Close in the first three. The title bar's Close and Alt+F4 end the program in the first three; in the last they try to save once more and go on asking. Cancel gives clock and focus back as every dialog does. Both themes are looked at in the design check beside the dialog of §18, whose measures they have.

**Corrected 2026-12-22:** After the plan review. A hint that is only shown is no step: its use is kept, and there is nothing to undo. One that is carried out is undone after the restart with its excluded notes. The restart tests cover redo, a shown hint, a carried out one, a solved puzzle with its credit, and lock, notes switch, menu and dialog, which are gone.

**Corrected 2026-12-22:** After the plan review. The time is read back to the millisecond by a new process after an ended one that was paused, minimised, locked or asked by the end of the session, and it does not go on before a move that was accepted.

**Corrected 2026-12-22:** After the plan review. The place. A window that was maximised before it was minimised comes back maximised. A failed reading of the place keeps the last one, and a place Windows refuses changes nothing. Cross-scale, oversized, minimised and message-height cases are in `tests/live_window.c` with position, size and visibility.

**Corrected 2026-12-22:** After the plan review. The proofs. A puzzle of one's own is made for the storage test by `own_check` and `save_replace`, so it does not wait for §19. A new player is tested with two seeds, by grading the puzzle again, with the default settings, empty history and statistics, and with a first save that fails and then succeeds. `CMakeLists.txt` and `tests/test_window.py` build and run `place-tests` and the new cases, and `src/place.c` and `src/opening.c` are linked into the program and the fixtures.

**Corrected 2026-12-23:** After the first review. The "ring" that this section names for the opening is the bar in which a part moves, as §18 built it for the dialog that makes a puzzle and `design/SPEC.md` has it: the contract has one sign for waiting, and the ring stood only in the words of this plan. While "Close without saving?" waits for its answer nothing is tried again. A move takes a message about unsaved changes away for the moment of the move and it stands again at once; only Close closes it. A file that is replaced while somebody plays is read as far as its checksum and fields, and its puzzle is not worked out again.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Layout", "Dialogs", "Keeping" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** go on where one stopped.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Untrusted files can be missing, truncated, corrupt, oversized, locked, read-only, inaccessible or from a newer version. Allocation, directory creation, reading, writing, flush, replacement and quarantine can fail, including full disk. Two processes can race and either can die at any point during a save. A thread cannot start, or its answer comes after the closing. The kept place can be on a screen that is gone, on one of another scale, larger than the screen or nonsense. The portable engine uses bounded storage, no system calls and no floating point.

**Build order:**

1. Keep the puzzle and its place. Done when: the Playing state comes back in a new process.
2. Read it beside the window. Done when: a slow file shows the ring and then the puzzle.
3. Break the file. Done when: the program starts, tells of it and can be closed.

- [x] Keep puzzle, entries, notes, colours, steps, clock and place of the window after each move and first hint disclosure in `src/store_file.c` and `src/place.c`. Done when: a killed program comes back with the last move and can undo it, restoring hint usage and logical progress even without placement and both daily dates and streak state without duplicate credit. Cheaper substitute: on closing only.
- [x] Report storage outcomes in `src/flow.c` with the words above. Done when: one notice per quarantined file, incompatible saves protected, failed saves visibly unsaved and retry after recovery verified. Cheaper substitute: silence.
- [x] Ask before closing with changes that could not be saved in `src/flow.c` and `src/main.c`. Done when: Cancel goes on with the puzzle, Close ends the program with 1 and the old file whole, a save that works again closes without a question, and nothing is written after Close even when the disk has room again. Cheaper substitute: a window that cannot be closed.
- [x] Read the file beside the window in `src/main.c` and `src/store_file.c`. Done when: a start with a reader that takes three seconds paints its first frame in under 600 ms and shows the puzzle at its end, a quick one never shows the ring, and closing during it changes no byte. Cheaper substitute: a window that comes late.
- [x] Come back to a puzzle of one's own. Done when: after a restart it has its title, clues, moves and hint, can be finished and counts once. Cheaper substitute: a generated one only.
- [x] Come back with the clock stopped. Done when: it starts with the next move, and pause, minimising, the lock and the end of the session have saved the time. Cheaper substitute: running at once.
- [x] Start a new player with an Easy puzzle. Done when: no demo entry and no demo time is ever there. Cheaper substitute: the fixture.
- [x] Bring the window back inside a screen that is still there in `src/place.c`. Done when: a removed monitor never hides it, and the page's own size, a size by hand and a maximised window come back as they were at 100, 150 and 300 percent. Cheaper substitute: the old place.
- [x] Commit: `window: the puzzle that waits`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-23 | §22 | 8c414a2b629369f3cf3ec4431ec6e02480810af8
> **Review:** `docs/reviews/d01-t01-s22.json`

## 23. Screen reader

> **Started:** 2026-12-22T17:35Z

**Corrected 2026-12-22:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-22T08:38Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s23-chain1.md`.

Everything that can be done by eye can be done by ear.

**Corrected 2026-12-22:** The bridge. Impossible SDK D07 T01 §8, stamped 2026-12-19, gives the window's provider, every pattern this page needs, focus and events, and the pinned commit has it. D07 T01 §9 is about reading and selecting inside a text box, and this program has none, so the need `uia` in `tools/sdk_needs.json` names §8 alone.

**Corrected 2026-12-22:** One list. `src/accessible.c` writes down what is on the page in reading order, each time the window is drawn, from what the drawing itself has: `element`, the grid, `menu_elements`, the calendar, `question_elements` and the cards of Settings. Each entry has a key that stays, a parent, a role, a name, its states, its box and what it does. A second step compares it with the peers of `im_peer_tree` and creates, changes, moves and removes only what differs, so that a listening client gets one event for one change and an identity stays as long as its element. Nothing is written twice by hand, so a picture and its words cannot part. The list is kept up to date without a client too, because the first question must already find it. `accessible-tests` measures it with the fullest page and fails above 2 ms. `menu_elements` comes from §17 and `question_elements` from §18, which §23 follows.

**Corrected 2026-12-22:** The names are those of `design/layout.json`: "Difficulty", "Pause (P)", "New puzzle", "More", "Sudoku grid", "Row 1, column 3, 9, fixed", "Row 3, column 5, notes 2", "Row 1, column 2, empty", "Undo" and so on. Parts that only decorate (symbols, rules, cards, the bar, the smoke) are no elements. What a name leaves open is said beside it: the level as the value of Difficulty; "5, 4 left" for a digit's key, or "5" when the counts are switched off; the key of the shortcut as accelerator ("Ctrl+Z"); "clashes", "wrong" and "orange", "green" or "violet" after the digit of a square, when the page marks them. While a digit is locked its key is "on", and so is Notes.

**Corrected 2026-12-22:** The grid is a grid of 9 by 9 with the patterns Grid and Selection; a square has GridItem, SelectionItem, Value and Invoke, and its row and column. Selecting chooses it as the arrows do, Invoke does what a click on it does. Its value is its digit and can be set to "1" to "9" or to nothing, which enters and erases as the keys do, in one step that Undo takes back; anything else, a clue and a finished puzzle are refused. A paused puzzle has no squares, only "Your puzzle is hidden. Time stopped at 02:38." and Resume, so nobody can hear what nobody can see.

**Corrected 2026-12-22:** What a person does by ear goes the way of the keyboard. Invoke, Toggle, Expand and Select of an entry give it the focus and send the same event as Enter or Space there, through `event` of `src/main.c`, so each rule of the page, a menu, a dialog and a save holds for it. An entry that is switched off refuses. A dialog is a Window of its own, modal, and while one is open the page behind it is off and out of the reading order; a menu is a Menu with its items, their hint as help text and the kept one selected; the calendar is a grid of days with their full date as name, and the buttons of the month; a switch of Settings is a toggle and its explanation the help text; the lines of Statistics are "Medium, best 08:55, average 12:30".

**Corrected 2026-12-22:** The focus of the reader is that of the page: the chosen square, a key, an entry of a menu, a button of a dialog. It moves once for one move. After a menu, a dialog, a pause, a change of theme, scale or size it is where the page has it, never on something that is gone and never nowhere.

**Corrected 2026-12-22:** What is said without being asked, as notifications, each once: the message under the keys as whole text with its strong part first; after an entry what became of the square ("6", "6, clashes with row 4, column 2", "notes 2, 6", "empty", "green"), since a changed name of the focused element is not read by every reader; a digit locked and let go ("3 locked. Choose squares to place it.", "3 no longer locked"); Notes on and off; the pause and going on. A hint says its text with the square, each step again. The clock and the counts are read when asked and never said by themselves. Two things at one moment are one sentence, the message last. What the reader says itself, such as the name of the focused element, is not said twice.

**Corrected 2026-12-22, after the plan review:** An element lives as long as what it stands for. The keys of the grid and its squares carry the number of the puzzle, those of a menu its button, those of a dialog the question, and that of a day its date, so none of them is found again as something else. A pause and a new puzzle take the squares away. Before an action, a value or a focus request is carried out, the list is made anew from the page of that moment. An element that is gone then gives the error of a removed element, and one that is switched off, covered by a dialog or not allowed gives the error of a disabled or read-only one, with board, history, clock and file untouched. This holds before the next drawing too.

**Corrected 2026-12-22, after the plan review:** Each pattern has one meaning, listed here because a key alone does not tell them apart. A square: Select chooses it and never enters, Invoke is a click on it, which with a locked digit enters that digit. Its value is set as with Notes off: "1" to "9" enters, and the digit it has already changes nothing; nothing erases digit and notes; Notes and a lock are as before; a square of one's own puzzle can be changed as well, with no Undo as in §19. Any other text, also of spaces, of other scripts and of any length, is refused. A digit's key: Invoke enters, Toggle locks and lets go. Notes and a switch: Toggle. Difficulty, More and the theme's button: Expand opens, Collapse closes as Escape does, and each again changes nothing. Puzzle of the day: Invoke starts the day's puzzle, Expand opens the calendar, and in it Invoke of a day starts that day. A button: Invoke. A dialog: Close of its window pattern is Escape. Where a question has a safe answer, the focus begins there as §18 has it, and each answer is given by its own button only. **Corrected 2026-12-23:** A day of the calendar: Select goes to it as the arrows do, so the selected day is the one with the focus, and the day whose puzzle is open says "open now" in its name. What a client does ends a key or a press that is still down, so its release answers nothing. What is scrolled away in a menu, a question or its lines is offscreen and has ScrollItem.

**Corrected 2026-12-22, after the plan review:** Which drawn part is which element: a control is one element with the box of its button, and the texts and symbols in it are its name and value; a digit's key takes in its count; the level's words are Difficulty's value; the grid is one element and each square one; the strong part of a message and the rest are one text; a line of Statistics and of Help is one text; a card of Settings is its switch or button. The rest (symbols, cards, smoke, bars, notes, rules) is none. The page under a dialog stays in the tree, switched off and neither control nor content element. What is scrolled out of a dialog is offscreen and has the pattern ScrollItem, which brings it into view, after which it can have the focus. With large text the boxes are those of the drawing.

**Corrected 2026-12-22, after the plan review:** Without memory for one step of the comparison the whole tree is taken away, so nobody hears an old page, and each later drawing tries again. The message is no live region besides, or it would be told twice.

**Corrected 2026-12-23, after the second plan review:** A read is never older than the page. `event` of `src/main.c` renews the list before it returns, for each event but a mere move, and the clock's and the maker's go the same way. The SDK carries a client's call to the window's thread, so none is served in the middle of a change: a client finds the tree of before or of after, whole. A square kept from before a pause or another puzzle is gone at its next read of name, value, neighbour or `GetItem`, before anything is drawn. Without memory the tree goes away whole, no event is raised for what is gone, and what was to be said is said once the tree is back.

**Corrected 2026-12-23, after the second plan review:** Each opening is one of its own. A menu, a calendar and a question carry the number of their opening in their keys and those of their parts, so an answer, an entry or a day that was kept from the last opening acts on nothing in the next one, also when both came between two drawings. A question that is asked again with the same title while it stands, as after a failed save, is the same opening.

**Corrected 2026-12-23, after the second plan review:** Two ways were missing. The grid of one's own puzzle has Invoke, which pastes as Ctrl+V does, with its messages for an empty, held or wrong clipboard and the entry left as it was. The calendar has Collapse, which is Escape: no day is chosen and the focus is on Puzzle of the day again.

**Corrected 2026-12-23, after the second plan review:** Where a question begins: on Cancel for a new puzzle over one with entries, Start this puzzle again and Reset, on Close for Settings, Statistics and Help, and on "Try again" after a failure, which leaves the question open. Enter does what has the focus. This is the rule of §18 as it was built, and it wins over a sentence that says Start.

**Corrected 2026-12-23, after the second plan review:** A value that is set leaves a lock as it was, but for the page's own rule: a digit that stands nine times has no lock, and a finished puzzle has none. "3 no longer locked" is told with that entry, and Undo brings the digit back and not the lock.

**Corrected 2026-12-23, after the second plan review:** What is switched off says why as its help text: nothing to undo, nothing to redo, a clue, an empty square, a digit that stands nine times, a puzzle that is done, a pause, a puzzle that is being made, and days that are not there yet. An invalid paste, a hint that cannot be shown and a date that Windows does not know are told with the page's own words, and the board stays.

**Corrected 2026-12-23, after the second plan review:** The threat model names files that another program holds. A full disk, a write that is refused and an end of the program in the middle belong to it as well. `tests/storage/transactions.py` plays them on the released program by patterns alone: Start again and Reset with a held file say "This could not be saved. Try again." and change nothing, then are cancelled; a setting and an entry wait, Close without saving gives them up, and the file is byte by byte the one of before; and what was kept is there after the program was ended from outside. Each command, switch, theme, refusal, an own puzzle with its messages, and Settings after a new start go through the same client, and with text of twice the size, on each scale that the monitors have, it brings the last switch and the last line of Help into view, finds them under the middle of their box and uses them.

**Corrected 2026-12-23, after the second plan review:** `menu_elements` is made by §17 in `src/menus.c` and `question_elements` by §18 in `src/question.c`. Both give the boxes that the drawing uses, and drawing and list call the same function.

**Corrected 2026-12-22:** The proof reads the running program as another process does: `tests/uia_client.c` is a Windows program on COM's `IUIAutomation`, built by the pinned compiler, on the private desktop. It plays the released program by patterns alone and records focus and notification events for a script whose text is in the test. The 14 design states cannot be started in the released program, so `Sudoku-capture` writes the list of each and `tests/test_accessible.py` compares it with `design/layout.json`. The same file starts `accessible-tests` and the client, so the usual run of the tests finds them, and a missing program, a client that cannot start or a time limit is a failure. `tests/accessible_tests.c` proves list and comparison without Windows: same page, no event; one change, one event; no key twice; every element of the page that can be pressed is in it, taken from `element` and not from a second list. A walk with Narrator itself needs a person's ears and is an item of §27; Accessibility Insights is not installed and nothing is installed for it.

**Phase:** 2
**Needs:** display-session, uia
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Keyboard, touch and screen reader" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** use all of it without seeing it.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files. A client is another process that can ask at any moment, also while a menu closes, a puzzle is replaced or the window goes, can keep an element that is gone, can call an action in any state and can send any text as a value. Memory for the tree can run out at each step. Windows can enlarge the text, and a dialog can be longer than the window.

**Build order:**

1. Write the list and the comparison in `src/accessible.c`. Done when: `accessible-tests` passes for each design state.
2. Attach it to the window and let actions through. Done when: the client reads and operates the running program.
3. Say what happens. Done when: the recorded notifications equal the script.
4. Walk the program by ear. Done when: the walk passes 100 times.

- [x] Build with an SDK that has the screen reader bridge. Done when: `python3 tools/sdk_ready.py --pinned uia` exits 0 with the need of D07 T01 §8 and the build links `src/uia*.c` of the SDK. Cheaper substitute: an unpinned copy.
- [x] Give every control its name, role, state, box and action in `src/accessible.c`. Done when: `tests/test_accessible.py` finds each part of all 14 states of `design/layout.json` that says or does something under the same name and within a pixel of its box, by the table above, and no other element, and `tests/accessible_tests.c` holds parent, order, role, patterns, states, value, shortcut and help of each kind before and after a change. Cheaper substitute: a static list.
- [x] Read a square as row, column, digit, notes and clue, and the grid as a grid. Done when: moving by arrows gives one focus event for each square with its name, `GetItem` gives all 81, and a clash is told when it is made. Cheaper substitute: reading the whole window again.
- [x] Let every action be done by patterns alone through `event` in `src/main.c`. Done when: `accessible-tests` does each command of the page, the message, both menus, the calendar, own entry, Settings with its three themes, Statistics and Help by patterns, compares the game with one played by keys, and finds each refusal of the table without a trace. Cheaper substitute: reading only.
- [x] Do the same in the released program with `tests/uia_client.c`. Done when: a client starts a puzzle, enters, undoes, pauses, chooses a day, turns a switch, cancels and confirms Reset and Start again, and closes, and the reopened program has the state that was left. Cheaper substitute: the list alone.
- [x] Say each step of a hint with its square. Done when: a client that knows only names and notifications solves an Easy puzzle by hints alone, and the texts of an elimination and of a hint that is not there equal the page's. Cheaper substitute: the ring.
- [x] Say a result, an error, a save that failed and the end of a game once, when it happens. Done when: the notifications recorded in `accessible-tests` equal the written script with its order and count for entries, notes, clashes, Check twice, hints, lock, Notes, pause, result, opening, making, a failed making, a damaged, held and newer file, and none comes for the clock and the counts. Cheaper substitute: silence.
- [x] Keep the focus where it was after a menu, a dialog, a pause and a change of theme, scale and size. Done when: after each step of the walk the focused element is the one the page has, a key pressed next acts on it, and 100 walks end on the square they began on. Cheaper substitute: the first control.
- [x] Hold when a client asks at the wrong moment. Done when: an element kept from a closed menu, a replaced puzzle, a pause and a closed window is refused in reading and acting before and after the next drawing, 20 starts and endings with a client that reads all the time neither hang nor crash, and with memory failing at each step in turn the tree is whole or gone and comes back. Cheaper substitute: the quiet case.
- [x] Commit: `window: screen reader`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-23 | §23 | 61d8472b394ee191942d4fb2545f864df70a646d
> **Review:** `docs/reviews/d01-t01-s23.json`

## 24. Small windows and maximise

> **Started:** 2026-12-22T17:35Z

**Corrected 2026-12-22:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-22T10:58Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s24-chain1.md`.

From a narrow strip to a whole screen.

**Corrected 2026-12-22:** What stands already: the window can be sized, keeps its place and size and can be maximised (§22), but the page is laid out for 450 x 656 alone: a larger window is empty at the right and below, and a smaller one is cut. Menus, the calendar and the dialogs already stay inside the window, except that the calendar is always 340 high.

**Corrected 2026-12-22:** The need for the SDK's scroll view goes. The page moves up and down only, in one place, and the pinned SDK already has what that takes: `im_scroll_inertia` and `im_gesture_recognizer` of `ui/gesture.h` for a finger and a pen, and the clip of `ui/layer.h`. The controls ScrollView and ScrollBar of D05 T01 §2 and §31 bring zoom, snapping, anchoring and two directions besides, which no program here uses. Going back means putting `scroll` into **Needs** again and replacing the code of `src/scroll.c` by the control.

**Corrected 2026-12-22:** Three parts, as in the drawing. The title bar and the row with the level stay at the top and the foot at the bottom, both over the whole width of the window. Between them, from 72 below the top to 40 above the bottom, is the place of the grid, tools, keys and message, 4 from its top. It is in the middle and scrolls when it is too tall. At 450 x 656 nothing changes: every approved frame and every place in `design/layout.json` stays as it is.

**Corrected 2026-12-22:** The width of the grid, in units of 96 DPI for a window of w x h, is the smaller of w - 32 and the larger of 418 and (h - 302) / 1.124, in whole units. 302 is what the parts of fixed height take (title 32, row 40, tools with their distances 68, foot 40, 6 at the edges) and 116 for a message of two lines, which comes there without moving or shrinking the grid. So a window that grows never makes the grid smaller, and a low window scrolls instead of shrinking it below 418 or its own width. In 1920 x 1080 the grid is 692 wide with 614 at each side of it.

**Corrected 2026-12-22:** What follows the width of the grid: squares, digits 6.2 percent, notes 2.9, keys 12.4 high with 1 between them and digits of 5.8, the line under a clash. What keeps its size: tools 52 high with their text, texts of 11, 12, 14, 16 and 18, lines, radii, rings and marks. The message is as wide as the grid.

**Corrected 2026-12-22:** The row below 450. When level, time and the three buttons do not fit side by side, first the time goes under the level as it does now, then New puzzle shows its symbol alone in a square of 40 x 36 like Pause, with its name as the tip and for a screen reader, then the level is written in 14 instead of 18. With that "Puzzle of the day" and a time of an hour fit at 320. The buttons of a message that do not fit in one line stand in two, the orange one below at the right.

**Corrected 2026-12-22:** The least size of the window is 320 x 320 at 96 DPI, given to Windows through `min_width` and `min_height`. A maximised window can still be lower: 1920 x 1080 at 300 percent has 640 x 360, less the task bar 312 high. There the calendar has lower rows, down to 32, so that it is whole.

**Corrected 2026-12-22:** The page scrolls by the wheel, 48 for each notch as the dialogs do, and by the parts of a notch of a touch pad; by a finger or a pen that moves more than 8, which then presses nothing, and goes on after it is lifted, at once still when Windows' animations are off; by Page Up and Page Down, Home and End, which the grid does not use; and by itself so far that the chosen square, the control that got the focus by the keyboard, and a message that has just come are whole in view. A thin bar at the right, as in Statistics, shows the place, and can be dragged by the mouse. What is scrolled out is neither drawn nor hit, a tip never shows for it, and a screen reader is told that it is off the screen and can bring it into view. A menu, the calendar, a dialog and the start leave the page where it is and do not let it be scrolled behind them.

**Corrected 2026-12-22:** The window of the page's own size keeps growing with a message, as now. Where the screen is too low for it, Windows gives it less and the page scrolls. One of the person's own size or a maximised one never changes its size by itself.

**Corrected 2026-12-22:** Proofs: `tests/window_tests.c` lays the page out in every size from 320 x 312 to 3840 x 2160 over a net of steps, with each level, times to 9:59:59, each message, entering, pause and hidden counts and timer: the grid is square and as wide as the rule says, never smaller when the window grows, no two controls overlap, all are inside the window's width, the parts at the ends of the scrolled place can be reached, and at 450 x 656 every box is that of today. `tests/scroll_tests.c` moves the page by each device. `tests/live_window.c` sizes and maximises the real window, reaches every control at 320 x 480 by touch alone and by the keyboard alone, and measures a frame while it is sized. The drawing is replayed at the widths 320 and 756 as the correction after the plan review says.

**Corrected 2026-12-22:** After the plan review. This section stands on §23, and with it on §19 to §21: the own puzzle, Statistics, Settings and the screen reader exist when it is built.

**Corrected 2026-12-22:** After the plan review. The two widths. `design/check_design.py` sets the width of `.win` in the approved page to 320 and 756, takes the height that follows, and exports frame and places as for the other states, into the scratch folder and not into `design/frames/`. `tests/capture.c` takes `--size <w> <h>` and draws a window of 320 x 510, and one of 756 x 1116, which by the rule has the drawing's grid of 724. The states are playing, all-notes, colours-and-lock and clash, which show everything that grows; menus and dialogs do not grow. Limits are those of the 14 states. Two differences are allowed by name: at 756 the foot is lower by the place kept for a message, and at 320 the row of the level follows the rule above in place of the drawing, which lets it run over.

**Corrected 2026-12-22:** After the plan review. A finger, a pen or the bar that scrolls has claimed its contact until it is lifted or lost. What it pressed is given up at once and for good, also when it comes back to where it began, a second contact comes, the capture is lost, the scale changes, the window loses its activity or the session is locked. Chosen square, board, notes, colours, history, lock, message, menu and the number of commands are as before the contact.

**Corrected 2026-12-22:** After the plan review. What comes into view when more than one wants to: a message that has just come, then the control with the keyboard's focus, then the chosen square; each only at the moment when it changes, so nothing pulls back a page that the person has scrolled. What is higher than its place shows its beginning, and Tab brings its buttons. When a message goes, the control with the focus or the chosen square comes back into view. A key that plays brings the chosen square into view, a press on a digit's key does not.

**Corrected 2026-12-22:** After the plan review. What lies over the page. A menu, the calendar, a dialog, the start and a pause end a page that is still running on, and the page stays where it is until they are gone; wheel, finger and keys go to them alone. A pause first brings Resume into view. As §18 has it, Resume, P and Escape are all that works in a pause, so the page is not scrolled then, and after it the chosen square comes into view.

**Corrected 2026-12-22:** After the plan review. The low calendar shows all six weeks. What can be chosen in it stays what §17 says: no day after today and none before the first.

**Corrected 2026-12-22:** After the plan review. A window of the page's own size that Windows refuses to make higher for a message stays as it is and scrolls, and has its own size still: when the message goes it is as before, and the next start has the page's own size again. An offset beyond the end of a page that has become shorter goes to its end in the same frame. A size made by hand, a maximised window and a restored one keep what §22 says.

**Corrected 2026-12-23:** After the second plan review. A digit's key that is held for half a second locks its digit, and a finger may move the page only after that. Then the lock is as it was before the contact, also when it had taken the place of another lock. `held_then_moved` in `tests/scroll_tests.c` tries it just before and just after that moment, by finger and pen.

**Corrected 2026-12-23:** After the second plan review. Resume is whole in view during a pause after every change of size, state and scale, and not only when the pause begins. `resumed` in `tests/scroll_tests.c` makes the window low while it is paused and goes on by touch alone.

**Corrected 2026-12-23:** After the second plan review. New puzzle without its word has its name as a tip and for a screen reader. The tip stays inside the window as it is now, and not inside one of 450, and goes when the size changes.

**Corrected 2026-12-23:** After the second plan review. A page that moves under a pointer that stands still asks again what is under it. The tip of a control that goes away goes too, and a control that is half under the row or the foot is hovered only where it is seen. `tips` in `tests/scroll_tests.c` holds both edges.

**Corrected 2026-12-23:** After the second plan review. The last thing that a person does leads. A key that moves the choice or the focus, Home, End, the wheel and the bar each end a page that still runs on, and what the key brought into view is still there after the frames that follow. `keys_stop_it` holds it.

**Corrected 2026-12-23:** After the second plan review. The low calendar is tried at both ends of what can be chosen: 1 January 0001 is chosen, the empty places before it and the days after today are refused, each by mouse, touch, pen and keys, and a refusal leaves month, choice and puzzle as they are. There is no other first day (§17).

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Layout" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** have it as large as one likes.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; a screen, its work area or its scale changes or goes while the window is sized or scrolled; a contact loses its capture, a second one comes and the session is locked in the middle of a drag; another program holds the clipboard or the files.

**Build order:**

1. Give `layout` in `src/window.c` the size of the window. Done when: the net of sizes passes and 450 x 656 is unchanged.
2. Scroll in `src/scroll.c`, new, and draw only what is in view. Done when: `tests/scroll_tests.c` passes.
3. Prove it in the real window and against the drawing. Done when: the live tests and both widths pass.

- [x] Lay the page out by the size of the window in `src/window.c`, `src/keys.c` and `src/grid.c`: grid, tools, keys and message in the middle, row and foot at the ends. Done when: the net of sizes in `tests/window_tests.c` passes, 1920 x 1080 has a grid of 692 with equal sides, and all 14 states equal their approved frames. Cheaper substitute: a picture that is stretched.
- [x] Fit the row and the message's buttons down to 320 in `src/window.c` and `src/message.c`. Done when: every level with a time of 9:59:59 and every message fit at each width from 320 to 450 without touching. Cheaper substitute: cutting the words off.
- [x] Keep each key at least 29 wide at 320 and set the least size of the window in `src/main.c`. Done when: Windows refuses to make the live window smaller than 320 x 320, and nothing is cut at that size. Cheaper substitute: a smallest size of 450.
- [x] Scroll what is too tall in `src/scroll.c` by wheel, touch pad, finger, pen, keys and bar, with the grid first. Done when: `tests/scroll_tests.c`, built by `CMakeLists.txt` and run by `tests/test_window.py`, passes for parts of a notch, the 8 of a drag, running on, reduced motion, the bar, each key and both ends; a drag begun on a digit, a locked square, a tool and a message button and ended in each way sends no command; and at 320 x 480 every control is reached by touch alone and by the keyboard alone in the live window. Cheaper substitute: cutting it off.
- [x] Bring the chosen square, the focus and a new message into view in `src/scroll.c`. Done when: at 320 x 320 after each arrow, Tab in both directions, Check with a wrong square, the longest hint, its going and a pause the part named first is whole in view or shows its beginning, and a page that is not too tall never moves. Cheaper substitute: scrolling by hand.
- [x] Keep what is scrolled out from being drawn, hit, pointed at or read as visible, in `src/window.c` and `src/accessible.c`. Done when: a press on the row or the foot never reaches a control under it, a menu, the calendar, a dialog and the start leave the offset as it was and end what runs on, their pixels are the same at every offset, and the tree marks each element that is out of view and scrolls to it. Cheaper substitute: drawing over it.
- [x] Fit the calendar into 312 of height in `src/calendar.c`. Done when: a month of six weeks and the current month are whole at 320 x 312, months turn, the focus moves, a day of the past is chosen by mouse, touch and keyboard, and a day to come is refused by each. Cheaper substitute: a window that is never so low.
- [x] Size and maximise the live window in `tests/live_window.c`. Done when: a frame of 1920 x 1080 while sizing takes no more than 50 ms in the median, maximise and restore bring back the same size and place, a message on a screen that is too low scrolls and leaves the page's own size to the next start, an offset at the end follows a page that shrinks, and a digit played meanwhile stands. Cheaper substitute: a capture at each size.
- [x] Compare the widths 320 and 756 with the drawing in `design/check_design.py`, `tests/capture.c`, `tools/check_native.py` and `tests/test_check_native.py`. Done when: four states pass at both widths in both themes with the limits of the others, and a planted wrong proportion fails. Cheaper substitute: looking at it.
- [x] Commit: `window: every size`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-24 | §24 | e9540555fae8682f48c7d1d0cccc875a217da47d
> **Review:** `docs/reviews/d01-t01-s24.json`

## 25. Every scale, contrast and size

The frames are proved at 96 DPI, some of them without the title bar. This proves the rest, whole.

**Corrected 2026-12-22:** What stands already: all 14 states pass with their title bar at 96 DPI in both themes; menus, calendar and dialogs grow with Windows' text and are proved from 100 to 300 percent; reduced animation stops tips, dialogs, switches and a page that runs on; the live window has been moved to other scales. What does not: the page itself keeps its text at 100 percent while Windows asks for up to 225, no state has been drawn in a contrast theme as a whole, and nothing compares a whole frame at another scale.

**Corrected 2026-12-22:** Right-to-left order goes. Windows has no such setting for a program: a window is mirrored by a program that speaks a language written so, and Sudoku speaks English alone, on every Windows. The board, its rows and columns are not mirrored in such languages either. Going back means a translation first, and with it the mirrored row, tools, foot and dialogs.

**Corrected 2026-12-22:** Larger text. The texts of the page, that is level, time, buttons, tools, "n left", message, foot and the two lines over a hidden grid, have their size times the percentage that Windows gives, from 100 to 225. The digits of the grid and of the keys and the notes follow the width of the grid alone, because a square is what it is: a larger window makes them larger. Symbols, lines, radii and distances stay. What holds a text is as high as before or as its lines need, whichever is more: title bar 32, row 40, tools 52, message buttons 32, foot 40, and a key is higher by what "n left" has grown. At 100 percent every box is that of today.

**Corrected 2026-12-22:** Larger text in the width. Row and message go through their steps for a narrow window as §24 has them, by the real widths. When the words under the tools no longer fit in a sixth of the width, the six tools stand in two lines of three. When place and count in the foot leave less than 32 for the bar, the bar goes, and when they do not fit in one line they stand in two. The window of the page's own size stays 450 wide and is as high as its page. The 302 in the width of the grid becomes what these parts really take, 302 at 100 percent.

**Corrected 2026-12-22:** Where row and foot would leave less than 160 between them, which at 320 x 320 happens only with larger text, they scroll with the page, first the foot and then the row, so that the grid can always be reached and played.

**Corrected 2026-12-22:** Scales. `tests/states.c`, taken out of `tests/capture.c`, sets the program to each of the 14 states, for the capture and for the tests. `tests/scale_tests.c` draws them all at 100, 125, 150, 200, 250 and 300 percent in both themes and holds: the same elements with the same boxes in units of 96 DPI, save for what is laid out in whole device pixels; each filled box has its edges where `device_box` puts them, without a half pixel beside them; lines are at least one pixel and never blurred along; the ink of each text lies within its element and is as wide as its measured width at that scale, so that none is cut or stretched.

**Corrected 2026-12-22:** Contrast. The colours of the four themes are read from the files that Windows keeps for them (`hc1`, `hc2`, `hcblack` and `hcwhite` in `Resources\Ease of Access Themes`), and a test on Windows compares the table in `tests/states.c` with them. For every state and theme the drawn frame has: no colour but the eight and their smoothing; each text and symbol in a pair that Windows means for each other (window with window text, highlight with highlight text, button face with button text, and grey text only for what cannot be used); a ratio of at least 4.5 between them, and of 3 for grey text and for lines that carry a meaning. Without colour, that is from the frame in grey, these differ in shape or in lightness by at least 3 to 1: chosen square, square of a hint, clash, the three colours, given and own digits, locked digit, notes on, the chosen entry of a menu, the chosen day, a switch that is on, and the focus wherever it can be.

**Corrected 2026-12-22:** The walk. `tests/live_window.c` reaches each of the 14 states in the real window with input alone, from a new game, and compares its elements with `design/layout.json` by name and kind, without the numbers of the fixtures. A table names every entry of the menus and every button and switch of the dialogs with what it does, and the test goes through it by mouse, touch and keyboard; an entry that the program shows and the table lacks fails.

**Corrected 2026-12-22:** Two screens. The live window goes from 100 to 150 percent and back, by the message that Windows sends, with a digit held, with notes on and a hint open, with a menu, with a dialog and half through an own puzzle: the first frame at the new scale equals one that a new view draws at that scale from the same game, so nothing is stretched, and board, notes, history, lock, message and draft are as before.

**Corrected 2026-12-22:** After the plan review. Two texts that height cannot help. When "9 left" is wider than its key, all nine keys show the number alone, and the key's name for a screen reader says as before how many are left. When the level does not fit beside the buttons even in the size of the text, it gets a line of its own over the whole width, with the time at the left and the three buttons at the right of the line below: "Puzzle of the day" at 225 percent then takes 295 of 320.

**Corrected 2026-12-22:** After the plan review. The size of each text is asserted, not only its place. A table in `tests/size_tests.c` names every text of the page with its size at 100 percent and whether it follows Windows or the grid, and the drawn element has to have that size times the percentage; a text that the page shows and the table lacks fails. Digits, notes and the digits of the keys have to be the same at every percentage.

**Corrected 2026-12-22:** After the plan review. A foot or a row that scrolls with the page is part of the page in everything: it is cut at the title bar and at the window's end, hit and pointed at only where it is seen, brought into view with the focus, told to a screen reader as out of view and scrolled to by it. A menu, the calendar or a tip opened from it brings its button into view first and stands at it. On both sides of the 160 the same tests run, with a window that grows and shrinks over it, and coming back gives the boxes from before.

**Corrected 2026-12-22:** After the plan review. A contrast theme that the person made: the program takes the eight colours that Windows says at that moment and pairs them as above. Whether their pairs can be read is the person's choice, so the numbers for the ratio hold for the four themes of Windows alone, while the pairs and the differences in shape hold for every theme. The test uses one with eight unlike colours, changes one of them while a game is open, and leaves the contrast theme, after which the kept theme stands again.

**Corrected 2026-12-22:** After the plan review. Changes while something goes on. For each of text size, contrast, animation, work area and scale, in each of these moments: a held pen on a digit, a finger that scrolls, a page that runs on, a menu, the calendar, a dialog, the making of a puzzle and half an own puzzle. A change of scale gives up what is pressed and closes menu and calendar as §17 says; the others leave them open and laid out anew, and what is pressed is given up when its place has moved. The focused control is in view after each, a making ends once with its puzzle or its question, and game, draft and history are as before.

**Corrected 2026-12-22:** After the plan review. The walk has two lists that do not know each other: the one in the test, written from `design/SPEC.md` and `design/layout.json`, and what the program shows; an entry that only one of them has fails. Each line has what is seen after it, in the game, the settings, the dialog or the message. Each of the 14 states has besides its elements the condition of the game that makes it: the chosen square and notes, the mark of the hint, both squares of a clash, the finished board, the hidden grid, the locked digit and the three colours, the draft, the open menu or dialog.

**Corrected 2026-12-22:** After the plan review. The scale test has its own arithmetic: an edge at x units is at the whole pixel nearest to x times the scale, a half goes up, worked out in the test from `design/layout.json` for the states of the drawing. Laid out in whole pixels instead are the squares and lines of the grid (§13) and the place of a letter's foot, and nothing else. Two boxes that touch in the drawing touch in the frame. Each text is drawn once more alone, at its real size on an empty surface, and its ink in the frame has the same rows and columns; a text that is stretched in height, a letter or symbol that is missing, a gap and an overlap are planted and have to fail.

**Corrected 2026-12-22:** After the plan review. Reduced animation is proved by what is settled: with it the first frame after each cause is the frame that stands without it after the longest animation, no further frame is asked for, and the place of the page is the one at the finger's lift. Switched on in the middle of each movement it ends it in the next frame at its end, and switched off again the next movement runs. Without it, each has a frame between its beginning and its end.

**Corrected 2026-12-22:** After the plan review. `CMakeLists.txt` builds `states.c` into the capture and into two new programs, `scale-tests` and `contrast-tests`, which `tests/test_window.py` runs with their exit code, as it runs the others; `tests/size_tests.c` is part of `window-tests` already.

**Phase:** 2
**Needs:** display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` "Scale and contrast" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** see it well on any screen.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; Windows text from 100 to 225 percent; the four contrast themes and one made by the person; pointer, pen, touch and keyboard events in any order; theme, contrast, text size, animation, scale, work area and focus change at any moment, also during a press, a scroll and a making; another program holds the clipboard or the files.

**Build order:**

1. Let the page grow with Windows' text. Done when: the net of sizes passes at five percentages.
2. Run every state whole, at six scales and in four contrast themes. Done when: `python3 tools/check_native.py`, `tests/scale_tests.c` and `tests/contrast_tests.c` pass.
3. Walk the live window. Done when: every state is reached and kept from one scale to another.

- [x] Lay the page out with Windows' text size in `src/window.c`, `src/keys.c`, `src/message.c` and `src/scroll.c`. Done when: at 100, 125, 150, 200 and 225 percent the net of sizes in `tests/size_tests.c` has no text cut or touching another, every text its size from the table and every control reached, on both sides of the 160 between row and foot, at 100 percent every box is that of today, and at 225 percent the title bar has the height of its text and the page begins under it, where §12 stopped at 200. Cheaper substitute: ignoring it.
- [x] Take the states out of `tests/capture.c` into `tests/states.c`. Done when: all 14 frames are the same bytes as before. Cheaper substitute: a second copy.
- [x] Compare every state of the design with nothing left out. Done when: `python3 tools/check_native.py` without a state or an option passes. Cheaper substitute: the states that are new.
- [x] Draw every state at 100, 125, 150, 200, 250 and 300 percent in `tests/scale_tests.c`. Done when: the rules above hold for each, a frame that is stretched from another scale fails, and so does a text that is one pixel too wide for its element. Cheaper substitute: stretching the picture.
- [x] Draw every state in the four Windows contrast themes with system colours in `tests/contrast_tests.c` and `src/colours.c`. Done when: the rules above hold for each state and theme and for one that a person made and changes, each pair is told apart in grey, the focus is seen on each control, leaving the theme brings the kept one back, and a role with a colour of its own fails. Cheaper substitute: the dark theme.
- [x] Honour reduced animation in the frame. Done when: with it the first frame after a tip, a switch, a page let go and a dialog is the settled one and asks for no other, switched on in the middle it ends each movement, and without it each has a frame in between. Cheaper substitute: ignoring it.
- [x] Walk every state, entry, button and switch in `tests/live_window.c`. Done when: each of the 14 states is reached by input alone, each entry opens its place or does its work by three devices, and an entry left out of the table fails. Cheaper substitute: the entries that are new.
- [x] Change scale, text size, contrast, animation and work area of the live window in `tests/live_window.c`. Done when: in each of the moments named above the next frame equals a new one with those settings, and nothing typed, played or being made is lost or done twice. Cheaper substitute: a restart.
- [x] Commit: `window: every scale and contrast`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted.

> **Verified:** 2026-12-25 | §25 | 6a36135d48273a47186fba6b63dd5d55e8a706d2
> **Review:** `docs/reviews/d01-t01-s25.json`

## 26. Endurance, notices and the archive

> **Started:** 2026-12-23T09:17Z

**Corrected 2026-12-23:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-23T09:20Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s26-chain1.md`.

What a person downloads, proved over time.

**Corrected 2026-12-22:** What stands already: `prove.py` builds and tests, the live window has been driven through every control, and `build/<host>/objects.json` names each object that is linked with its source. What does not: nothing runs longer than two minutes, the program has no icon and no version in Explorer, `app.json` says 0.0.0, no notice goes with the fonts, and there is no archive. The installer, file types, updates and signing are Impossible SDK's `D08 T01` and not of this section: an archive is unpacked, and Windows says that its publisher is unknown.

**Corrected 2026-12-22:** Endurance. `tools/soak.py` starts the released `Sudoku.exe` on the private desktop with a folder of its own for the kept file, and drives it for 20 minutes with messages of keys, mouse and wheel from a seed that it prints: squares, digits, tools, hints, every menu entry, every dialog, puzzles of each level and of a day, one's own puzzle, pause, other sizes, minimise and back, and every two minutes a close and a start. Touch and pen come from a driver alone and are proved by §15. After each minute it brings the program to one state, which is a new Easy puzzle at 450 x 656 with nothing open and the clock hidden, and measures there. A run that ends early, a window that does not answer within five seconds, a question about a failed save and an exit code other than 0 each fail.

**Corrected 2026-12-22:** What endurance measures. Since a close every two minutes would hide a leak, the 20 minutes are two runs beside each other: one is never closed and is measured, the other is closed and started again and has to find its puzzle each time. Private bytes, kernel handles, GDI objects and USER objects are each the median of five looks, and at the end none is more than 2 percent, or two handles, above its value after five minutes; less is no fault. Frame time is that of 200 whole repaints, asked for by the test and waited for. Its lowest tenth is compared, because another program's load only ever adds, and may be 10 percent above that after five minutes, which is what two measurements of an unchanged program differ by on this machine.

**Corrected 2026-12-22:** The planted leak. `soak-leak.exe` is the same program with one allocation of 4 KiB for each frame that is never freed, and `soak-handle.exe` with one event handle for each save. Two minutes of `tools/soak.py` have to fail for each with the name of what grew, and pass for the program itself. Both are test builds that `tools/package.py` refuses.

**Corrected 2026-12-22:** Start and memory. `tools/measure.py` starts the released program 20 times, with a kept puzzle in half of them, and takes the time from the call that creates the process until the visible window has painted its first frame and answers. The slowest but one is under 300 ms. Ten seconds later private working set and private bytes are both under 40 MB, at 100 percent and at 300. While it stands still with the clock hidden it uses no processor time in ten seconds that Windows can measure. `docs/performance.md` has each number with the commit, Windows, processor and memory of the machine, and the command. The program is not made slower by a wait for a puzzle: the stock fills after the first frame.

**Corrected 2026-12-22:** Notices. `tools/package.py` has a table of who made what is in the program: Selenium UI (SIL Open Font License 1.1), Impossible Symbols and the measures of WinUI (MIT), Impossible SDK (MIT), Unicode data (Unicode License 3), and the compiler's runtime where it is linked (Apache 2.0 with the LLVM exception). Each object in `objects.json` and each file that `#embed` or a resource takes in has to have a line of that table, so what is added later without a notice fails the archive. `licenses/` in the archive has the texts as their makers wrote them, taken from this repository and the pinned SDK. `SOURCE.txt` says where the source of just this program is, with both commits, as the GPL asks.

**Corrected 2026-12-22:** The archive. `build/Sudoku-<version>-windows-x64.zip` has one folder `Sudoku` with `Sudoku.exe`, `LICENSE.txt`, `README.txt`, `SOURCE.txt`, `CHANGELOG.txt` and `licenses/`, in a fixed order, with one fixed time and no field of the machine. It is made from a commit: a dirty folder is refused. Two builds from two clean clones in two folders give the same archive, byte for byte, and its SHA-256 stands beside it. A changed byte, a missing notice, a test build, a version that differs from `CHANGELOG.md` and a program whose import check fails are each refused.

**Corrected 2026-12-22:** Version and icon. `app.json` is where the version is written. `CMakeLists.txt` makes from it a resource with name, version, copyright and licence, and with the icon of the window at 16, 20, 24, 32, 40, 48, 64 and 256 pixels, drawn by the function that draws the window's own, so that Explorer, Start and the taskbar show what the title bar shows. The version is 0.9.0: complete, and not yet looked at by the operator. §27 makes it 1.0.0, and publishing it is the operator's act.

**Corrected 2026-12-22:** A clean Windows. A job of `.github/workflows/archive.yml` gets the archive alone, without source, SDK or build tools, on a new Windows of GitHub. It unpacks it with Windows' own tool into a folder with a space and a letter that is not English, starts it, plays a square with real mouse and keyboard, closes it, starts it again, finds the square, closes it and deletes the folder. Before and after, the files under the person's profile and the registry of the person are listed: the kept file and its lock in the program's own folder are the only ones that are new, save for what Windows itself writes down of any program that is started, which the test lists by name and proves by starting another program. The same is done from a folder that cannot be written to.

**Corrected 2026-12-22:** README. `tools/pictures.py` makes `docs/pictures/` with the capture program from states of the design, and `--check` fails when a picture is not what the program draws today. The README says what Sudoku does, how to get it, what it keeps and where, and that it sends nothing. Each feature in its list names a section of this TODO that is verified, in a comment that the test reads, so that none is promised that is not there.

**Corrected 2026-12-22:** After the plan review. One record for each archive. `docs/releases/<version>.md` has the source commit, the SDK commit, the SHA-256 of the archive and of the program, and the numbers of endurance, start and memory. It is written by the tools and committed after the commit that it names, so it lies in the repository and not beside the download. `tools/package.py --check` passes only when nothing that goes into the program or the archive has changed since the commit that is named, and when a new build of that commit has the same two digests; a stale record or another program fails. `docs/performance.md` explains the numbers and points to the record. What `README.txt` tells a person to compare the archive with is that page of the repository, and the clean Windows compares it before anything is unpacked. An archive that was replaced together with a checksum beside it fails there.

**Corrected 2026-12-22:** After the plan review. No one's puzzle is touched. Soak, measure and the clean run give each program they start its own new folder as `LOCALAPPDATA` and as `USERPROFILE`, and ask the running program's environment and the file that it holds open before the first input. Is either not in that folder, the tool stops the program and fails. A kept file of the person who runs the tool has the same bytes and the same time after it; a test starts with one planted there.

**Corrected 2026-12-22:** After the plan review. What the archive is made of. `tools/package.py` does not take a program that lies about: it clones the named commit and the pinned SDK into a new folder, builds there and packs what came out. An older program in `build/`, valid in itself, and a test program with the right name do not get in, and a test plants both. The archive is written beside its place under another name, read again, unpacked and compared, and then takes the place of the old one in one step. A full disk, a short write, a destination that another program holds and a stop at any of these steps leave the archive that was there and an exit code other than 0; the record is written last.

**Corrected 2026-12-22:** After the plan review. Controls of endurance. The base is the value after a quarter of the run, five minutes of 20 or 45 seconds of three. The three programs of the control run three minutes with the same seed, at least 1,000 frames and 100 saves each, and the same limits: the program itself passes, the one that leaks memory fails by private bytes alone and the one that leaks handles by kernel handles alone.

**Corrected 2026-12-22:** After the plan review. What the random run has done is seen. `tools/soak.py` has the list of the operations, of which each has the condition that shows that it happened, read by UI Automation as §23 has it: a digit that stands in its square, a dialog with its title, a level in the button of the row, a page that is as large as asked for. Before the random part each operation is done once in a fixed order, and at the end each has happened at least ten times; one that did not is a failure with its name. The state in which is measured is confirmed in the same way. The second run changes a square before each close, and after the start that square and the number that are left are as before. A program that ignores input and one that begins afresh are given to the test, and both fail.

**Corrected 2026-12-22:** After the plan review. Start with a slow puzzle. §22 lets the window wait up to 300 ms for the kept puzzle and opens with an empty page when that is not enough. The limit of start is therefore two numbers: the window has painted and answers within 300 ms, whatever is kept, so the wait of §22 becomes at most 150 ms from the start of the process, and the kept puzzle stands on the page within two seconds. Half of the 20 starts have a valid kept puzzle of the kind that takes longest to check, found by timing all fixtures of §8 and §5. That the stock begins to fill after the first frame is read from the order in which the live window tells of both.

**Corrected 2026-12-22:** After the plan review. The icon comes from Impossible Brand, as `identity/README.md` says: the resource is `identity/icon.ico`, and `identity/icon-256.png` and `identity/icon-64.png` are what the sizes 256 and 64 are compared with, pixel by pixel, after both are read out of the built program by Windows. The other sizes in that file are read for their dimensions and are not empty. The window's own icon is drawn from the same 64 pixels. Name, version, copyright and licence are each read from the program and compared. **Corrected 2026-12-23:** The icons have a repository of their own now, Impossible Icons, and the same bytes come from there.

**Corrected 2026-12-22:** After the plan review. Whose notices. The list is that of the shipping program alone: the linker's own map of `Sudoku.exe` says which objects and which members of a library went into it, and what each takes in by `#embed` or as a resource comes from the compiler's dependency file. Test programs are not in it. An object that no line of the table owns fails, which a test proves with one that it adds. Each text in `licenses/` has the SHA-256 of the original in the repository or the pinned SDK.

**Corrected 2026-12-22:** After the plan review. Source for whoever has the program. `SOURCE.txt` has for Sudoku and for Impossible SDK an address that gives the source of exactly that commit without an account, the one command that builds the program from both, and the digest that comes out. `tools/package.py --check` fetches both addresses without credentials and fails when one is not there, so the archive cannot be released from a commit that was not pushed or from a repository that nobody else can read.

**Corrected 2026-12-22:** After the plan review. The clean Windows is Windows 11 itself. The test machine of Impossible SDK, `ui-test-win11`, is a Windows 11 for x64 without a network, which `tools/winvm/vm.ps1` takes back to its clean state before each run and which runs one command on its own desktop. `tests/clean_windows.py` on this machine gives it three files: the archive, the digest from the record and `tests/clean_windows.ps1`, which uses only what Windows brings. There is no checkout, SDK or tool there that could supply anything, and the script lists what the program has loaded: itself and files of Windows. A machine that another run holds is asked again; it is never taken from it. The workflow `archive.yml` is not made.

**Corrected 2026-12-22:** After the plan review. What the clean Windows compares. Before and after, the script has for the profile, the public and the program folders each file with its length and SHA-256, and for the registry of the person each key with its values. New, changed and missing ones are all told. What Windows itself does when any program starts is learned there by the same steps with Notepad and named in the output. A new file, an overwritten one, a removed one and a changed value are planted, and each has to be found. The folder of the program is compared too before it is deleted: running it has changed nothing in it.

**Corrected 2026-12-22:** After the plan review. What a person reads. `README.txt` in the archive is made from the README. The test reads it out of the archive and finds how to unpack it, how to compare the digest, that Windows will say that the publisher is unknown, where the puzzle is kept, that a read-only folder is enough, that nothing is sent, how to remove program and puzzle, and the address of the source. The path of the kept file in it is the one that the program used in the clean Windows.

**Corrected 2026-12-22:** `README.md`, `tools/pictures.py` and `docs/pictures/` are made in §32, which the operator asked for early. This section keeps the archive's `README.txt` and the last look at both when all is built.

**Corrected 2026-12-22:** After the plan review. Version 1.0.0 has its place: an item of §27 sets it after the operator's approval, and makes archive, record and checks again.

**Corrected 2026-12-23:** What the sections before it took over. `tools/measure.py` and its limits of start, memory and rest are §29's: this section runs them on the program of the archive and puts the numbers in its record. `tests/leak.c`, `soak-leak.exe` and `soak-handle.exe` are not made. The control of `tools/soak.py` copies §29's `planted.exe` as `planted-memory.exe` and `planted-handle.exe`, which lose 4 KB and one handle with each frame, and `tools/package.py` refuses that program as a test build. `README.md` and its pictures are §32's, so what is left here is that `tools/pictures.py --check` passes and that `README.txt` is made from them.

**Corrected 2026-12-23:** Which file a running program holds is nothing that Windows tells another program. So `tools/drive.py` gives each program its own new folder as `LOCALAPPDATA` and `USERPROFILE`, waits until the kept file or its lock is in that folder, and sends no input before. A file that does not come there in time stops the program and fails the run. The wait for a kept puzzle in `src/main.c`, 300 ms today, becomes 150 ms.

**Corrected 2026-12-23:** After the plan review of the replan. The order, with two commits. First everything that goes into the archive is finished and committed: version, icon, `CHANGELOG.md`, notices, tools and the text of `README.txt`. That commit is the source. Then `tools/package.py` makes the archive from it, `tools/soak.py`, `tools/measure.py` and `tests/clean_windows.py` run on the program that they take out of that archive, and each writes its numbers with the SHA-256 of the program that it ran. `tools/package.py --record` joins them to `docs/releases/<version>.md`, refuses numbers of any other program, and that page alone is the second commit. `--check` runs after it.

**Corrected 2026-12-23:** After the plan review of the replan. Archive and checksum change together. Both are written into a new folder beside `build/release/`, read again, and that folder takes the place of the old one in one step, as `tools/pictures.py` does it for the pictures. A full disk, a file that another program holds and an end at each step leave the old pair or the new pair, never one of each, and the next run succeeds. A record that names another digest than the pair in `build/release/` fails `--check` by name.

**Corrected 2026-12-23:** After the plan review of the replan. Whose puzzle a program uses is seen by its lock. A scenario has one new folder, and all its starts share it. Before each start nobody holds `puzzle.sdk.lock` in it, or the tool stops. After the start the lock can no longer be opened, and after the end it can again, so it is this process that uses this folder. Only then is input sent. After a restart the clues, the changed square and the numbers that are left are those from before the close. The person's own file has the same bytes and time at the end.

**Corrected 2026-12-27:** `src/store_file.c` acquires and releases `im_file_lock` per open and save transaction so overlapping writers in `tests/test_storage.py` work without deadlock, and `src/` does not change here. Live isolation ownership is therefore proved by checking `puzzle.sdk.lock` is free and removing any stale free lock before launch, verifying the live process PEB `LOCALAPPDATA` and `USERPROFILE` match the isolated folder before input, verifying this launch freshly creates `puzzle.sdk.lock` (and `puzzle.sdk` on fresh starts) inside the isolated folder and leaves the lock free on close, and a live Windows contention test that holds the isolated `puzzle.sdk.lock` exclusively before launch to prove `Sudoku.exe` blocks on that exact lock until released.

**Corrected 2026-12-23:** After the plan review of the replan. The published source is built. `tools/package.py --check` fetches the source of both commits without credentials, from the two addresses in `SOURCE.txt`, compares the commit that each names, runs the one documented command on what it fetched, and compares the SHA-256 of that program with the one in the archive. A wrong commit of either and a source with a changed byte each fail.

**Corrected 2026-12-23:** After the plan review of the replan. The wait of 150 ms for a kept puzzle belongs to §29, which measures the start before this section begins. Nothing in `src/` changes here.

**Corrected 2026-12-23:** After the plan review of the replan. One contract for the controls, in place of the two-minute one above. `tools/soak.py --control` runs three minutes each, with one seed: `Sudoku.exe`, and copies of `planted.exe`, which `CMakeLists.txt` builds in §29 from `tests/planted.c` and which reads its fault from the name of its file. The base is the value after 45 seconds. Each run has at least 1,000 frames and 100 saves. `Sudoku.exe` passes, `planted-memory.exe` fails by private bytes alone, `planted-handle.exe` by kernel handles alone, and `planted-seldom.exe`, of which one frame in eight is 60 ms late, by its frame time alone.

**Corrected 2026-12-23:** After the plan review of the replan. Frames that are late now and then. Beside the lowest tenth, the 95th percentile of the 200 repaints of each look is held to 50 ms, as §29 does it for inputs: up to three rounds, and a computer on which a ready thread waits longer than 10 ms at the median gives "not measured" and exit code 2, which is no pass.

**Corrected 2026-12-23:** After the plan review of the replan. A finished archive is no download yet. The row "A release to download" in the README names §26 and §27, so it says "Not yet" until the operator has published it, and the README links to no file before that. `README.txt` tells how to compare the digest with the page of the repository that the operator's release names. It is made from the source commit and holds nothing that a later stamp changes.

**Phase:** 3
**Needs:** display-session
**Surface:** no
**Threat model:** Windows 11 on x64 through the pinned SDK; hours of use with any order of keys, mouse, menus and sizes; a program that is stopped at any moment; an archive that was changed on its way; an archive that was replaced together with its checksum; a full disk, a short write, a file that another program holds and a stop while the archive is made; an old or foreign program in the build folder; a folder that is read-only or has any name; the kept puzzle of whoever runs the tools; other programs that use the machine while it is measured.

**Build order:**

1. Give the program its version and icon. Done when: the version read from `Sudoku.exe` is that of `app.json`.
2. Run it long and measure it. Done when: `docs/performance.md` has the numbers of the commit.
3. Pack it. Done when: a clean Windows runs it and is as before.

- [x] Set the version in `app.json`, make the resource with version and icon from `identity/icon.ico` in `CMakeLists.txt` and `tools/make_resource.py`, and write `CHANGELOG.md`. Done when: `tests/test_package.py` reads name and version from the built program with Windows' own function and they equal `app.json` and the newest entry of `CHANGELOG.md`, so do copyright and licence, the icon has the pixels of `identity/`, and a changed `app.json` changes the program. Cheaper substitute: 0.0.0.
- [x] Drive the program with random input for 20 real minutes in `tools/soak.py`, apart from `prove.py`. Done when: memory, handles and frame time stay in the limits above, each operation has been seen to happen, the second run finds its puzzle after each start, and both planted leaks, ignored input and a lost puzzle are found by name. Cheaper substitute: a minute.
- [x] Measure start, memory and rest in `tools/measure.py`. Done when: each is in its limit, also with the slowest kept puzzle, and in the record of the archive with commit and machine, and a program that waits 300 ms before its first frame fails. Cheaper substitute: a guess.
- [x] Pack program, licence and notices in `tools/package.py`. Done when: two clean clones give the same bytes, `--check` passes on the record, and each fault named above is refused by a test in `tests/test_package.py`. Cheaper substitute: a link.
- [x] Unpack, run and remove it on a clean Windows 11 with `tests/clean_windows.py` and `tests/clean_windows.ps1`. Done when: the run passes for the archive of the record, only the kept file and its lock are left, and each planted change is found. Cheaper substitute: the developer's machine.
- [x] Bring the README and pictures of §32 to the finished program and make `README.txt` of the archive from them. Done when: `tools/pictures.py --check` passes, each feature that the README names is a verified section, sections §17 to §25 among them, and `README.txt` in the archive has all that is named above. Cheaper substitute: the README as §30 left it.
- [ ] Commit: `release: endurance, notices and archive`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .`, `python3 tools/soak.py`, `python3 tools/measure.py`, `python3 tools/package.py`, `python3 tools/pictures.py --check` and `python3 tests/clean_windows.py` exit 0 on one commit, and `python3 tools/package.py --check` on the commit of its record.

## 27. The operator's look

The design was approved by eye, so the program is looked at too. No other section waits for this one.

**Design feedback from §14:** Keep the SPEC lock ring in both themes. The approved light screenshot omits it. Consider updating that screenshot, adding a second lock cue, naming Escape in the footer, fixing the progress bar width between modes and increasing remaining counts from 11 to 12 px. Keep the approved layout, labels and type until the operator decides.

**Design feedback from §15 to §25:** What the design checks found and the approved design has too, for the owner to accept or to change in a new round of the design. Grid: the clue that causes a clash has no cue of its own, the chosen square is hard to see when it clashes, a colour turns muddy under the highlight of the same digit, notes are small, and the progress bar counts the givens. Messages: a reason names the digit one step before "Show digit", one mistake is told as "The first", an error looks like a hint, and a finished board keeps its marks. Pause: the button keeps its two bars, the tools look usable and the foot still names a square. Own puzzle: the level stays in the header, nothing says that a puzzle can be pasted, and Start is orange before 17 numbers. Dialogs: the smoke ends under the title bar, a new puzzle is not named, best and average share one column, the theme's description takes three lines, the settings have no groups, and the message for a newer file has no link. Large windows and text: captions and symbols stay small beside larger digits, and 120 px stand empty at the largest size. Contrast themes: box lines and frames are close in weight. Everything stays as approved until the owner decides, because "A change of look needs the operator".

**Design feedback from §11:** The approved progress bar counts occupied squares including clues. Consider whether to count player entries instead, strengthen the unfilled track and align the two footer labels with the board edges. Keep the approved calculation, track and 2 px inset unless the operator changes the contract.

**Phase:** 99
**Needs:** operator
**Surface:** yes
**Fidelity:** `design/SPEC.md` "What is decided" and "Acceptance", `design/frames/`, `design/layout.json`.
**Job:** judge it as its user will.
**Treatment:** Impossible UI controls from the SDK; own drawing only where the contract shows it.
**Chrome:** the SDK's Windows 11 window; nothing of it is drawn here.
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order; theme, contrast, scale and focus change at any moment; another program holds the clipboard or the files.

**Build order:**

1. Show every state from the archive. Done when: the operator has used it.
2. File what comes of it. Done when: each remark has an owner.

- [ ] Show the program from the archive on the operator's own screen. Done when: `docs/operator-look.md` has Approved or a remark for each state, in the operator's words. Cheaper substitute: a recording.
- [ ] Listen to one puzzle with Narrator, from the start to the end by hints and entries, a menu, the calendar and Settings. Done when: `docs/operator-look.md` has Approved or a remark on what was said, too much or too little. Cheaper substitute: the recorded notifications of §23.
- [ ] File each remark as a section with `add-todo`. Done when: `docs/operator-look.md` names the section beside each. Cheaper substitute: a note.
- [ ] Set version 1.0.0 in `app.json` and `CHANGELOG.md` after the operator's Approved, and make archive and record again. Done when: the checkpoint of §26 passes for the commit and `docs/releases/1.0.0.md` names it. Cheaper substitute: the archive that was looked at under another name.
- [ ] Commit: `docs: the operator's look`

**Test checkpoint:** `python3 scripts/todo-graph.py validate` exits 0 with each remark of `docs/operator-look.md` owned by a section.

## 28. Drawing only what changed

> **Started:** 2026-12-25T04:40:42Z

A hover, a press or a tick of the clock draws its own part of the window, not all of it.

**Current state, measured 2026-12-22:** The program asks for its whole window after every change (`im_window_invalidate` in `src/main.c`). At 150 percent, 675 by 984 pixels, on a computer that was 57 to 65 percent busy, a whole frame takes 23 ms, and a press or a move to its picture 26 to 28 ms at the median and at most 39 ms, but for one click of 67 ms. A press that comes after 120 quick moves takes up to 62 ms, because each frame that is drawn on the way holds it up. The operator found Calculator slow for the same reason on 2026-12-22. A hover without a button was not measured: the private desktop has no real pointer, so Windows ends it at once. **Corrected 2026-12-24:** The section also answers the apps lane's Heliograph request 1798015428774518-c450b3, to adopt SDK commit 8a4589b77903a2ba00a62b12b8ff2f167b656181 or a newer one: its faster drawing and `limits` belong here, the readme, the website and the family rows to §31. The request is closed when both are stamped.

**Rules:** `src/window.c` knows the box of each part that it draws. What an event changes gives the boxes of what was there and of what is there now, with ring, shadow and stroke, and only these go to `im_window_invalidate_rects`. A frame draws only inside `canvas->dirty_rects`, and its pixels are the same as those of a whole frame: the background is the window's own gradient at that place. A new size, scale, theme, contrast or text size, a page that scrolls, a menu, a calendar and a dialog that open or close, a grid that is hidden or replaced, and a surface whose old pixels are gone each ask for all of it. When in doubt it is all of it.

**Corrected 2026-12-23:** After the plan review. The program compares the last picture that it drew without a fault with what the window shows now, part by part: 81 squares, the ring, the message, the tip, the menu, the calendar, the dialog and each button, each with its box and a number made of all that it is drawn from. What differs is asked for, with the box of then and the box of now. So changes before one frame add up, whatever came in between, and a change that was undone again asks for nothing. More than 16 boxes become fewer and larger ones, and a frame that has to draw all of it does so.

**Corrected 2026-12-23:** After the plan review. A frame that fails does not close the game any more. Each part is drawn aside and reaches the window only when all parts have succeeded, so the window keeps its last picture. All of it is tried again after 50 ms, and then after twice as long each time. The sixth failure in a row, after a second and a half, ends the program as before, and that saves the game first. The squares begin anew within the frame when memory is refused once.

**Corrected 2026-12-23:** After the plan review. A tick of the timer is compared like an event: it moves the time, the held digit, the tip, the menu's opening and the clock on, and then asks for what differs. The test holds a digit until it locks, waits for a tip and lets the clock go on, each without an event.

**Corrected 2026-12-23:** After the plan review. Windows can take one box and refuse another. Then all of the window is asked for. When that is refused too, a frame is asked for that draws all of it, and when that is refused, the program ends as with any window that it cannot draw. The test refuses each of the three.

**Corrected 2026-12-23:** After the plan review. The ground of the window counts as one part of all of it: activation, backdrop, transparency, theme, every colour of a contrast theme, size, scale and size of text. The walk changes each of them, and goes through all four contrast themes.

**Corrected 2026-12-23:** After the plan review. The picture to compare with is drawn whole from the same state at the same moment, with squares of its own, so that neither helps the other. The parts are drawn into a window that has a colour of its own everywhere, so that a pixel drawn beside them shows. The walk plays digits, notes, colours, undo, redo, hint, check, lock, pause, settings and one's own puzzle by mouse, pen, touch and keys, and says so when it has met one of the twelve kinds of page less than three times.

**Corrected 2026-12-23:** After the plan review. The test counts the pixels that are asked for after a hover, a press, a digit and a tick of the clock, and the memory that the parts are drawn and kept in, which is that of their own pixels. Drawing or copying the whole window for a part fails it.

**Corrected 2026-12-23:** After the plan review. The comparison is a program of its own, `part-tests`, which `tests/test_window.py` runs four times: at 100, 150 and 300 percent, and at 125 percent in contrast. So the build, `prove.py` and the checkpoint run it, and its three planted faults run with it each time. The window's own events are step 25 of `tests/live_window.c`, which `tests.test_store_file` runs on both screens and after the window was minimised.

**Corrected 2026-12-23:** After the plan review. The times come from `tools/latency.py`, which drives the released program with the SDK's own measuring window (`tools/program_limits.py`): Windows' message goes in, and the window says when the next picture after it was shown. So a hover is measured without a real pointer. It takes 40 hovers, presses, moves off a held key and clicks, and 20 presses that come after 120 moves 4 ms apart, at the size of 150 percent. An input without a picture is a failure and not a missing number. It exits 1 when a 95th percentile is over 50 ms in three rounds in a row, and 2 when it could not measure. That needs the SDK's commit that has this measure, so this section takes it over.

**Phase:** 3
**Needs:** display-session
**Surface:** no
**Threat model:** Windows 11 on x64 through the pinned SDK; mixed DPI from 100 to 300 percent; pointer, pen, touch and keyboard events in any order and faster than frames; several changes before one frame; a frame that fails half way; a window that was covered, minimised or moved to another screen; theme, contrast, text size, scale and focus change at any moment.

**Build order:**

1. Compare a part with the whole. Done when: the comparison fails for a box that is too small.
2. Ask for parts. Done when: the comparison passes for every change.
3. Measure. Done when: the numbers are in `docs/performance.md`.

- [x] Compare in `tests/part_tests.c` the frame drawn in parts with a whole frame after each step of a random walk of 2,000 events over page, message, menu, calendar, dialogs, pause and scrolling, at 100, 150 and 300 percent and in a contrast theme. Done when: every pixel is equal, and a box that is one pixel too small, a forgotten old box and a forgotten ring each fail. Cheaper substitute: three pictures.
- [x] Give the boxes of what changed from `src/window.c` and `src/grid.c` to `im_window_invalidate_rects` in `src/main.c`. Done when: a hover on a key asks for the two keys, a digit for its square and what depends on it, and a tick of the clock for the clock, as the test counts. Cheaper substitute: the whole window.
- [x] Draw only inside `canvas->dirty_rects` in `render` of `src/window.c`. Done when: a hover draws less than a tenth of the pixels of a whole frame, counted by the test. Cheaper substitute: a clip around whole work.
- [x] Ask for the whole window after the changes named in the rules and after a frame that failed. Done when: `tests/live_window.c` moves the window to the other scale, covers it, minimises it and lets a frame fail, and the next picture is that of a whole frame each time. Cheaper substitute: whatever Windows asks for.
- [x] Measure press, move, click and a press after 120 quick moves to their picture at 150 percent. Done when: each is under 50 ms at the 95th percentile, and `docs/performance.md` has the numbers beside those above. Cheaper substitute: the time of `render` alone.
- [x] Commit: `window: draw only what changed`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .`, `python3 tools/check_native.py`, `python3 -m unittest tests.test_window.Window.test_parts` and `python3 tools/latency.py` exit 0, and `tests/part_tests.c` fails when one box is made a pixel smaller.

> **Verified:** 2026-12-25 | §28 | 7a47ac91e9c48dbb862ddcb84d61c6bd1225f116
> **Review:** `docs/reviews/d01-t01-s28.json`

## 29. Speed and resource limits

> **Started:** 2026-12-25T15:26Z

Operator's decision, 2026-12-22 20:44: "Speed tests and low resource usage tests should be build into all Impossible repos." A slow or greedy program fails its tests here, in every run and not only before a release.

**Whose it is:** Impossible SDK owns the shared check in `tools/app_build.py`, which reads the limits of a program from its `app.json`. This section gives Sudoku its limits and what only Sudoku knows: the inputs and where their picture appears. When the pinned SDK has no such check yet, it is added there with `tools/contribute.py`, after a look at its work list, and not written a second time here. §26 keeps the long run and the record of the archive; its measurements use the same `tools/measure.py` and the same limits.

**Limits:** Hover, press and key to picture 50 ms at 150 percent. Start to the first picture 300 ms, which is the limit of §26 and stricter than the 500 ms proposed for all programs. No processor time in ten idle seconds with the clock hidden. Private memory, kernel handles, GDI and USER objects after 1,000 actions what they were after 100, or two handles more. The size of `Sudoku.exe` and its private memory as measured when this is built, plus a tenth. A limit is only made larger with a measurement and a reason in `docs/performance.md`.

**A busy computer:** Work is counted where a time would blur: pixels drawn, frames and allocations for each input. A time is the lowest tenth of its runs, because another program only ever adds, and a computer that is too busy to tell gives "not measured" and an exit code of its own, never a pass.

**Corrected 2026-12-23:** After the plan review. The SDK has its shared check now (`tools/program_limits.py`, run by `tools/app_build.py` after the tests), and §28 takes that commit over with the limits in `app.json`. So this section adds what the shared check does not hold: the slow tail of the times, the start, the two kinds of memory, the work that each input asks for, and the proof that each fault is noticed. The shared check runs in Windows and from WSL, where it starts Windows' own Python, and its exit code is that of the build in both.

**Corrected 2026-12-23:** After the plan review. The lowest tenth of a time is not used for inputs. `tools/latency.py` of §28 holds the 95th percentile of 40 inputs, and of 20 presses after 120 quick moves, under 50 ms. It takes up to three rounds. A computer is too busy to judge when a thread that is ready waits longer than 10 ms for the processor at the median, which does not depend on the program. A program that is late in one of eight frames has to fail.

**Corrected 2026-12-23:** After the plan review. The start is that of §26: `tools/measure.py` comes here from there. Of twenty starts, half with a kept puzzle, the slowest but one is under 300 ms until the first picture that answers. A puzzle that is slow to read is there two seconds later. Ten seconds after the start private bytes and private working set are each under 40 MB, at 100 and at 300 percent. Each of these fails by its own name.

**Corrected 2026-12-23:** After the plan review. Every program that is measured starts with an empty folder as its LOCALAPPDATA. The tool looks for the kept file in that folder first and refuses to send any input when it is not there. `tests/test_measure.py` compares bytes and time of the file of whoever runs the tests before and after a run that passes, one that fails and one that is stopped half way.

**Corrected 2026-12-23:** After the plan review. A limit is a whole number in milliseconds, kilobytes or pieces, as its name says. The SDK refuses a missing one, an unknown name, a number that is negative or no whole number, one above what all programs hold without its reason beside it, and one of size or memory that is more than twice what the program takes. `tests/test_measure.py` tries each of these with the `app.json` of Sudoku. No run writes a limit.

**Corrected 2026-12-23:** After the plan review. The program that is measured is the one that the build has just linked from `app.json` and checked. A program with a window that is in neither `app.json` nor marked as an aid of the tests stops the build. `tools/latency.py` and `tools/measure.py` compare the SHA-256 of what they start with that of the build's own list and refuse a stale or renamed one, unless a test names its planted program.

**Corrected 2026-12-23:** After the plan review. There are three ends: 0 for within the limits, 1 for a limit that is passed, with its name, and 2 for not measured. A window that does not open, an input without an answer from the window, a measurement that takes too long, output that stops half way and a busy computer are each 2. A test for a planted fault asks for 1 and for the name of its limit, so 2 never counts as a fault that was found. No real pointer is used, so a private desktop without one is no obstacle.

**Corrected 2026-12-23:** After the plan review. The leaking programs are made here and §26 uses them: `tests/leak.c` is the same program that loses 4 KB, one event handle, one drawing object or one window object with each frame, by the name that it is built with. The actions are the SDK's: 100, then 900 at a time, each a hover, a press and a key, with a rest before each look. Growth of 256 KB, four handles or a single object that goes on is a fault.

**Corrected 2026-12-23:** After the plan review. `tests/part_tests.c` counts for a hover, a press, a digit, a menu that opens and a tick of the clock the pixels, the frames and the allocations, each from a page that has come to rest, and compares them with a number for each. One frame, one allocation or a tenth of the pixels more fails for each of them alone. Delays are planted in one kind of input at a time. The ten idle seconds begin once the stock of puzzles is full and no frame is asked for, with the clock hidden.

**Corrected 2026-12-23:** From the plan review of §26. The wait for a kept puzzle in `src/main.c`, 300 ms since §22, becomes 150 ms here, because the start is measured here first: the window has painted and answers within 300 ms with the slowest kept puzzle too. The tests of §22 for a puzzle that is slow to read, and for a close while it is read, pass with it and leave the file as it was.

**Corrected 2026-12-25:** Against pinned SDK `f21a5a462`: `app.json` holds `first_picture_ms: 500` for hosted CI while `tools/measure.py` enforces the 300 ms slowest-but-one-of-20 start limit; `tests/part_tests.c` holds the per-input frame, pixel, and allocation ceilings because `app_json.py` refuses unknown keys in `app.json["limits"]`; and `tests/planted.c` implements all planted faults (`start`, `seldom`, `heavy`, `memory`, `handle`, `window`, `restless`, `hover`, `press`, `key`, `move`, `click`) selected by `argv[0]` suffix, while a raw GDI leak cannot be planted in a Tier 2 app and is proved in SDK `tests/test_program_limits.py`.

**Phase:** 3
**Needs:** display-session
**Surface:** no
**Threat model:** Windows 11 on x64 through the pinned SDK; other programs that use the computer while it is measured; a missing, misspelt or absurd limit; a test build in place of the program; a private desktop without a real pointer; the kept puzzle of whoever runs the tests.

**Build order:**

1. Write the limits. Done when: a missing one fails the build.
2. Measure against them. Done when: the program passes and each planted fault fails.

- [x] Put the limits in `app.json` in the form that the SDK's check reads. Done when: `python3 ../SDK/tools/app_build.py .` reads each, and a missing, a misspelt and a negative one are refused by name. Cheaper substitute: numbers in a script.
- [x] Name the inputs and their pictures for the check in `tools/measure.py`: a key under the pointer, a pressed digit, a digit typed into a square, a menu that opens. Done when: each picture is seen in the pixels of the released program's window at 150 percent, on a desktop whose real pointer can hover for the first. Cheaper substitute: the time of an event without its picture.
- [x] Count pixels, frames and allocations for each of these inputs in `tests/part_tests.c`. Done when: the counts are in `app.json` and one whole frame too many fails. Cheaper substitute: times alone.
- [x] Compare memory, handles and objects after 100 and after 1,000 actions in `tools/measure.py`. Done when: they are within the limits, and the leaking programs of §26 fail by the name of what grew. Cheaper substitute: one look at the end.
- [x] Prove the check with planted faults in `tests/test_measure.py`: a wait of 60 ms before a frame, a wait of 300 ms before the first, a timer that never rests, a program that is a fifth larger and a leak of one handle for each action. Done when: each fails with the name of its limit. Cheaper substitute: a check that only passes.
- [x] Run it with every test run of `python3 ../SDK/tools/app_build.py .`. Done when: the run without a private desktop or on a computer that is too busy says "not measured" with an exit code other than 0, and `docs/performance.md` explains each number. Cheaper substitute: a run by hand.
- [x] Commit: `tests: speed and resource limits`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 with every limit measured, and exits with another code for each planted fault of `tests/test_measure.py`.

> **Verified:** 2026-12-26 | §29 | 16201489244545aefbd8ef6ab1dc4247090e40fb
> **Review:** `docs/reviews/d01-t01-s29.json`

## 30. README, pictures and docs

> **Started:** 2026-12-22T23:44Z

**Corrected 2026-12-23:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-22T23:33Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s30-chain2.md`.

**Corrected 2026-12-23:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-22T20:04Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s30-chain1.md`.

Operator's request, 2026-12-22 20:53: "For Sudoku, Minesweeper, Calculator, and Screensavers, give their repos the premium treatment like SDK, Fonts, Brand, and OS. Update the README, add branding, add badges, add screenshots, complete the docs, etc."

**What was there on 2026-12-22:** `README.md` had the build, the design and the licence. It had no banner, badge or picture and said nothing of what Sudoku does. There were no docs for a player, the GitHub page had a description and no address or topics, and there is no release.

**Corrected 2026-12-23:** README, the four guides, three scenes in both themes, both banners, `tools/pictures.py`, `tools/readme.py` and `tests/test_readme.py` are on `main` and were reviewed in the two kept chains. What the second plan review asks for beyond that is in the paragraphs dated 2026-12-23.

**Rules:** The README follows the order and look of the SDK's: banner for light and dark, badges, links to the family, status, pictures, what works today, build, docs and licence. It names only what is on `main` and proved, and says that there is no release yet. Pictures come from the capture build of the real program in both themes, never from `design/frames/`, and each has alternative text. The banner is drawn by Impossible Brand from the program's identity; it is asked for by `helio`, and the README has the icon and the name until it comes. Counts, version and commit are computed or left out, never typed. Each section that changes what a player sees or does changes the docs and pictures with it.

**Corrected 2026-12-22, after the plan review:** What the guide says of keys and gestures is compared with what the program does. `window-tests.exe --keys` sends each virtual key, alone and with Shift, Ctrl and Alt, and each gesture of mouse, touch and pen to the page, both menus, the calendar and the question through the program's own routing, and prints each that does something with its command. `tests/test_readme.py` holds the tables of `docs/playing.md` against that list: a key that is missing, one that does nothing and one with the words of another each fail.

**Corrected 2026-12-22, after the plan review:** A claim is tied to its section twice. Each row of "What works today?" names its sections, and `tools/readme.py` writes its state from the Implementation Order; each part of a guide names its section in a comment, and it has to be verified. A list in `tests/test_readme.py` says which section delivers which claim, so a claim with the wrong finished section, one without a section and one of an open section each fail. A picture has its section there too: no scene of an open section is made or shown.

**Corrected 2026-12-22, after the plan review:** `docs/files.md` tells the kept puzzle `puzzle.sdk` from the copies `puzzle.sdk.damaged` and `puzzle.sdk.damaged.1` and so on, says that Sudoku has to be closed first, and that the puzzle, its history, settings and statistics are gone afterwards. **Corrected 2026-12-23:** It names `puzzle.sdk`, `puzzle.sdk.lock`, `puzzle.sdk.damaged`, those with only a number after it, and what begins with `puzzle.sdk.imtx-` and ends with `.part`, which an interrupted write leaves, and nothing else. The folder goes only when it is empty: a player or another tool may keep files in it. `test_removal` of `tests/storage/transactions.py` does what the guide says, in a folder with damaged copies, half a write and six files with names like these that are not Sudoku's, which stay as they are, and finds a clean first start after it. The guide names the third cause of a refused start too, a folder that Sudoku cannot use, and `test_window_startup_failure` does what it says then.

**Corrected 2026-12-22, after the plan review:** Pictures are drawn by the program from the puzzles that `tests/capture.c` holds and nothing of the machine. The check compares each pixel with a new drawing and refuses a PNG with any chunk beside the picture itself; a planted text and a planted pixel fail. They are made whole in a folder beside `docs/pictures/` that takes its place at the end: a capture that fails, a full disk and an end in between leave the last whole set, and the next run succeeds. **Corrected 2026-12-23:** So do an exchange that is refused, an end right after it, and an old set that another program holds: either set is whole, and what is left over goes with a later run.

**Corrected 2026-12-22, after the plan review:** `tests/test_readme.py` works without a network. `tools/readme.py --live` does what needs one: GitHub renders the README and the guides, and a browser shows them in the light and the dark theme at 320 and 1280 wide, where nothing is wider than the page, each picture has loaded and has words of its own, and the headings go down one step at a time. It opens each outside link, each badge and each part of a page that a link names. **Corrected 2026-12-23, after the third plan review:** It looks at each page at the commit that is meant, never at `main`, so a push in between changes nothing. Each outside link has its whole title in `tools/readme.py` and each page of this repository its file and commit, so an error page that answers 200 and an address that leads to another one fail, and a badge has to say what its words say. Each picture is the one that the browser took in that theme (`currentSrc`), and has to be the file of that commit for that scene and theme, with the words of that scene. An answer over 20 MB, or one without an end after 60 seconds, is "cannot verify". Under Linux the browser tests need Playwright and fail without it. What cannot be reached is told as "cannot verify" with an exit code of its own and never as passed. A dead address, a badge that is no picture and a part that is not there fail in the test through a server of its own. **Corrected 2026-12-23:** Chromium is given the page that was fetched and says its title, which has to be equal to the whole title. A page whose title it cannot say is "cannot verify".

**Corrected 2026-12-22, after the plan review:** The address of the GitHub page belongs to §31, which sets it and reads it back once the site answers. Here it is empty, and `tools/readme.py --github` says so. That command reads the page, sets description and topics from the one place that has them, reads them back, and fails by name when GitHub refuses or keeps only a part. **Corrected 2026-12-23:** A topic too many goes, an address that this project has not set is left alone, told, and no success, and a run after a change that was kept in part finishes it. When GitHub does not answer within a minute the page is read again before anything else is said.

**Corrected 2026-12-23, after the second plan review:** Each picture and the banner have their words in `tools/readme.py`, and each page that shows one says exactly these. Words of another picture, general ones and none fail in `tests/test_readme.py`.

**Corrected 2026-12-23, after the second plan review:** The command of `docs/building.md` runs in a clean clone in WSL, and by Python of Windows in one on a Windows drive, before the stamp, and leaves `build/linux/Sudoku.exe` and `build/windows/Sudoku.exe`, and `tests/test_readme.py` holds its commands, options, folders and the places of the program against the tools.

**Phase:** 2
**Needs:** display-session
**Surface:** no
**Threat model:** a picture or a sentence that is older than the program; a promise of something that is not built; a link that is dead; a reader with a dark or a light page, on a phone or with a screen reader; a picture that shows a person's folder, name or file; a guide that has a player delete what is not Sudoku's, or more than they meant; a capture, a write or a full disk that ends in between and leaves half a set; a file that another program holds; GitHub that refuses, keeps a part or does not answer; an outside page that is gone, slow or answers with something else than it should.

**Build order:**

1. Make the pictures. Done when: the check fails for an old one.
2. Write README and docs. Done when: every link and claim is checked.
3. Set the GitHub page. Done when: it says what the README says.

- [x] Make `docs/pictures/` with `tools/pictures.py` from the capture build, in both themes. Done when: `tools/pictures.py --check` passes, and fails for a picture that the program no longer draws. Cheaper substitute: the design's frames.
- [x] Ask lane `impossible/brand` for a light and a dark banner and put them in `identity/`. Done when: `README.md` shows them by theme, or the icon and name while the request is open. Cheaper substitute: a banner drawn here.
- [x] Write `README.md` in the order above. Done when: it has working badges, the family's links, status, two pictures, what works today, build, docs and licence, and each feature names its verified section in a comment that `tests/test_readme.py` reads. Cheaper substitute: a list of plans.
- [x] Write `docs/playing.md` with what Sudoku does, each key, pointer, touch and pen action, hints and checking. Done when: `tests/test_readme.py` finds each key that `src/keys.c` and `src/play.c` take in it, and none that is not there. Cheaper substitute: a list of digits.
- [x] Write `docs/files.md` with where the puzzle is kept, what is in it, that nothing is sent, and how to remove it. Done when: the path is the one that `src/store_file.c` uses, as the test reads it, and `test_removal` follows the steps and leaves a stranger's file alone. Cheaper substitute: the folder's name.
- [x] Write `docs/accessibility.md` and `docs/building.md`, the first with what works and what does not yet. Done when: the commands of the second pass in a clean clone, and the first names §23 to §25 as open until they are verified. Cheaper substitute: a promise.
- [x] Check links, headings, alternative text and claims in `tests/test_readme.py`. Done when: a dead file link, a missing or wrong alternative text and a feature of an open section each fail. Cheaper substitute: a look.
- [x] Set description, topics and address of the GitHub page with `gh repo edit`. Done when: `gh repo view --json description,homepageUrl,repositoryTopics` gives those that `tools/readme.py` has, and an empty address until §31 has set one in `tools/readme.py`. Cheaper substitute: the description of today.
- [ ] Commit: `docs: README, pictures and docs`

**Test checkpoint:** `python3 -m unittest tests.test_readme` and `python3 tools/pictures.py --check` exit 0, no test of the browser or the pictures is skipped in WSL, and each planted fault above fails. `bosun run -- python3 -m unittest tests.test_store_file` exits 0, and `test_removal` is in it. In clean clones, one after the other through `bosun run`: `python3 ../SDK/tools/app_build.py .` in WSL, `python ..\SDK\tools\app_build.py .` in Windows, and `python3 ../SDK/tools/prove.py .` exit 0. After the push `python3 tools/readme.py --live` exits 0 for that commit; exit 3 means not looked at, and the section stays open.

> **Withdrawn:** 2026-12-23 | Replaced by §32, the same work: it is done and on main, and the operator has not cancelled it. The second replan of §30 was reviewed on the wrong commit and its replans are spent, so it cannot be stamped. Decided by the watcher on 2026-12-23.

## 31. Website and drift

> **Started:** 2026-12-27T19:16Z

**Corrected 2026-12-27:** re-planned with `todo-graph.py replan`; the build first began at 2026-12-27T05:59Z; its review chain is kept as `docs/reviews/01-sudoku/D01-T01-s31-chain1.md`.

**Corrected 2026-12-27:** The pinned SDK (`f21a5a46`, `tools/new_app.py:102-131`) consolidates both jobs (`repair` and `site`) into one `.github/workflows/site.yml` file with `site: needs: repair` so scheduled repairs publish immediately with `GITHUB_TOKEN`, while preserving every authority boundary: default read-only permissions, minimal per-job permissions, `repair` gated on `main` only and never `pull_request`, zero inline `steps:`, calling only the two SDK reusable workflows.

**Corrected 2026-12-27:** Under the pinned SDK (`039ba2e995509e225c1699ed88171bd79b054a6c`), `program-repair.yml` (`pin` job) runs on `windows-latest`, builds `Sudoku-capture.exe`, and regenerates and commits stale `docs/screenshots` alongside generated `README.md` parts once the full Windows proof passes (never altering human prose outside `<!-- page:* -->`); GitHub metadata drift and dead prose links still go into one issue. `.github/workflows/site.yml` pins both reusable workflows to the exact commit in `sdk.json` (`@<commit>`) and runs `site` under `if: ${{ !cancelled() }}` so an unavailable live site (e.g. HTTP 503) never blocks scheduled republication.

**Corrected 2026-12-27:** Re-planned item 6 after chain 1 (`docs/reviews/01-sudoku/D01-T01-s31-chain1.md`) to align the reciprocal-link criterion with pinned SDK `tools/program_pages.py` `shown(members, kind="family")` and external repository ownership: `impossibleos.co`, `iodine.impossibleos.co`, `calculator.impossibleos.co`, and `minesweeper.impossibleos.co` do not list `kind == "program"` sites; `brand.impossibleos.co` and `fonts.impossibleos.co` are external repositories notified via `helio ask` (`impossible/brand` `1798398922578428-0dd070` to update its `rizonesoft/Sudoku` link to `https://sudoku.impossibleos.co/`, and `impossible/fonts` `1798398923438125-b7289d` to republish its footer from `site/family.json`); `https://sdk.impossibleos.co/family.json`, `https://sdk.impossibleos.co/docs/family.html`, and rebuilt sibling sites `icons`, `cursors`, `wallpapers`, `sounds`, and `screensavers` link `https://sudoku.impossibleos.co/`. `Site.test_live` must also run the full Playwright reader journey (home, all 4 guides, return link, light/dark/system theme persistence, 320px reflow, and script-free walk) directly against `https://sudoku.impossibleos.co/` and verify both live SDK backlinks over HTTPS.

Operator's request, 2026-12-22 20:53: "We should create GitHub Pages for each and make sure the existing pages are correct, up to date, and properly interlinked. Give each a subdomain" and "For all of this, implement drift detection and automatic repair."

**What is there:** GitHub Pages is on for this repository with the build type workflow, and `sudoku.impossibleos.co` is claimed and points to it. Nothing is published there.

**Whose it is:** Impossible SDK owns the kit: template, family list, checks and repair, run through the pin. This section gives the kit the facts, words and pictures of Sudoku and publishes. When the pinned SDK has no kit yet, it is looked for on the SDK's work list and main and added there with `tools/contribute.py`, not written here a second time. The look of the page is the kit's, so `design/SPEC.md` does not rule it.

**Corrected 2026-12-23:** After the plan review. The kit is in the SDK: `tools/program_pages.py`, `tools/program_site.py`, `tools/program_repair.py`, and the reusable workflows `program-site.yml` and `program-repair.yml`. `sdk.json` names a commit that has them before anything else is done here, and §28 brings one. Sudoku gives its facts as `page` in `app.json` and its guides as `docs/guide/`. What the kit lacks is added to the kit.

**Corrected 2026-12-23:** After the plan review. A repair writes beside the old file and then puts it in its place. It commits only `README.md`, and only when the parts between the marks changed. It begins again from the new `main` when a push came between, and two repairs wait for each other. `tests/test_site.py` stops it half way, fills its disk, holds the file open and pushes a newer commit in between, and finds the old file or the right one, and never a part of one.

**Corrected 2026-12-23:** After the plan review. The family list comes with the pinned commit of the SDK and is not fetched while a page is made, so a list that is wrong today cannot reach the site. The kit checks its form and its addresses and refuses a list that fails. A newer list comes with a newer pin, once the build passes with it. The test plants a list that is cut off, one with an unsafe address and one without Sudoku. The links back from the others are looked at on their live pages.

**Corrected 2026-12-23:** After the plan review. Sites are published one after the other and from what `main` is at that moment. GitHub changes the site as a whole, so a publication that stops half way leaves the one before. Afterwards every live file is compared with the built one, and a difference that stays for ten minutes makes the run red. The daily run builds and publishes again whether or not a file changed, so an old or missing live file is right by the next day. An order to publish an older commit ends with the newest one.

**Corrected 2026-12-23:** After the plan review. The build compares only what is in the repository: parts, pictures, links and guides. The live address and the GitHub page are compared after publishing and once a day. So a change that is not yet published never stops the build that would publish it, and the first publication needs no site before it.

**Corrected 2026-12-23:** After the plan review. Each kind of drift has its answer. A generated part of the README is written again and committed. A live file is published again. The pictures, the description, the topics and the address of the GitHub page, and prose with a dead link go into one issue with the command that puts them right, since the token may not change the page and GitHub's Linux cannot run the program. The issue is brought up to date and is closed when nothing is left. A second run changes nothing.

**Corrected 2026-12-23:** After the plan review. The repository's own two workflow files only call those of the kit. They give read rights as a rule, `pages` and `id-token` to the job that publishes, and `contents` and `issues` to the one that repairs, which runs on `main` alone and never for a pull request. `tests/test_site.py` reads both files and refuses any other right, any other event and any step of their own.

**Corrected 2026-12-23:** After the plan review. The test gives the kit a script, a frame, a picture from another host, a `javascript:` link and a path out of the folder in a guide, in the README and in `app.json`. Each is refused or shown as text. Then it reads every built page of Sudoku and finds no address of another host in anything that a page loads.

**Corrected 2026-12-23:** After the plan review. The GitHub page gets its address, description and topics with `tools/readme.py --github`, which sets them and reads them back, once the site has answered. The test changes each of the three in a copy of GitHub's answer, and each is named.

**Corrected 2026-12-23:** After the plan review. The way of a reader is walked on the built site and again on the live one: from the home page to each of the four guides and back, to the build guide while nothing is released, to the source, to the other programs, and through light, dark and the system's theme, which is still chosen on the next page. The home page shows Sudoku's own name, line and pictures. Each guide has the text of its Markdown file.

**Corrected 2026-12-23:** After the plan review. The kit's own check of every page runs on Sudoku's site: names, headings, texts for pictures, order and visibility of the focus, contrast in light, dark and forced colours, and 320 pixels without a sideways scroll. The walk above is done once more with scripts switched off.

**Corrected 2026-12-23:** After the plan review. `tests/test_site.py` is written here. The real thing is proved besides, and its addresses go into the review file: a run that published, a planted change of a generated part that the repair committed, prose that it left alone, one issue that opened and closed, the live files byte for byte, and the links to and from the other programs.

**Phase:** 2
**Needs:** none
**Surface:** no
**Threat model:** a site older than `main`; a family list that cannot be fetched or is wrong; a publish that stops half way; a repair that would overwrite someone's prose; a workflow token with more rights than it needs; a script or a picture from elsewhere on the page; a reader on a phone, with keyboard alone, with a screen reader or without scripts.

**Build order:**

1. Give the kit its facts. Done when: the site is built from `app.json`, README and docs.
2. Publish. Done when: the live site is the built one.
3. Find drift and repair it. Done when: planted drift is repaired or named.

- [x] Give `app.json` the line, topics, address, highlights and pictures that the kit reads. Done when: the kit's build passes, and fails for a missing one. Cheaper substitute: facts typed into a page.
- [x] Build home page and docs from `README.md` and `docs/` with the kit. Done when: light, dark, phone, keyboard, social card, sitemap and 404 pass the kit's own checks. Cheaper substitute: one page.
- [x] Publish with `.github/workflows/site.yml` on a push to `main`. Done when: `https://sudoku.impossibleos.co/` gives the built files byte for byte, over HTTPS. Cheaper substitute: the github.io address.
- [x] Run the kit's drift check in the build and in GitHub's. Done when: a changed generated part of the README, an old picture, a dead link, another description on GitHub and a changed live file each fail by name. Cheaper substitute: a check of links.
- [x] Repair on a schedule with the kit's workflow. Done when: planted drift of a generated part is committed and published again without a hand, prose is left as it was and becomes an issue, and a family list that cannot be fetched leaves the last good one. Cheaper substitute: a mail.
- [x] Tell lanes `impossible/apps`, `impossible/brand` and `impossible/watcher` that the address answers. Done when: the SDK family list (`https://sdk.impossibleos.co/family.json`) has `https://sudoku.impossibleos.co/`, Sudoku's site links every `kind == "family"` member shown by the kit, `https://sdk.impossibleos.co/docs/family.html` and sibling sites rebuilt from it link back to `https://sudoku.impossibleos.co/`, and follow-up requests are sent to external lanes whose program lists have not yet republished it. Cheaper substitute: links from here alone.
- [x] Set the address of the GitHub page with `gh repo edit` after the site has answered. Done when: `gh repo view --json homepageUrl` gives `https://sudoku.impossibleos.co/`, and `tools/readme.py --github` asks for it from then on. Cheaper substitute: a line in the README.
- [ ] Commit: `site: sudoku.impossibleos.co`

**Test checkpoint:** `python3 -m unittest tests.test_site` runs the drift check of the pinned SDK's kit on this repository and its live address and exits 0, and each planted drift fails by name.

## 32. README, pictures and docs, reviewed whole

> **Started:** 2026-12-23T05:53Z

Operator's request, 2026-12-22 20:53: "For Sudoku, Minesweeper, Calculator, and Screensavers, give their repos the premium treatment like SDK, Fonts, Brand, and OS. Update the README, add branding, add badges, add screenshots, complete the docs, etc."

**What this is:** the work of §30, which is built, on `main` and tested, with a chain of reviews that can end in a stamp. The second replan of §30 was committed at 2b19191 together with other files and its plan was reviewed one commit later, so `stamp` refuses it, and its replans are spent. Nothing is built anew. Every pass runs in full over the finished work, and what a pass finds is repaired.

**What there is:** `README.md`, the four guides in `docs/`, six pictures and `docs/claims.json`, both banners in `identity/`, `tools/pictures.py`, `tools/readme.py`, `window-tests.exe --keys` from `tests/key_list.c`, `test_removal` in `tests/storage/transactions.py` and `tests/test_readme.py`. They came between 66534b2 and 4b50ea8, among commits of other sections. Their earlier reviews are `docs/reviews/01-sudoku/D01-T01-s30.md` with its two kept chains, which are the history of this section. What those reviews asked for is built and stands below as it is now.

**Rules:** The README follows the order and look of the SDK's: banner for light and dark, badges, links to the family, status, pictures, what works today, build, docs and licence. It names only what is on `main` and proved, and says that there is no release yet. Pictures come from the capture build of the real program in both themes, never from `design/frames/`, and each has alternative text. The banner is drawn by Impossible Brand from the program's identity; it is asked for by `helio`, and the README has the icon and the name until it comes. Counts, version and commit are computed or left out, never typed. Each section that changes what a player sees or does changes the docs and pictures with it.

What the guide says of keys and gestures is compared with what the program does. `window-tests.exe --keys` sends each virtual key, alone and with Shift, Ctrl and Alt, and each gesture of mouse, touch and pen to the page, both menus, the calendar and the question through the program's own routing, and prints each that does something with its command. `tests/test_readme.py` holds the tables of `docs/playing.md` against that list: a key that is missing, one that does nothing and one with the words of another each fail.

A claim is tied to its section twice. Each row of "What works today?" names its sections, and `tools/readme.py` writes its state from the Implementation Order; each part of a guide names its section in a comment, and it has to be verified. A list in `tests/test_readme.py` says which section delivers which claim, so a claim with the wrong finished section, one without a section and one of an open section each fail. A picture has its section there too: no scene of an open section is made or shown.

`docs/files.md` tells the kept puzzle `puzzle.sdk` from the copies `puzzle.sdk.damaged` and `puzzle.sdk.damaged.1` and so on, says that Sudoku has to be closed first, and that the puzzle, its history, settings and statistics are gone afterwards. It names `puzzle.sdk`, `puzzle.sdk.lock`, `puzzle.sdk.damaged`, those with only a number after it, and what begins with `puzzle.sdk.imtx-` and ends with `.part`, which an interrupted write leaves, and nothing else. The folder goes only when it is empty: a player or another tool may keep files in it. `test_removal` of `tests/storage/transactions.py` does what the guide says, in a folder with damaged copies, half a write and six files with names like these that are not Sudoku's, which stay as they are, and finds a clean first start after it. The guide names the third cause of a refused start too, a folder that Sudoku cannot use, and `test_window_startup_failure` does what it says then.

Pictures are drawn by the program from the puzzles that `tests/capture.c` holds and nothing of the machine. The check compares each pixel with a new drawing and refuses a PNG with any chunk beside the picture itself; a planted text and a planted pixel fail. They are made whole in a folder beside `docs/pictures/` that takes its place at the end: a capture that fails, a full disk and an end in between leave the last whole set, and the next run succeeds. So do an exchange that is refused, an end right after it, and an old set that another program holds: either set is whole, and what is left over goes with a later run.

`tests/test_readme.py` works without a network. `tools/readme.py --live` does what needs one: GitHub renders the README and the guides, and a browser shows them in the light and the dark theme at 320 and 1280 wide, where nothing is wider than the page, each picture has loaded and has words of its own, and the headings go down one step at a time. It opens each outside link, each badge and each part of a page that a link names. It looks at each page at the commit that is meant, never at `main`, so a push in between changes nothing. Each outside link has its whole title in `tools/readme.py` and each page of this repository its file and commit, so an error page that answers 200 and an address that leads to another one fail, and a badge has to say what its words say. Each picture is the one that the browser took in that theme (`currentSrc`), and has to be the file of that commit for that scene and theme, with the words of that scene. An answer over 20 MB, or one without an end after 60 seconds, is "cannot verify". Under Linux the browser tests need Playwright and fail without it. What cannot be reached is told as "cannot verify" with an exit code of its own and never as passed. A dead address, a badge that is no picture and a part that is not there fail in the test through a server of its own. Chromium is given the page that was fetched and says its title, which has to be equal to the whole title. A page whose title it cannot say is "cannot verify".

The address of the GitHub page belongs to §31, which sets it and reads it back once the site answers. Here it is empty, and `tools/readme.py --github` says so. That command reads the page, sets description and topics from the one place that has them, reads them back, and fails by name when GitHub refuses or keeps only a part. A topic too many goes, an address that this project has not set is left alone, told, and no success, and a run after a change that was kept in part finishes it. When GitHub does not answer within a minute the page is read again before anything else is said.

Each picture and the banner have their words in `tools/readme.py`, and each page that shows one says exactly these. Words of another picture, general ones and none fail in `tests/test_readme.py`.

The command of `docs/building.md` runs in a clean clone in WSL, and by Python of Windows in one on a Windows drive, before the stamp, and leaves `build/linux/Sudoku.exe` and `build/windows/Sudoku.exe`, and `tests/test_readme.py` holds its commands, options, folders and the places of the program against the tools.

**Corrected 2026-12-23, after the plan review:** The files that removal names are exactly those that Sudoku can write: `puzzle.sdk`, `puzzle.sdk.lock`, `puzzle.sdk.damaged`, `puzzle.sdk.damaged.1` to `puzzle.sdk.damaged.9999` with no zero in front, and `puzzle.sdk.imtx-` with 8, 16 and 8 small hexadecimal digits, a dash between them, and `.part`. The guide shows such a name and says that no other one goes. `test_removal` makes the temporary file by ending a real write, and puts `puzzle.sdk.imtx-notes.part`, `puzzle.sdk.damaged.10000`, `puzzle.sdk.damaged.01` and a name with one digit too many beside it; each stays as it is, byte for byte.

**Corrected 2026-12-23, after the plan review:** There are two rules, since the two kinds of page say different things. `README.md` says what Sudoku can do for a person who looks at it, so a sentence there rests on verified sections alone, as its table does. The guides say how the program on `main` works, and are held against that program key by key, so a part of theirs can name a section whose steps are all done and whose reviews still run. Then `tools/readme.py` writes a line at the top of that guide that names each such section and says that it is still in review, and takes the line away with the stamp. A test has a section that is built and not stamped: the README may not speak of it, the guide may, and a guide without the line fails.

**Corrected 2026-12-23, after the plan review:** The guide tells what happens after Start: that a puzzle is made while the window waits, that Windows may give no date, that no puzzle could be made and that a puzzle could not be saved, each with its words, that Try again and Cancel are the answers, that nothing else can be pressed meanwhile, and that the old puzzle stays until the new one is saved. `window-tests.exe --keys` lists the keys and gestures of the waiting dialog and of one with Try again too, and the tables of the guide are held against them.

**Corrected 2026-12-23, after the plan review:** New puzzle after the puzzle of the day or one of your own gives an Easy one, and the guide says so. Pausing by itself needs a clock that runs: nothing happens before the first entry and after the last. `tests/flow_tests.c` has each of these states, and the guide has a sentence for each, which `docs/claims.json` ties to its section.

**Corrected 2026-12-23, after the plan review:** What the browser saw is kept by page, theme and width. A picture that is missing at 320 alone, or at 1280 alone, is named with its width.

**Corrected 2026-12-23, after the plan review:** A page in the browser has a limit of its own for everything that it loads and for its whole time, from the first request to the last look. Above either it is "cannot verify". The test has a page that sends without an end, one that is too large and one whose script loads for ever, for the pages and for the parts.

**Corrected 2026-12-23, after the plan review:** `docs/building.md` names what the tests of the pages need, with the commands that install it: Playwright with its Chromium, Pillow and NumPy. They are run once in a new Python environment with a new folder for browsers, and `python3 -m unittest tests.test_readme` passes there.

**Phase:** 2
**Needs:** display-session
**Surface:** no
**Threat model:** a picture or a sentence that is older than the program; a promise of something that is not built; a link that is dead; a reader with a dark or a light page, on a phone or with a screen reader; a picture that shows a person's folder, name or file; a guide that has a player delete what is not Sudoku's, or more than they meant; a capture, a write or a full disk that ends in between and leaves half a set; a file that another program holds; GitHub that refuses, keeps a part or does not answer; an outside page that is gone, slow or answers with something else than it should.

**Build order:**

1. Make the pictures. Done when: the check fails for an old one.
2. Write README and docs. Done when: every link and claim is checked.
3. Set the GitHub page. Done when: it says what the README says.

- [x] Make `docs/pictures/` with `tools/pictures.py` from the capture build, in both themes. Done when: `tools/pictures.py --check` passes, and fails for a picture that the program no longer draws. Cheaper substitute: the design's frames.
- [x] Ask lane `impossible/brand` for a light and a dark banner and put them in `identity/`. Done when: `README.md` shows them by theme, or the icon and name while the request is open. Cheaper substitute: a banner drawn here.
- [x] Write `README.md` in the order above. Done when: it has working badges, the family's links, status, two pictures, what works today, build, docs and licence, and each feature names its verified section in a comment that `tests/test_readme.py` reads. Cheaper substitute: a list of plans.
- [x] Write `docs/playing.md` with what Sudoku does, each key, pointer, touch and pen action, hints and checking. Done when: `tests/test_readme.py` finds each key that `src/keys.c` and `src/play.c` take in it, and none that is not there. Cheaper substitute: a list of digits.
- [x] Write `docs/files.md` with where the puzzle is kept, what is in it, that nothing is sent, and how to remove it. Done when: the path is the one that `src/store_file.c` uses, as the test reads it, and `test_removal` follows the steps and leaves a stranger's file alone. Cheaper substitute: the folder's name.
- [x] Write `docs/accessibility.md` and `docs/building.md`, the first with what works and what does not yet. Done when: the commands of the second pass in a clean clone, and the first names §23 to §25 as open until they are verified. Cheaper substitute: a promise.
- [x] Check links, headings, alternative text and claims in `tests/test_readme.py`. Done when: a dead file link, a missing or wrong alternative text and a feature of an open section each fail. Cheaper substitute: a look.
- [x] Set description, topics and address of the GitHub page with `gh repo edit`. Done when: `gh repo view --json description,homepageUrl,repositoryTopics` gives those that `tools/readme.py` has, and an empty address until §31 has set one in `tools/readme.py`. Cheaper substitute: the description of today.
- [x] Commit: `docs: README, pictures and docs, reviewed whole`

**Test checkpoint:** `python3 -m unittest tests.test_readme` and `python3 tools/pictures.py --check` exit 0, no test of the browser or the pictures is skipped in WSL, and each planted fault above fails. `bosun run -- python3 -m unittest tests.test_store_file` exits 0, and `test_removal` is in it. In clean clones, one after the other through `bosun run`: `python3 ../SDK/tools/app_build.py .` in WSL, `python ..\SDK\tools\app_build.py .` in Windows, and `python3 ../SDK/tools/prove.py .` exit 0. After the push `python3 tools/readme.py --live` exits 0 for that commit; exit 3 means not looked at, and the section stays open.

> **Verified:** 2026-12-23 | §32 | b7d59b43d02ef339925dcd4cdfb638f3d43ec501
> **Review:** `docs/reviews/d01-t01-s32.json`

## 33. Comparative responsiveness against HoDoKu

Compare Sudoku's Windows input-to-picture p95 latency against HoDoKu 2.2.0 under matched conditions for square selection, digit entry, and rapid pointer movement, verifying lower p95 latency and no graphical discrepancies.

**Phase:** 99
**Needs:** operator
**Surface:** no
**Threat model:** Windows 11 on x64 running the released Sudoku executable beside an operator-installed third-party HoDoKu 2.2.0 Java build on the same machine, read-only timing capture with no changes to Sudoku's production rendering.

**Build order:**

1. Install HoDoKu 2.2.0 on Windows and capture matched selection, digit-entry, and rapid-pointer-movement latencies at 150 percent. Done when: raw timings for both programs are recorded side by side.
2. Record the matched comparison in `docs/performance.md`. Done when: `docs/performance.md` lists matched median and p95 numbers for both programs.

- [ ] Install HoDoKu 2.2.0 on Windows and measure selection, digit entry, and rapid pointer movement at 150 percent under the same host conditions as `tools/latency.py`. Done when: raw timings for both programs are recorded side by side. Cheaper substitute: estimating from source.
- [ ] Confirm Sudoku achieves lower p95 latency than HoDoKu on all three interactions with no graphical discrepancies, and record the results in `docs/performance.md`. Done when: `docs/performance.md` lists matched median and p95 numbers for both programs. Cheaper substitute: citing Sudoku timings alone.
- [ ] Commit: `docs: record HoDoKu comparative responsiveness benchmark`

**Test checkpoint:** `python3 scripts/todo-graph.py validate` and `python3 tools/readme.py --check` exit 0 with matched numbers recorded in `docs/performance.md`.

## Verification

- A puzzle of each level is solved by pointer, by touch and by keyboard.
- `python3 tools/check_native.py` passes for every state.
- `python3 scripts/todo-graph.py validate` and `python3 scripts/todo-graph.py plan --check` pass.

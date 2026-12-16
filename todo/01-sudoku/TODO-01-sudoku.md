---
schema_version: 1
id: sudoku
domain: 01-sudoku
status: active
title: "TODO-01 -- Sudoku"
---

# TODO-01 -- Sudoku

> **Goal:** Puzzles with exactly one solution, graded by the reasoning they need, and hints that explain themselves.

> **Current state:** Measured 2026-11-23. The repository holds only the template program. Nothing here waits for Impossible OS.

## Inputs

- Impossible SDK `docs/specs/2026-11-23-interface-and-apps-design.md`: where a feature belongs.
- `sdk.json` pins the shared Impossible UI implementation.
- [Approved Sudoku contract](../../design/SPEC.md), [interactive preview](../../design/sudoku.html) and [state references](../../design/frames/).


## Outcome

- Every puzzle has one solution and its stated grade.
- Every hint names its reason and the squares it comes from.


**Adjacency:** all=not-applicable (keeps only its own settings or saved game, owned by its own section)

**Adjacency rationale:** Nothing else is recorded.

## Implementation Order

| Order | Section | Deliverable | Depends On | Status |
| ----- | ------- | ----------- | ---------- | ------ |
| 1 | §1 | Solver | -- | [ ] |
| 2 | §2 | Human techniques | §1 | [ ] |
| 3 | §3 | Generator and grades | §2 | [ ] |
| 4 | §4 | Windows 11 window and Sudoku grid pixel parity | §3 | [ ] |
| 5 | §5 | Settings and restored Sudoku state | §4 | [ ] |

## 1. Solver

Exact solving and counting of solutions, fast, with a budget.

**Phase:** 1
**Needs:** none
**Surface:** no

**Build order:**

1. Write `engine/solve.c`. Done when: a known hard set is solved
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [ ] Solve by constraint propagation and search in `engine/solve.c`. Done when: a set of 10,000 published hard puzzles is solved within its node budget. Cheaper substitute: plain search.
- [ ] Count up to two solutions. Done when: puzzles with none, one and many are told apart. Cheaper substitute: the first solution.
- [ ] Refuse an impossible grid with the squares that clash. Done when: the table passes. Cheaper substitute: a plain no.
- [ ] Commit: `engine: solver`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

## 2. Human techniques

The reasoning steps people use, each with its proof, from singles to chains.

**Phase:** 1
**Needs:** none
**Surface:** no

**Build order:**

1. Write `engine/techniques.c`. Done when: every step agrees with the solver
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [ ] Write singles, pairs, pointing and boxes in `engine/techniques.c`. Done when: no step ever removes a right number over 100,000 grids. Cheaper substitute: singles only.
- [ ] Write fish, wings and short chains. Done when: the same test passes. Cheaper substitute: fish only.
- [ ] Return each step with its reason and its squares. Done when: a test rebuilds the conclusion from the squares alone. Cheaper substitute: a name.
- [ ] Commit: `engine: human techniques`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

## 3. Generator and grades

Puzzles from a seed, with symmetry, one solution and a grade from the hardest step needed.

**Phase:** 1
**Needs:** none
**Surface:** no

**Build order:**

1. Write `engine/make.c`. Done when: every made puzzle has one solution
2. Cover it in `tests/engine_tests.c`. Done when: the checks fail on a planted fault.

- [ ] Make puzzles from a seed in `engine/make.c`. Done when: 10,000 puzzles have exactly one solution. Cheaper substitute: removing at random.
- [ ] Grade by the hardest step that is needed. Done when: a puzzle graded easy is solved with easy steps alone. Cheaper substitute: counting clues.
- [ ] Reach a wanted grade within a budget or say so. Done when: each grade is reached for 100 seeds. Cheaper substitute: the nearest grade, silently.
- [ ] Commit: `engine: generator and grades`

**Test checkpoint:** `python3 ../SDK/tools/app_build.py .` exits 0 and the new tests fail when their production change is reverted.

## 4. Windows 11 window and Sudoku grid pixel parity

Enter, note, check and undo, by pointer, touch and keyboard, with hints that show their reason.

**Phase:** 2
**Needs:** windows-host, display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` Grid and controls, Interaction and recovery and Pixel acceptance, `design/frames/playing-dark.png` and companion states.
**Job:** Solve by touch, pointer or keyboard and reveal only the requested hint step.
**Treatment:** Preserve approved Sudoku controls, Selenium UI and SDK symbols inside the SDK window.
**Chrome:** SDK Windows 11 window per `design/SPEC.md` Windows 11 window contract. Retain approved app controls.

**Build order:**

1. Write `src/main.c`. Done when: a recorded game gives the expected frames
2. Walk it by keyboard alone. Done when: the walk in `tests/` passes.

3. Integrate the delivered SDK title bar. Done when: the client, caption and assembled window pass the Windows 11 window contract in `design/SPEC.md`.

- [ ] Adopt the verified SDK D05 T01 §27 delivery in `sdk.json` and the window host per `design/SPEC.md`. Done when: one SDK caption owns every window, the approved app controls retain their design and the theme actions clear drag and system buttons at every tested DPI. Cheaper substitute: a preview title drawn inside the client.
- [ ] Test the Windows 11 window contract in `tools/check_frames.py` per `design/SPEC.md`. Done when: independently referenced client, chrome and assembled captures pass, a shifted seam or duplicate caption fails and native resize, focus, caption commands and DPI changes work. Cheaper substitute: checking content only.
- [ ] Draw the grid, notes and highlights in `src/grid.c`. Done when: reference frames match at 100 to 300 percent. Cheaper substitute: numbers only.
- [ ] Enter numbers and notes with undo. Done when: a random script matches a plain model. Cheaper substitute: no notes.
- [ ] Show a hint in steps: where, why, what. Done when: the three steps are read back by the test. Cheaper substitute: filling it in.
- [ ] Raise the program from tier 0 to tier 1 in `app.json` and `CMakeLists.txt` with the first window call. Done when: the build's measured tier equals the declared one. The SDK refuses a program that declares more than it uses (2026-12-16).
- [ ] Verify the approved preview via `python3 design/check_preview.py` per `design/SPEC.md` Pixel acceptance. Done when: all 11 SDK symbols and 20 browser fixtures match. Cheaper substitute: a single screenshot.
- [ ] Wire `src/grid.c` per `design/SPEC.md` Grid and controls. Done when: fixed clues, selection, matching digits, errors, peer notes, erase, undo, redo, focus and the progress count survive identical keyboard, touch and pointer walks. Cheaper substitute: digits only.
- [ ] Exercise the clock and dialogs in `src/main.c` per `design/SPEC.md` Interaction and recovery. Done when: pause hides the grid, resume preserves time, replacement can be cancelled, and completion and undo change clock state correctly. Cheaper substitute: a continuously running clock.
- [ ] Implement native fixture comparisons in `tools/check_frames.py` per `design/SPEC.md` Pixel acceptance. Done when: all 20 assembled targets match the committed candidate and missing, wrong-size and single-pixel mutations fail with evidence. Cheaper substitute: browser-only verification.
- [ ] Commit: `sudoku: the grid`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted. Run `python3 tools/check_frames.py --actual build/native-frames` against fresh native captures and require zero differences per `design/SPEC.md`.

## 5. Settings and restored Sudoku state

The puzzle in progress, times and choices is kept between runs in the user's folder, safely.

**Phase:** 2
**Needs:** windows-host, display-session
**Surface:** yes
**Fidelity:** `design/SPEC.md` Grid and controls, Interaction and recovery and Pixel acceptance, `design/frames/notes-light.png` and companion states.
**Job:** Resume the same puzzle with its notes, clock and preferences intact.
**Treatment:** Preserve approved Sudoku controls, Selenium UI and SDK symbols inside the SDK window.
**Chrome:** SDK Windows 11 window per `design/SPEC.md` Windows 11 window contract. Retain approved app controls.

**Build order:**

1. Write `src/store.c`. Done when: a restart brings it back
2. Walk it by keyboard alone. Done when: the walk in `tests/` passes.

- [ ] Save with a version and a checksum in `src/store.c`. Done when: killing the program at any moment leaves the old or the new file. Cheaper substitute: writing in place.
- [ ] Set a damaged file aside and start. Done when: every cut-off prefix of the file starts cleanly. Cheaper substitute: deleting it.
- [ ] Show the settings and their effect at once. Done when: each setting has a test that reads it back. Cheaper substitute: a restart to apply.
- [ ] Restore both themes and the Playing and Notes fixtures in `src/store.c` per `design/SPEC.md` Interaction and recovery. Done when: restart preserves puzzle, entries, notes, grade, focus, elapsed time and preferences, and reset or a clean profile restores no demo data. Cheaper substitute: saving digits alone.
- [ ] Commit: `settings and what is kept`

**Test checkpoint:** `python3 ../SDK/tools/prove.py .` exits 0 after the commit and the new tests fail when their production change is reverted. Run `python3 tools/check_frames.py --actual build/native-frames` against fresh native captures and require zero differences per `design/SPEC.md`.

## Verification

- A puzzle of each grade is solved by following hints alone on Windows.
- `python3 scripts/todo-graph.py validate` and `python3 scripts/todo-graph.py plan --check` pass.

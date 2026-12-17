## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: codex
- Writer model: gpt-6.3-astra
- Run: 2026-12-17T07:11:26Z
- Candidate: d5a90d582dda868b7af8ecc83acb9e463952b193
- Effort: medium
- Lenses: plan
- Lines: 22
- Digest: 8e3294a82f87c818

1. **P1.** The normal application can still exit without showing a window. §11 lines 426, 432 and 435 need to wire `src/main.c`, `src/window.c` and CMake into a normal interactive launch, distinguish capture from ordinary startup, handle window creation and drawing failures, and test launch, repaint, close and failure exits. Path: A player launches Sudoku without arguments. Evidence: traced `src/main.c:5-9` returns `engine_version()` after font initialization. `CMakeLists.txt:5-8` has no window implementation. The pinned SDK's `include/impossible/window.h:106-119,156-169` exposes failure states the section never handles. A capture-only implementation can satisfy the proposed checks.

2. **P1.** The footer contract incorrectly specifies four texts and omits the calculation behind the progress display. §11 line 431 must require all five modes, their precedence, selected coordinates, filled-square progress, remaining-square count and the distinct own-puzzle count. Test changes through entry, erase, notes, lock, undo, redo and completion, including an incorrect full grid. Path: A player switches to Notes, locks a digit, corrects an entry or completes a puzzle. Evidence: traced `design/sudoku.html:223,261` selects Solved, Your own puzzle, Tap squares to place, Writing notes or the selected position, and independently computes both counts and the bar width. `todo/01-sudoku/TODO-01-sudoku.md:233-235` explicitly permits a full but incorrect grid. Four static strings and an arbitrary bar can pass.

3. **P1.** The first row has no required live binding to the puzzle or elapsed time. §11 line 430 must exercise changing level and puzzle identity, including Puzzle of the day and Your puzzle, correct elapsed-time formatting, second-by-second updates without input, minute rollover and stopped-clock rendering. Explicitly connect the later clock and timer-visibility consumers to this rendering path. Path: A player thinks for a minute without touching the keyboard, changes puzzles or resumes play. Evidence: traced `design/sudoku.html:227,241,247-250,261,269` formats and refreshes elapsed time independently of input. `todo/01-sudoku/TODO-01-sudoku.md:254,543-544,704-707` covers engine timing, play and settings, but the §11 acceptance condition permits a permanently frozen `02:38` and an unchanged heading.

4. **P2.** The first-row controls lack an actionable interaction contract. §11 lines 427 and 430 must define forward and reverse focus order, keyboard-only focus indication, pointer-over, pressed, cancellation, disabled and re-enabled states, and exactly-once command delivery by pointer, pen, touch and keyboard. Test that Pause is disabled and skipped when solved or entering a puzzle. Delegate the resulting menu and flow actions explicitly to §§17-19. Path: A player tabs through the toolbar, releases a press outside a button, or attempts to pause a completed puzzle. Evidence: traced `design/SPEC.md:79-81` defines interaction states but gives no explicit focus sequence. `design/sudoku.html:247-250,259` establishes the control order and disables Pause. The proposed keyboard walk cannot prove those behaviors.

5. **P2.** Message layout can move the grid while passing the size check. §11 line 429 must compare the row, reserved grid, tools, digits, message and footer geometry before, during and after a message, including restoration when dismissed. Path: A player requests a hint or checks the puzzle and then dismisses the message. Evidence: traced `design/SPEC.md:85` requires a stationary grid. `design/layout.json:2,428` gives Playing and Hint heights of 656 and 752 respectively. Matching those outer dimensions alone permits displaced content.

6. **P2.** Live appearance delivery has no test of the actual window. §11 lines 426 and 433 must distinguish fixed 96-DPI capture from normal DPI-aware rendering and verify SDK appearance events reach the next live paint, including theme, contrast, activation, transparency, refused backdrop and monitor-scale changes. Path: A player moves the window between unlike monitors or changes Windows appearance while Sudoku remains open. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:382-384` assigns live delivery specifically to §11 while §10 tests snapshots. `design/SPEC.md:15-16,70,143` requires different live behavior. Identical frozen captures at 100 and 150 percent cannot detect ignored live events.

7. **P2.** Capture refusal and output failures are underspecified. §11 lines 422 and 432 must cover invalid or incomplete capture arguments, unknown states and themes, unavailable or locked output, full disks and partial or failed writes. Require nonzero failure, no false success from stale output, and release refusal without writing files or entering a fixture. Add these disk failures to the threat model. Path: The Windows capture runner encounters a locked destination or runs out of space while writing PNG or JSON output. Evidence: traced `tools/check_native.py:105-111,132` consumes the program's two files. `todo/01-sudoku/TODO-01-sudoku.md:352-358` tests the harness against bad producers, not the native producer's own failure handling. Two deterministic successful runs cannot establish refusal or recovery.

8. **P2.** The symbol check passes without any native symbols. §11 line 434 must verify the actual SDK icon controls, symbol identities, sizes and rendered ink in the first row, with an omitted or substituted symbol causing failure. Path: A developer omits the Pause or More icon while retaining the approved HTML. Evidence: ran `python3 -B design/check_design.py --symbols --pinned` at the candidate and received `every symbol is the SDK's` while `src/main.c:5-9` still contains no window. `design/check_design.py:223-230` compares the page's SVGs against the SDK.

9. **P2.** The checkpoint never requires native fidelity proof for the implemented surfaces. §11 lines 426, 429-434 and 438 must run the built capture executable through `tools/check_native.py` in both themes for the implemented row and footer elements, using the permitted partial comparisons until neighboring sections exist. Require incorrect text, geometry, colors, missing ink and incorrect progress to fail independently, and identify how the capture-capable build and release-refusal build are selected. Path: A developer produces repeatable but visually incorrect frames or tests only the release executable. Evidence: traced `design/SPEC.md:155-164`, `tools/check_native.py:176-198` and `CMakeLists.txt:8-10`. The checker supports partial comparisons and an explicit program, but §11 invokes neither. The generic `prove.py` checkpoint and whole-change reversion condition can pass with a test that merely observes a window opening.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

## Plan self-check:

1. Compare actual button and footer output in both themes with independent mutations.
2. Add startup, capture and I/O failure cases.
3. Correct the count of footer modes from four to five.
4. Use the capture flags and single-theme output consumed by tools/check_native.py.
5. Add the missing window source and wire the entry point and CMake.
6. Retain the SDK pin until the activation dependency ships green.
7. Reject invalid capture switches and unknown state names.
8. One fresh capture directory per invocation, refuse output collisions.
9. Keep the Windows client area separate from WSL orchestration.
10. Fail closed on unsafe output destinations.
11. Tie all checks to the approved layout and live window.
12. Keep menu and gameplay flows with their owning rows.
13. Expand the capture threat model and repeat the review.

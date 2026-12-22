# D01 T01 §24 review findings

## Plan self-check:

1. The page is held against the rule for its size over a net of sizes, against today's boxes at 450 x 656 and against the drawing at 320 and 756. A stretched picture fails the sharp frames, and a page of one size fails the net.
2. A window lower than the page, a maximised one of 312, a calendar that is too high, a message that comes out of view and a drag that begins on a key each have what happens.
3. The row, the foot, the message, tips, the pause, menus, dialogs and the screen reader are named with what they do while the page is scrolled.
4. `min_width`, `min_height`, `im_scroll_inertia_start`, `im_scroll_inertia_step`, `im_gesture_process` and `im_layer_push_clip_rect` were read in the pinned SDK. The drawing's own rules for a large window (`.max .in`, `.nav`, `.foot`) were read in `design/sudoku.html`.
5. `src/scroll.c` and `tests/scroll_tests.c` are new. `Preferences` keeps the size of the window since §22, and nothing new is kept.
6. No byte of the format changes. A window kept at a size below 320 x 320 by an earlier build opens at the least size.
7. Every level, times to 9:59:59, each message, own entry, pause, hidden counts and timer, 100 to 300 percent, both themes and contrast are in the net or in the states.
8. The window's thread alone lays out, scrolls and draws. A size that Windows changes between two frames is read anew by each.
9. The tests build in WSL and run as Windows programs on the private desktop. Real fingers are sent on hosted runners by `tests/native_input.py`.
10. No path is opened by this section.
11. Each item names one action, its files, its proof and its cheaper substitute.
12. Memory for a larger grid that is refused ends in the display failure of §12, as today, with the puzzle saved.
13. The threat model names mixed scales, devices in any order and a size that changes at any moment.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T10:58:14Z
- Candidate: 68390944c1c1fa4be44d00c269d1ba4d8c1f2a9c
- Effort: medium
- Lenses: plan
- Lines: 22
- Digest: a605e85ac20847f0

1. **P2.** Required sections are missing from the dependency graph. Path: The runner builds §24 immediately after §22, before the screen reader, own-puzzle interface, Statistics and Settings exist. Evidence: ran `python3 scripts/todo-graph.py resolve "D01 T01 §24"`, which returned only §22. Traced `todo/01-sudoku/TODO-01-sudoku.md:53-58,1017,1090,1112`. Make §23 a dependency, which also brings in §§19-21, or explicitly defer their integration and proofs.

2. **P2.** The two additional fidelity comparisons lack a compatible reference and capture path. Path: The checker compares a resized native window against the approved drawing. Evidence: traced `design/sudoku.html:137-139`, `design/check_design.py:50-61`, `tests/capture.c:8,283-286,371-375` and `todo/01-sudoku/TODO-01-sudoku.md:1078,1115`. The drawing uses a fixed width or a maximised 70vh container, while the proposed sizing formula differs. Native capture hardcodes 450. Specify both viewport dimensions, the approved responsive reference behavior, variable-sized native buffers, stride and layout export, and independent comparisons of all states and themes without changing existing acceptance limits.

3. **P1.** Scrolling can accidentally execute a game command. Path: A player starts a drag over a square with a locked digit, a tool or a message button, then loses capture, changes DPI or receives another contact before release. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:598,606,1086,1110`. Require the scroll recognizer to cancel the pending activation permanently when it claims the gesture, including interrupted gestures and releases returning to the original target. Test unchanged selection, board, notes, history, lock and command counts through the production callback. Checking only that a drag places no digit misses other destructive activations.

4. **P2.** Automatic visibility has conflicting targets and no oversized-message policy. Path: Check selects a wrong square while displaying its explanation, or a long hint wraps above the available viewport at 320 x 320. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:640-642,1076,1086,1111` and `engine/hint.h:5`. Only 208 vertical units remain between the fixed regions. Define which target wins, how an oversized message and its actions remain reachable, and how dismissal restores the selected square or focus. Test the longest reachable explanation, wrapped buttons and navigation in both directions.

5. **P2.** Scroll isolation and pause behavior lack executable acceptance criteria. Path: A user opens a menu, calendar, dialog or startup prompt during inertia, or pauses with the grid scrolled away. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:680,739,1086,1090,1110-1112`. Require tests that opening each overlay stops background movement, routes scrolling exclusively to the overlay, preserves the underlying offset on dismissal, and reveals Resume while retaining pause restrictions. Resolve §18's prohibition on every other key against §24's paused scrolling keys.

6. **P2.** The calendar criterion contradicts date restrictions. Path: A player opens the current month or a month containing unavailable dates at the minimum height. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:682,1084,1113`. Requiring all days to be selectable would fail correct behavior or permit invalid dates. Test six-row months, month navigation, keyboard focus, enabled date selection and refusal of future or unavailable dates through each supported input route.

7. **P2.** Resize and message recovery are insufficiently proved. Path: A message grows on a short screen, the window is manually resized or maximised, then the message disappears or the application restarts. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:642,946-948,1088,1114` and `src/main.c:136-142`. Require explicit handling of refused growth, offset clamping when content shrinks, preservation of automatic versus manual sizing, and placement read-back after reopening. Exercise these paths with a nonzero scroll offset and verify that no content becomes unreachable.

8. **P2.** The scroll tests have no specified build or execution integration. Path: The SDK proof runs the registered native test targets while the newly written scroll tests remain uncalled. Evidence: traced `CMakeLists.txt:8-13`, `tests/window_tests.c:233-234,549-550`, `tests/storage/CMakeLists.txt:8` and `todo/01-sudoku/TODO-01-sudoku.md:1104,1110,1118`. Link `src/scroll.c` into every affected target, register and invoke `tests/scroll_tests.c`, and require the checkpoint to demonstrate failures for broken fractional wheel accumulation, gesture thresholds, inertia, reduced motion, scrollbar dragging, keyboard paging and boundary clamping individually.

9. **P2.** The committed threat model omits ordinary display and input interruptions. Path: Windows changes the available work area, disconnects a monitor, cancels pointer capture or locks the session during scrolling or resizing. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:606,739,948,1084,1099,1114`. Add these conditions to the model and require recovery tests covering cancelled gestures, valid placement, reachable controls and preservation of the current game.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

## Answers to the plan review

1. Accepted. §24 depends on §23, which brings §19 to §21.
2. Accepted. The section names both windows, 320 x 510 and 756 x 1116, how the drawing is set to those widths, the capture's `--size`, the four states that show all that grows, the unchanged limits and the two differences that are allowed. The other ten states are menus, dialogs and messages, whose sizes do not follow the grid; their places in other windows are tested by §16 to §21 and by the net of sizes.
3. Accepted. A contact that scrolls has given up its press for good, and the test sends each ending through the production's event function and compares the whole state and the number of commands.
4. Accepted. The order is message, focus, chosen square, each at the moment of its change; a part that is too high shows its beginning, and what a message pushed away comes back when it goes.
5. Accepted. What lies over the page stops a page that runs on and takes all input. The keys of a pause stay those of §18: the page is not scrolled during it.
6. Accepted. The item now asks for whole weeks and for the refusal of days to come by each device.
7. Accepted. The refused growth, the shrinking page and the size at the next start are said and tested.
8. Accepted. `tests/scroll_tests.c` is a target of `CMakeLists.txt` and runs in `tests/test_window.py`; each rule is named, and each is left out once in the mutation check.
9. Accepted. The threat model names them, and the tests of a drag and of the live window hold them.

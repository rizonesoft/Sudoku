## Plan self-check:

1. The three states compare every element and pixel with the contract, and the live test compares the board, notes and history after each step, so fixed words or a dead button fail.
2. A failed save leaves the step pending, a stale hint starts again, a missing date refuses the last number and says so, and a letter that cannot be drawn ends in the display failure path that keeps the move (§12).
3. Closing, undo and a new message are defined for each kind, and no two messages stand together.
4. `save_hint`, `hint_next`, `save_apply_hint`, `hint_button`, `game_message` and the statistics of `store_credit` exist with these results in `engine/` and `src/store_file.c`.
5. `src/message.c` is new. `View.message` and `View.notice` exist and are only used by layout and capture today.
6. No saved format changes. The hint in progress is not saved; that a hint was used is.
7. A reason of HINT_TEXT length, a word longer than a line, no best time and a level outside the table are tested.
8. One window and one thread. Another process that holds the save is part of the threat model.
9. The tests build in WSL and run as Windows programs from both sides on the private desktop.
10. No file is opened by this section; captures go through the existing atomic writer.
11. Each item names its action, its proof and its cheaper substitute; files are named in the items and the corrections.
12. Refusals, the full disk and the ended process keep the last complete save.
13. The threat model names device order, DPI, theme, contrast, scale and focus changes, held files, a full disk and the end of the process.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T01:26:48Z
- Candidate: a1bdfa5f494c108ce322117469bee9590864e5d3
- Effort: medium
- Lenses: plan
- Lines: 26
- Digest: 1586b8f767243bf5

1. **P1.** A tied time can be reported as a new record. Section lines 637, 641 and 659 require the result to be reconstructed from the statistics after credit, including after restart. **Path:** A player finishes in exactly the previous best time, or reopens a completed puzzle. **Evidence:** traced `engine/store.c:89-94` updates the best only on strict improvement, while `engine/store.h:19-29` retains no indication that this completion established the record. Comparing elapsed time with the resulting best cannot distinguish a tie from an improvement. Specify how that distinction survives saving and reopening. Test first completion, strict improvement, equality, slower completion and restart against the actual stored result.

2. **P1.** The result can describe the wrong completion after undo and replay. Section lines 635, 637 and 659 omit the result transition for a previously credited puzzle. **Path:** A player solves, undoes the final number, spends more time playing and finishes again, or uses Redo. **Evidence:** traced `todo/01-sudoku/TODO-01-sudoku.md:601` requires the clock to resume and credit to occur once. `engine/store.c:70-71` suppresses subsequent credit. Specify which elapsed time and record claim appear on each subsequent finish, restore the result on Redo, and verify the displayed values and unchanged aggregates through restart.

3. **P1.** A refused final hint can be mistaken for a failed save or an invalid hint. Section lines 635-637 and 641 lack the corresponding end-to-end refusal and recovery proof. **Path:** The player presses Place it for the last daily number while Windows cannot provide a date, then retries when the date returns. **Evidence:** traced `src/store_file.c:242-255` restores the hint and returns `HINT_INVALID` on credit refusal, the same status used for other failures. `src/store_file.c:201-208` separately accepts an edit whose publication fails. Require distinct handling of these outcomes, the exact sentence from `design/SPEC.md:120`, unchanged board, history and credit on refusal, and successful retry exactly once. Exercise both manual and hinted finishes.

4. **P2.** The native acceptance checkpoint cannot exercise all three requested states as currently specified. Section lines 641, 654 and 663 omit capture integration. **Path:** The builder runs the required Hint, Clash and Solved comparison. **Evidence:** traced `tests/capture.c:452-458` rejects Hint and Solved. `tests/capture.c:21-22,31-40,47-51` merely selects a hint square, solves without the required time and statistics, or sets a message flag. Add the accepted states and construct their production message data, timing, controls and exported layout. Require a displaced message element to fail the comparison in each state.

5. **P2.** The proposed message tests can be absent from the executable proof. Section lines 641, 654-655 and 663 name new files without adding their build and execution wiring. **Path:** The builder adds `tests/message_tests.c` and obtains a green existing test run without invoking its assertions. **Evidence:** traced `CMakeLists.txt:8-13` explicitly enumerates the application, capture, window-test and live-window sources. `tests/window_tests.c:234,549` explicitly declares and invokes the existing key tests. Add the message module to each consuming target, register and invoke the new tests, and demonstrate that a broken production message fails the executed suite.

6. **P2.** Check and refusal proofs stop at wording. Section lines 637, 641 and 658 allow correct formatter output with broken gameplay feedback. **Path:** A player checks multiple errors, enters an incorrect digit with automatic checking enabled or disabled, fills an incorrect grid, edits a clue or tries notes over a number. **Evidence:** traced `src/main.c:72-102` currently records engine outcomes without implementing the required message transitions or first-error selection. `design/SPEC.md:109,115-116` requires distinct feedback, and `design/sudoku.html:232-233` distinguishes immediate feedback from explicit Check. Exercise each production command, its exact message, selected square, unchanged state on refusal and absence of premature feedback when automatic checking is off.

7. **P2.** Hint failure and dismissal states lack enforceable acceptance criteria. Section lines 635-637, 641 and 655-657 omit live proof for wrong-entry precedence, no available step, exhausted work, an unshowable hint and Close at each disclosure stage. **Path:** A player asks for help with a mistaken entry, reaches an unavailable hint or dismisses a reason before applying it. **Evidence:** traced `engine/hint.c:187-219,243-255` produces distinct outcomes, and `design/SPEC.md:113-119` requires their user-facing treatment. Define the status-to-message mapping and verify the exact text, available actions, cleared target ring, absence of stale actionable buttons, unchanged game and correct hint-use accounting.

8. **P2.** Message lifetime and focus can break while the frame tests pass. Section lines 635, 639 and 641 omit transition tests for replacement, retention, dismissal and focus return. **Path:** A player toggles Notes, changes the lock, pauses, changes appearance or loses focus during a hint, then continues by keyboard or closes the card. **Evidence:** traced `src/main.c:77-83` currently clears the hint even for a Notes toggle. `design/sudoku.html:263` provides Close and the advancing action. Require live assertions for every listed retain and dismiss command, Tab order, Enter and Space, focus across replacement and return to the grid, and touch and pen activation without duplicate execution.

9. **P2.** The growth checkpoint passes a window that never grows. Section lines 639, 641 and 660 specify an unchanged grid without an exact expected height or complete visibility proof. **Path:** A long reason wraps, a shorter message replaces it, or a player dismisses it in a restored, snapped, maximised or manually resized window. **Evidence:** traced `src/window.c:101-105,132` uses fixed heights and a fixed message rectangle. `design/SPEC.md:85,146` requires message growth and unclipped text. Assert the actual client-height delta for each additional line, shrink-back, card and footer bounds, readable final line and reachable buttons, alongside unchanged grid coordinates. Test the constrained-window behavior and explicitly assign overflow scrolling to §24.

10. **P2.** Statistics is deferred to the wrong section. Section line 641 assigns the destination to §21. **Path:** A player presses Statistics on the solved card. **Evidence:** traced `todo/01-sudoku/TODO-01-sudoku.md:747-773` assigns Statistics to §20 and Settings to §21. Correct the destination, name the shared command and require §20 to verify opening Statistics from the result and returning to the completed puzzle.

11. **P2.** The threat model omits the supported larger-text condition. Section lines 639 and 650 assume fixed 20-unit line growth without accounting for Windows text enlargement. **Path:** A player increases Windows text size while a multiline hint is visible. **Evidence:** traced `design/SPEC.md:146` requires rows to grow with larger text and forbids clipping. `todo/01-sudoku/TODO-01-sudoku.md:907` schedules a later larger-text proof. Add larger text to the model, define the message line height from the effective text metrics and include the longest reason and its buttons in that proof.

LENS plan: findings  
HIGHEST: P1  
PLAN: gaps  
OVERALL: needs-attention

## Self-review

Candidate 67d215113199c89312a5c43995089496cddcd2f6..f2b4afac17e245acc46e0e309e03ea2f03f29e83.

- `src/message.c` alone owns the words, their lines and the buttons. `src/main.c` gives it the engine's answer, and `src/window.c` lays the card out and takes the message's buttons into Tab, Enter, Space and the pointer.
- Twenty rules of `src/message.c`, `src/window.c`, `src/keys.c`, `src/main.c` and `src/store_file.c` were taken away one at a time. `window-tests` or the live test failed for each.
- `check_native.py` compares Hint, Clash and Solved in both themes with the approved frames and catches its planted pixel. The live test compares the grid's pixels before and after the window grows by exactly 96, and by 20 more for each further line.
- H, C, N, a digit and Enter act once however long they are held. Every Ctrl combination but undo and redo is left to Windows, also while a message has the focus.
- The design check found one real departure, a sentence that stood a pixel low. It is repaired and tested. What the approved design has too is kept for the owner under §27.

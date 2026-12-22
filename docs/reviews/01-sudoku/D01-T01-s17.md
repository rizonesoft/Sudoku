# D01 T01 §17 review findings

## Plan self-check:

1. Both states compare every element and pixel with the contract, a test receives every command with its value, and Start again is proved by its board, history, clock and saved file, so a list of names or a dead entry fails.
2. A failed save leaves the old game, no local date disables the day's entry, a menu that does not fit scrolls, and a menu that cannot be drawn ends in the display failure path that keeps the game (§12).
3. Each way to open and close, what gets the focus afterwards, and what stays with Windows are named. One menu, one calendar and one question can be open, and nothing of the grid is played behind them.
4. `im_menu`, its caller-owned rows, `im_content_dialog`, `store_restart`, `game_edit` with FILL and COLOUR, and `ordinal` exist with these results in the SDK and in `engine/`.
5. `src/menus.c`, `src/calendar.c` and `tests/menu_tests.c` are new. DIFFICULTY and MORE exist as commands and do nothing today.
6. No saved format changes.
7. Months of 28 to 31 days, leap years, the first and last day, a solved puzzle, an untouched one, one's own and the day's are tested.
8. One window and one thread. Another process that holds the save is part of the threat model of §8 and is tested for Start again.
9. The tests build in WSL and run as Windows programs from both sides on the private desktop.
10. No file is opened by this section; Start again goes through the existing atomic writer.
11. Each item names its action, its proof and its cheaper substitute; files are named in the items and the corrections.
12. A refused or failed restart keeps the last complete save.
13. The threat model names device order, DPI, theme, contrast, scale and focus changes, and held files.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T02:41:04Z
- Candidate: badae90b3b7d13b9e1b10a43a6709eaddaa5f716
- Effort: medium
- Lenses: plan
- Lines: 20
- Digest: dc509c28baf5b426

1. **P1.** Restart can destroy the current game after a failed save. §17 lines 684, 688, 697 and 707 must specify transactional restart, preserving the complete previous session on failure, reporting the refusal and allowing retry. Extend the threat model and tests to cover full disks, interrupted writes, replacement failures and process termination. Path: A player confirms Start while storage is unavailable, then closes or restarts the application. Evidence: traced `engine/store.c:56-64` resets the supplied game immediately, while `src/store_file.c:174-182` publishes the current in-memory state and `src/main.c:12-16` republishes it on close. A failed publication alone cannot undo the reset.

2. **P1.** Menu commands can pass without performing their edits. §17 lines 684, 688, 706 and 711 must require live assertions for the resulting candidate notes, colour cycle, selected square, single history step, undo, redo, persistence and read-back. Verify that filling unchanged notes creates no history and that filling notes never consumes hint credit. Path: A player selects Fill in all notes or Colour this square through More. Evidence: traced `engine/game.c:123-143,197-204` distinguishes real changes from unchanged operations, and `design/SPEC.md:95,137` specifies the colour cycle and hint treatment. Receiving the command name proves neither effect.

3. **P2.** Colour eligibility conflicts with the existing covered-board state. §17 lines 684 and 688 must distinguish an open menu from an underlying game that prohibits colouring, and prove Colour is enabled and actionable on an ordinary board while More is open. Path: A player opens More to colour the selected square. Evidence: traced `tests/capture.c:113-127` classifies both menu states as covered, `src/keys.c:32` suppresses covered-board controls, and `design/sudoku.html:249` disables Colour only during own-puzzle entry. Applying the proposed covered-page rule literally disables the command in its own menu.

4. **P2.** Calendar interaction and recovery are underspecified. §17 lines 682, 686, 688 and 705 must define initial selection, keyboard day and month navigation, activation, Escape and focus restoration, accessible month controls, unavailable-date feedback, and rejection of future dates. Exercise the actual calendar through all four input routes, including month and year boundaries, loss of the local date and midnight rollover. Path: A player navigates to an older puzzle or leaves the flyout open across midnight. Evidence: traced `design/sudoku.html:197` defines month controls and a 42-cell calendar, `design/SPEC.md:130` distinguishes today's action from date selection, and `engine/daily.c:5-11` validates calendar dates. Month-length tests and selecting one older date cannot establish these interactions.

5. **P2.** Restart eligibility and reset results lack an exact contract. §17 lines 684, 688 and 707 must define what counts as entered progress for notes-only, colours-only, erased, undone and completed games. Replace “all else is cleared” with explicit reset and preservation assertions covering history, elapsed time, hint use, selection, transient modes, puzzle identity, settings, statistics and subsequent credit. Path: A player fills notes before placing a digit, or restarts a completed daily puzzle. Evidence: traced `engine/game.c:214-224` records non-digit edits as progress, `engine/store.c:56-64` clears credit while retaining automatic checking, and `engine/store.c:67-82` governs subsequent credit. The existing checkpoint could pass while losing retained state or preventing a legitimate restart.

6. **P2.** Keyboard and mixed-input dismissal proofs permit unintended actions. §17 lines 686, 688, 702, 708 and 711 must assert focus and selection after each transition, suppression of underlying commands, cancellation of outstanding presses and releases, and preservation of Windows shortcuts. Include held keys, second contacts, drag cancellation, outside presses over live controls, and focus or scale changes mid-gesture. Verify the clock continues behind menus and stops only for the confirmation. Path: A player opens a menu while a digit or pointer press is pending, or dismisses it over the grid. Evidence: traced `src/main.c:105-127` routes events to gameplay and `src/window.c:418-445` retains press ownership until release or cancellation. A successful keyboard walk does not establish isolation.

7. **P2.** Presenter integration and scrolling have no effective failure proof. §17 lines 680, 688, 697 and 701 must cover presenter open and drawing failures, delayed scrolling updates, touch panning without accidental activation, keyboard visibility of offscreen entries, and usable menus with larger Windows text. Add larger text to the threat model and verify actual rendering and hit testing after scrolling. Path: A player opens More in a short window with enlarged text and scrolls to Settings. Evidence: traced pinned SDK `ui/controls/menu.h:114-127` exposes fallible show and draw operations and a host-driven tick, while `design/SPEC.md:148` requires growing rows without clipping. A rectangle test can pass with unreachable offscreen commands.

8. **P2.** The date-dependent native checkpoint lacks a deterministic fixture contract. §17 lines 682, 688, 705 and 711 must inject the approved fixture date into design capture and independently prove that production reads the actual local date. Path: The native comparison runs on any date other than 17 December. Evidence: traced `design/layout.json:1455` requires the exact text `17 Dec`, `design/sudoku.html:199` fixes the example date, and `design/SPEC.md:160-162,190` requires exact fixture text while excluding fixture data from ordinary play. A hardcoded production date could satisfy the visual checkpoint.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

## Answers to the plan review

- Finding 1, transactional restart: §17 names `save_restart`, what stays after each failure and the words shown.
- Finding 2, effects of Fill and Colour: §17 lists the board, history, file and hint checks.
- Finding 3, covered page: an open menu does not cover the page, and the capture program follows.
- Finding 4, calendar: opening day, keys, disabled days, midnight and a lost date are defined, with all four devices.
- Finding 5, restart: what makes it available, what it clears and what it keeps are listed.
- Finding 6, isolation: outstanding presses, held keys, outside presses and second contacts are defined and compared.
- Finding 7, presenter: failures, scrolling and larger text are tested by hitting the last entry.
- Finding 8, date: the date is given to the menu by its caller, and a live test uses two others.

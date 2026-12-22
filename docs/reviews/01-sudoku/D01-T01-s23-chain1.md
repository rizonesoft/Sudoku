# D01 T01 §23 review findings

## Plan self-check:

1. The client compares the tree of the running program with `design/layout.json` in all 14 states, both ways, and plays by patterns alone; a fixed list fails at the first move, and a silent program fails the recorded script.
2. A clue, a value that is no digit, a switched off button, an element that is gone and a tree without memory each have their refusal: the documented error, nothing changed, and a program that plays on.
3. The page behind a dialog, a paused grid and decorating parts are named as what is not there; nothing is written to disk but through the events that keys send.
4. `im_uia_attach`, `im_uia_detach`, `im_uia_set_focus_callback`, `im_peer_create`, `im_peer_set_focus` and `im_peer_raise_notification` were read in the pinned commit, with all 19 patterns in `ui/peer.h`. `python3 tools/sdk_ready.py --pinned uia` exits 0 with the corrected need.
5. `src/accessible.c`, `tests/accessible_tests.c` and `tests/uia_client.c` are new. The names stand in `design/layout.json` already, and `Element.name` carries them in `src/window.h`.
6. No file format and no setting changes. A window that no client asks looks and acts as before, which `check_native` shows for each state.
7. All states, a menu, the calendar, each dialog, a pause, a locked digit, own puzzles, switched off counts and timer, repeated words and two events at one moment are in the script.
8. Calls arrive from other threads and are carried to the window's thread by the SDK's bridge. The list is made and compared on that thread alone, and an action that closes the window ends the call with the documented error.
9. The client is a Windows program built in WSL by the pinned compiler and runs on the private desktop, as the other window tests do.
10. No path is opened by this section.
11. Each item names one action, its file, its proof and its cheaper substitute.
12. Each refused action leaves board, history, clock and file as they were, and the test reads them after it. Without memory for the tree the next drawing tries again.
13. The threat model names the client as another process with any call at any moment and any text, closing windows and missing memory.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T08:37:24Z
- Candidate: fa7699a744dfb87defb3ecd126599f97e5b05784
- Effort: medium
- Lenses: plan
- Lines: 38
- Digest: 30b57e7ac3cd7857

1. **P1.** A retained element can act on a different puzzle. Section lines 1017, 1021, 1023 and 1054 need an explicit identity lifetime for puzzles, menus, dialogs and calendar days, with action-time validation against the current page. Require retained providers to refuse reads and mutations after replacement, including replacement before repaint. Path: A client retains a square, another input starts a puzzle, and the client sets the old square's value. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1017,1054`. The proposed comparison preserves matching keys, and the test specifies an error without exercising stale mutations or checking the replacement puzzle and save remain unchanged.

2. **P1.** Accessibility actions can bypass modal and pause restrictions. Section lines 1021–1023 and 1050 need explicit refusal of every underlying action, including SetValue, Select and SetFocus, while a menu, question, loading dialog or pause prevents it. Test retained providers as well as newly discovered elements, with unchanged board, history, clock and save. Path: A client retains an editable square before the player pauses or opens a replacement question. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:686,737,739,1023,1050`. Removing controls from reading order and testing one disabled button does not prove these restrictions.

3. **P1.** The proposed event mapping cannot perform several promised actions correctly. Section lines 1021–1023 and 1050 must distinguish selecting a square from invoking it, entering a digit from locking or unlocking it, and starting today's puzzle from expanding its calendar. Define collapse, cancellation and repeated expansion too. Path: A reader expands Puzzle of the day to choose an earlier date, or selects an empty square while a digit is locked. Evidence: traced `design/SPEC.md:101,130`, `src/keys.c:180–185` and `todo/01-sudoku/TODO-01-sudoku.md:598,682,1023`. Enter or Space alone cannot express these distinct operations and can change the puzzle instead.

4. **P1.** Value editing has contradictory rules across modes. Section lines 1021 and 1050 must define SetValue on an unselected square, with Notes or a lock active, and while entering one's own puzzle. Require editable own clues, replacement, erasure, clash feedback, correct history and refusal without side effects. Test empty, multicharacter, whitespace, non-ASCII and oversized external values. Path: A player corrects a typed clue or a client sets a digit while Notes is on. Evidence: traced `src/main.c:92–100` and `todo/01-sudoku/TODO-01-sudoku.md:789–793,1021`. Ordinary digit events can create notes, own clues are editable and own entry has no Undo, contradicting the general value contract.

5. **P1.** The destructive confirmation and recovery paths have no accessibility proof. Section lines 1023, 1050 and 1052 must cover restart, replacement, statistics reset and closing without saving, including default Cancel, explicit confirmation, failed writes, retry and preservation of the prior session. Assert the persisted result by reopening. Path: A full disk causes the close confirmation, or a player cancels Reset through a reader. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:684,735–737,842,958,1050`. A successful reset and close do not establish safe refusal or cancellation.

6. **P1.** The checkpoint can pass without executing either new test program. Section lines 1029, 1042–1045 and 1057 must specify build targets and a discovered Windows test that launches both executables, exercises the production provider, checks their results and fails on missing executables, unavailable clients or timeouts. Path: The normal committed proof runs after adding the two C files. Evidence: traced `../SDK/tools/prove.py:272,323–327`. The builder runs with `--no-test` and Windows runs Python unittest discovery. Neither proposed C filename is itself a discovered test.

7. **P2.** The layout comparison has contradictory expectations. Section lines 1019, 1021, 1023 and 1048 need a defined mapping from visual elements to accessible elements, including combined labels, decorative descendants, covered content, modal roots and control bounds. Path: The client inspects Paused, New puzzle or a digit key. Evidence: traced `design/layout.json:127–129,857–873,1005–1021`. The layout contains separate button, digit and count records and retains underlying squares in covered states. Literal name and element equality conflicts with the proposed accessible tree.

8. **P2.** The tree proof omits the properties that make controls usable. Section lines 1029 and 1048–1049 must assert parentage, reading order, roles, supported patterns, enabled and read-only states, selection, toggle and expansion states, values, shortcut and help text, grid coordinates and selection-container relationships. Verify changes as well as initial values. Path: A reader encounters a correctly named control with no usable pattern or reads the wrong selected square. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1019–1023,1048–1049`. Names, rectangles and 81 returned elements can all pass with these properties wrong.

9. **P2.** The focus proof permits incorrect intermediate focus and disconnected keyboard focus. Section lines 1025 and 1053 need a production SetFocus callback and assertions after every transition, including cancellation, keyboard continuation, lost focus and restoration to the correct invoking control. Path: A reader sets focus on a square and the next physical key edits the previously selected square. Evidence: traced pinned SDK `include/impossible/uia.h:16–19,30–31` and `src/uia_fragment.c:151–166`, plus `todo/01-sudoku/TODO-01-sudoku.md:686,1053`. The SDK can update peer focus without moving application focus. Ending on the original square after 100 walks misses this.

10. **P2.** The interaction walk leaves user-facing commands and states untested. Section lines 1029 and 1050 need pattern-driven coverage of Redo, Check, Fill in all notes, restart, Help, result actions, message dismissal, calendar month navigation and unavailable dates, own entry including paste and Start/Cancel, and the theme selector's three choices. Verify settings consumers immediately and after reopening, including hidden counts and timer, clash and wrong-entry feedback. Path: A reader uses More or Settings, or starts a supplied puzzle. Evidence: traced `design/SPEC.md:100–101,113–139` and `todo/01-sudoku/TODO-01-sudoku.md:793,889–897,1050`. Turning each switch does not exercise the separate theme menu or prove the settings take effect.

11. **P2.** Loading, empty and recovery states lack accessible contracts. Section lines 1023, 1027 and 1050–1052 must expose and exercise opening, making, generation failure, held or newer files, damage notices, pending saves, empty statistics and their available Close, Cancel and Try again actions. Path: A slow puzzle opens, a save is locked, or a first-time player opens Statistics. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:737,840,950–960,1048–1052`. These states are absent from the 14 visual fixtures and a generic error notification does not prove their controls work.

12. **P2.** The hint and announcement tests can pass with missing or duplicate speech. Section lines 1027, 1044 and 1051–1052 must independently prescribe the expected text, order and event counts for each hint stage, note elimination, wrong entry, unavailable hint, Check, clashes, repeated messages, lock release, Notes, pause, completion and save errors. Assert silence for clock and count changes and prevent duplicate live-region and notification output. Path: A player requests an elimination hint or repeatedly checks the same wrong entry. Evidence: traced `design/SPEC.md:113–121,144` and `todo/01-sudoku/TODO-01-sudoku.md:640,1027,1051–1052`. Solving an Easy puzzle cannot exercise the elimination route, and an unspecified script can omit required announcements.

13. **P2.** Enlarged text and scrolling are missing from the threat model and proof. Section lines 1038, 1048 and 1053 must include Windows text enlargement, scrolling and offscreen controls, with bounds, visibility, reachability and focus checked across mixed DPI, contrast themes and resized windows. Path: A player enlarges Windows text and needs a Settings switch below the visible dialog. Evidence: traced `design/SPEC.md:149`, `todo/01-sudoku/TODO-01-sudoku.md:844,897` and pinned SDK `src/uia_fragment.c:148–149`. Offscreen focus is refused by the bridge. The plan supplies no scrolling route or proof that the control becomes reachable.

14. **P2.** Allocation failure can leave a stale or partially published tree. Section lines 1017 and 1054 need failure handling for creation, updates and removal, safe disabling or invalidation of the affected tree, recovery when memory returns and tests of observable state during failure. Path: Allocation fails while a dialog replaces the page or a new puzzle replaces the grid. Evidence: traced pinned SDK `ui/peer.h:42–51` and `todo/01-sudoku/TODO-01-sudoku.md:1017,1054`. Continued gameplay alone allows the client to retain incorrect names, focus or actions indefinitely.

15. **P2.** The live fixture and concurrency proof has no specified execution route. Section lines 1029, 1043–1045 and 1054 must define how the private-desktop application hosts all 14 deterministic states with the production bridge, how the external client attaches and synchronizes, and how concurrent reads and actions are exercised during actual transitions and teardown. Path: The client inspects a fixture or makes a request during window destruction. Evidence: traced `src/main.c:151–161`, `design/SPEC.md:191` and `todo/01-sudoku/TODO-01-sudoku.md:1029,1054`. The release entry point refuses arguments and the design excludes release fixture starts. Repeating an unspecified walk or opening idle windows cannot establish the required coverage.

16. **P3.** Two assumed drawing interfaces have no declared owner. Section line 1017 should create `menu_elements` and `question_elements` in the first build step or name the actual interfaces supplied by the preceding sections. Evidence: traced `src/window.h:98` and `todo/01-sudoku/TODO-01-sudoku.md:1017`. Only `element` exists at the candidate, and the earlier sections do not specify either named accessor.

17. **P3.** The sub-millisecond synchronization claim has no measurement. Section lines 1017 and 1042 should specify a representative full-tree measurement or remove the numerical claim.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

## Answers to the plan review

- 1: taken. Keys carry the puzzle's number, the menu's button, the question and the date, and every action makes the list anew before it looks for its element.
- 2: taken. The same step refuses what a dialog, a menu, a loading or a pause covers, for Select, SetValue, Invoke, Toggle, Expand and SetFocus alike.
- 3: taken. The plan has a table of what each pattern means, with Expand and Collapse done twice.
- 4: taken. A value is set as with Notes off and the mode stays; own clues can be changed; the refused texts are named.
- 5: taken. Cancel and confirm of each destructive question are played, and the reopened program is read.
- 6: taken. `tests/test_accessible.py` is a test the usual run discovers, and it starts both programs.
- 7: taken. The table of drawn parts and elements is in the plan.
- 8: taken. `accessible-tests` holds parent, order, role, patterns, states and values before and after a change.
- 9: taken. The focus is read after each step, and the next key has to act where it is.
- 10: taken. Every command is done by patterns in `accessible-tests`.
- 11: taken. Opening, making, failures and file notices are in the script of notifications.
- 12: taken. The script is written out with order and count, an elimination included, and the message is no live region besides.
- 13: taken. ScrollItem brings a scrolled part into view, and the threat model names large text and long dialogs.
- 14: taken. The whole tree goes when one step has no memory, and comes back with the next drawing that has it.
- 15: taken. The design states are compared through `Sudoku-capture`, and the released program is played by the client.
- 16: taken. The owners are named: §17 and §18.
- 17: taken. The time is measured and has a limit.

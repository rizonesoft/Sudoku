# D01 T01 §18 review findings

## Plan self-check:

1. Both states compare every element and pixel with the contract, the replaced game is proved by its board, clock and saved file, and the cover is proved by two puzzles that paint the same pixels, so a dimmed grid or an unasked replacement fails.
2. A refused date, an exhausted or late making, a failed save and a cancelled request each leave the old game, and the dialog says what failed and tries again.
3. One question and one request can be open. What Start, Cancel, Escape, Resume and P do, what stays with Windows, and what minimising, a lock and a sleep do are named.
4. `stock_idle`, `stock_take`, `daily_make`, `game_pause`, `store_encode_replacing` and the SDK's `im_thread`, `im_mutex` and `im_cond` exist with these results.
5. `src/flow.c`, `tests/flow_tests.c`, `save_replace` and the proof given to the store are new. New puzzle has a command that does nothing today; PAUSE stops the clock and draws no cover.
6. No saved format changes: the store checks the same bytes and only leaves out making a puzzle it has already made.
7. An untouched, a begun, an undone and a solved puzzle, the day's, one's own, an older day, a future day, an empty stock and an exhausted making are tested.
8. The window's thread owns the game and the file. The worker owns only the stock and what it makes, and hands over whole results through one locked slot. Another process that holds the save is tested.
9. The tests build in WSL and run as Windows programs from both sides on the private desktop.
10. No file is opened by this section; a replacement goes through the existing atomic writer.
11. Each item names its action, its proof and its cheaper substitute; files are named in the items and the corrections.
12. A failed replacement keeps the last complete save. The proof of a puzzle is held in memory and never written.
13. The threat model names device order, DPI, theme, contrast, scale and focus changes, held files, a late worker, midnight, a full disk and an ended process.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T03:28:54Z
- Candidate: 0fce1f3d9074c593ccb36125f676236a31f10ea8
- Effort: medium
- Lenses: plan
- Lines: 28
- Digest: eeec6da2aaae3e02

1. **P1.** The replacement confirmation can lose progress without asking. §18 lines 737, 741 and 761 need explicit tests for notes alone, colour alone, an undone game with redo history, and hint disclosure without placement. Define whether hint disclosure counts as progress and preserve it on cancellation. Test every replacement route, including Enter your own. Path: A player requests a hint or undoes their moves before choosing another puzzle. Evidence: traced `src/store_file.c:232-240`, `engine/hint.c:239` and `todo/01-sudoku/TODO-01-sudoku.md:690,737,761`. Hint disclosure is persisted independently of a board edit, and the completion criterion checks only entries.

2. **P1.** Replacement has no complete transaction and read-back proof. §18 lines 735, 741 and 759-761 must require successful replacement to be reopened and compared against the expected session, including origin, seed, dates, answer, cleared history and exclusions, hint use, credit eligibility, statistics, settings and compatible extensions. Exercise replacement with an already-dirty game, save failure, retry, cancellation and process termination on either side of atomic publication. Require the complete old or committed new file according to the publication boundary. Path: A player starts another puzzle after a failed move save, or Windows terminates the application during replacement. Evidence: traced `src/store_file.c:118-140,174-182,201-208` and `todo/01-sudoku/TODO-01-sudoku.md:304-307,735`. The current plan promises the old file even after replacement has committed and provides no successful replacement read-back criterion.

3. **P1.** The threat model omits untrusted save contents and competing writers during the new proof-reuse path. §18 lines 733, 750 and 759 must cover truncated, corrupt, oversized, incompatible and externally replaced files, concurrent processes, failed reads and flushes, and preservation of unknown fields. Test that a previously proved puzzle cannot validate different disk contents or bypass other field validation. Path: Another Sudoku instance writes the shared save, or a previous interrupted save leaves damaged bytes. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:305-307,733,750`, `src/store_file.c:90-136` and `engine/store.c:30-45`. The proposed optimization changes the validation boundary protected by §8.

4. **P1.** Daily replacement does not define which date establishes eligibility across midnight. §18 lines 731, 735, 741 and 758 must specify when the local date is obtained again, preserve the selected date, establish the actual opening date, refuse unavailable or newly invalid dates with an actionable response, and test confirmation delays, worker delays, retry, clock changes and subsequent completion. Path: A player chooses today's puzzle before midnight and starts or receives it afterwards. Evidence: traced `engine/daily.c:15-25,36-44` and `todo/01-sudoku/TODO-01-sudoku.md:172-173,694,758`. The engine derives eligibility from the supplied opening date. Testing an older date alone cannot establish correct boundary behavior.

5. **P2.** Worker failure and shutdown can strand the dialog or block closing. §18 lines 731, 737, 741 and 760 must define ownership and recovery for pool creation, submission, result posting, cancellation and target destruction. Test close during generation and a rejected post through the actual window callback, including cleanup and absence of late publication. Path: A player closes during Master generation, or the SDK cannot enqueue a result. Evidence: traced pinned SDK `include/impossible/worker.h:30-45,62-80`. Pool shutdown joins workers, and a failed wake leaves ownership with the caller. Request numbers alone solve neither problem.

6. **P2.** The proof optimization misses daily completion and can still block the window. §18 lines 733 and 759 must cover the daily credit path and test the absence of regeneration during eligible daily completion as well as generated Master completion. Define how full validation of a different on-disk puzzle avoids window-thread generation. Path: A player finishes Saturday's daily Master puzzle or saves after another instance replaces the file. Evidence: traced `engine/store.c:67-87`, `engine/daily.c:45-53` and `src/store_file.c:90-96`. Daily credit independently invokes `daily_make`, and the stated Master test can pass without exercising it.

7. **P2.** Stock scheduling is insufficiently tested. §18 lines 731, 741 and 760 need assertions for first-frame startup, last-played priority, two distinct puzzles per level, consumption and replenishment, foreground priority over queued refill work, and recovery from failed refill. Require an actual different puzzle at the requested level and verify the result-message New puzzle route and Easy fallback after daily and own puzzles. Path: A player repeatedly selects New puzzle or changes level while the background stock is filling. Evidence: traced `engine/make.c:109-134`, `todo/01-sudoku/TODO-01-sudoku.md:140,644,729-731,760`. A prepopulated stock fixture can satisfy the timing check without proving the production scheduler.

8. **P2.** The replacement dialogs lack a complete interaction and failure contract. §18 lines 737, 741 and 754-761 must specify initial focus, Tab traversal, Enter and Space activation, Escape and close behavior, focus restoration, suppression of underlying input, retry target and clock behavior throughout confirmation, loading and error states. Test generation and save failures separately, including repeated retry, Cancel, held input and pointer release across transitions. Add checks for the new loading and error views, their actual level names, progress animation, reduced motion and readable controls under scaling and contrast. Path: A keyboard, touch or pen user confirms a replacement, experiences a failed save and retries or cancels. Evidence: traced `design/SPEC.md:79-81,135,149`, `todo/01-sudoku/TODO-01-sudoku.md:737,741,767,957`. The two approved fixture checks never exercise these added states.

9. **P2.** Automatic pause lacks a supported sleep event and adequate behavioral proof. §18 lines 739, 744, 757 and 764 must identify or obtain SDK support for suspend, then test sleep independently of session lock and minimization. Verify automatic cover, cancelled pending presses, no automatic resume, unchanged elapsed time, and the unstarted, solved and modal exceptions. Path: A laptop sleeps without first locking or minimizing Sudoku. Evidence: traced pinned SDK `include/impossible/window.h:90-100`, `engine/game.c:30-42` and `todo/01-sudoku/TODO-01-sudoku.md:739,764`. The pinned window events include minimization and session lock but no suspend notification. The ten-minute assertion alone also passes with a permanently stopped clock.

10. **P2.** Pause privacy and input isolation have contradictory and incomplete acceptance criteria. §18 lines 739, 741 and 762-763 must restrict the no-digit assertion to puzzle information beneath the cover, retain the approved visible timer and keypad, and compare the covered region independently of unrelated changing controls. Explicitly test all resume routes, keyboard focus, held and repeated keys, pointer, touch and pen, blocked commands, preserved notes mode, lock, message and hint state, and actual clock advancement after resume. Path: A player pauses with an active hint or locked digit and interacts with the covered window. Evidence: traced `design/layout.json:873,959,974-977`, `design/SPEC.md:121` and `todo/01-sudoku/TODO-01-sudoku.md:739,762-763`. The approved frame contains digits, and testing typed digits alone cannot establish input isolation.

11. **P2.** Screen-reader privacy can pass vacuously before accessibility exists. §18 line 762 must define how covered cells and puzzle-bearing information are excluded from accessibility exposure, with an explicit §23 obligation to verify a real Windows client reads the active grid before pause, cannot retrieve it during pause, and can read it again after resume. Path: A screen-reader user pauses an active puzzle. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:744,762,884,897-902` and `design/layout.json:873-879`. The accessibility bridge is scheduled later, and the capture layout retains covered cell names and values.

12. **P2.** The build order and checkpoint permit disconnected fixtures. §18 lines 754-767 must wire `src/flow.c` into the production, capture and applicable test targets, register and execute `tests/flow_tests.c`, extend capture to construct both states through production behavior, and require the behavioral and transaction suites alongside the visual checkpoint. Replace “both states pass” and “nothing has changed” with explicit observable state comparisons and define which cancellation applies to each state. Path: The capture program renders both approved pictures while the production New puzzle command still does nothing. Evidence: traced `CMakeLists.txt:11-13`, `tests/capture.c:452-454`, `src/main.c:119-127` and `todo/01-sudoku/TODO-01-sudoku.md:754-767`. The visual command alone cannot detect disconnected command handling.

LENS plan: findings  
HIGHEST: P1  
PLAN: gaps  
OVERALL: needs-attention

## Answers to the plan review

1. Taken. What counts as progress now names an undone step and a shown hint, each tested alone through every way to replace.
2. Taken. The boundary of the save is stated, and a replacement is read back and compared field by field, also from an unsaved game and after each fault.
3. Taken. The threat model names the file, and two proofs in memory are described with what they never replace.
4. Taken. The date is read again at Start and at Try again and is the day of opening; midnight and a clock set back are tested.
5. Taken, by leaving the post out: the window looks at a locked slot. A thread that cannot start, a close during the making and an exhausted making have an answer and a test.
6. Taken. The credit of the day's puzzle uses the proof too. A foreign puzzle in the file is proved in full once, which is stated as the one save that can wait.
7. Taken. The scheduler itself is tested, with its order, its refill and different puzzles.
8. Taken. Focus, keys, the clock, what Try again repeats, and the three faces under scale, text size and contrast are named.

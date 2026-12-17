## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: codex
- Writer model: gpt-6.3-astra
- Run: 2026-12-17T06:48:59Z
- Candidate: f841cc48347d2150cf6cfa2753d911c1a8572722
- Effort: medium
- Lenses: plan
- Lines: 26
- Digest: d947741d16238dfc

1. **P1.** Save failures can silently lose progress. Path: A full disk, read-only file, denied folder access or sharing violation prevents a save, or a temporary read failure makes an existing save appear absent. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:299,304,310-312` and pinned SDK `include/impossible/file.h:10-18,23-25,40-45`. Extend the threat model and require distinct read, corruption and write outcomes, preservation of the previous save, an unsaved-state notification and retry after recovery. Test each failure and subsequent successful read-back. Assign the visible notification to §22.

2. **P1.** The corruption tests accept invalid data. Path: A damaged save contains a changed digit, history length, date, statistic or checksum. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:303,307-308` and `engine/game.h:5-18`. The prefix and random-file checks accept either a clean start or data without specifying which is correct. Require checksum verification, bounded decoding, semantic validation of all restored state and rejection without partial publication. Test corrupted valid saves, checksum-valid invalid state, oversized files and every truncated prefix with explicit expected outcomes.

3. **P1.** Future-version protection covers only an unknown field. Path: A player opens a save written by a newer Sudoku release whose format the older release cannot decode. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:299,307-311`. The older release can classify it as damaged or overwrite it while starting clean. Define compatible and incompatible versions, preserve unknown field contents through edits, protect incompatible files from replacement and test both paths through actual saves and restarts.

4. **P1.** Completion can credit the same puzzle repeatedly. Path: A player solves a puzzle, undoes the final digit and redoes it, or resumes a completed puzzle. Evidence: traced `engine/game.c:90-99,172-173,189-190` and `todo/01-sudoku/TODO-01-sudoku.md:235,306-307,709`. Redo returns `FINISHED` again. Define and persist the completion-credit state, specify replay and restart semantics, and test that solved counts, hint-free counts, averages, best times and streaks receive exactly the intended credit.

5. **P1.** The interrupted-write proof can pass without saving anything. Path: The program is killed during its first save or while replacing an existing save. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:304,310` and pinned SDK `include/impossible/file.h:40-45`. A writer that always leaves the old file passes the stated assertion. Require successful uninterrupted replacement, distinct known snapshots, first-save recovery, interruption at actual write and replacement boundaries, and byte-exact read-back. Verify subsequent saves still work after abandoned temporary files.

6. **P1.** Concurrent writers have no defined publication protocol. Path: Two running copies autosave different games, close in a different order or encounter a damaged file simultaneously. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:310-312,709` and pinned SDK `include/impossible/file.h:40-51`. Require distinct temporary names, final publication on close, protection against quarantining another writer's replacement and a two-process test with controlled overlapping writes, reads and both close orders. Assert the exact winning snapshot.

7. **P1.** Damage recovery can overwrite evidence or repeat indefinitely. Path: Another damaged save already occupies `.damaged`, or the folder refuses the move. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:25,311,706-712`, `design/SPEC.md:147` and pinned SDK `include/impossible/file.h:50-51`. Specify collision-safe preservation, failed-quarantine handling and protection against overwriting unpreserved bytes. Test repeated starts, exact retained bytes and exactly one notification per incident. Reconcile the Outcome's promise that progress survives damage with the specified clean start.

8. **P1.** The storage location is unowned. Path: A player launches Sudoku from a different working directory or for the first time without an existing application folder. Evidence: traced `design/SPEC.md:147` and `todo/01-sudoku/TODO-01-sudoku.md:27,304,310,709`. Require resolution and creation of the user's own Sudoku folder through the SDK, a stable single save location and restart tests from different working directories. Define folder-creation failure handling.

9. **P2.** Round-trip equality does not prove a playable restored game. Path: A player closes after undoing several moves, wrapping the history buffer, eliminating candidates or disclosing a hint without placing a digit. Evidence: traced `engine/game.h:5-18,37-42`, `engine/game.c:20-34` and `todo/01-sudoku/TODO-01-sudoku.md:235,272,307,709-710`. Require actual-file restoration of selection, live history and redo cursor, solved state, puzzle origin and level, logical exclusions and hint usage. Exercise undo, redo, branching, subsequent hints and elapsed time against an uninterrupted game, rebasing the monotonic clock on resume.

10. **P2.** The statistics model can miss required counting rules. Path: A player uses Fill, receives wrong-entry feedback, reveals only the first hint, plays an older daily puzzle or finishes across midnight. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:172-173,272,306` and `design/SPEC.md:132`. Specify the independent model's cases, all five levels, empty levels, time units and averaging rules. Exercise real game and daily completion functions, including restored dates, duplicate credit, missed days and hint classification. A script of 500 ordinary completions alone cannot establish these rules.

11. **P2.** The build checkpoint does not establish that the storage tests run. Path: The implementation adds the two named source files while the existing build continues compiling its explicitly enumerated sources. Evidence: traced `CMakeLists.txt:5-10` and `todo/01-sudoku/TODO-01-sudoku.md:303-315`. Add the engine codec to the shared engine, link the file adapter into the application and native storage tests, and register the real-file, interruption and concurrency tests with the executed build. Require separate planted failures for counting, validation, preservation, replacement and recovery. Keep system calls outside the engine and exercise the Windows adapter through the SDK.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

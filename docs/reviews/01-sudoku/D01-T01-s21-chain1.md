# D01 T01 §21 review findings

## Plan self-check:

1. The state Settings is reached by the menu's command with the settings of the session, and compared element by element and pixel by pixel. Demo switches fail because one switch that stands the other way must change the frame.
2. Close, Escape, a failed save, a lost focus, a second contact and a press outside the theme's menu each have their result.
3. What each device and key does on a switch, on the theme's button and on Close is named, and what stays behind the dialog.
4. `Preferences`, `game.auto_check`, `save_publish`, `appearance`, `im_toggle`, the menu's radio entries and `im_window_set_theme_mode` exist with these results. The SDK has no combo box (its D05 T01 §11 is open), so its menu is used.
5. `src/settings.c` and `tests/settings_tests.c` are new. `PICK_SETTINGS` reaches nothing yet but `View.feedback`.
6. No saved format changes: all seven fields exist and are checked on reading.
7. Each setting off and on, all at their first value, all turned, in play, after the end, in the entry and in a contrast theme are tested.
8. The window's thread owns the settings and the file. Another process that holds the file is tested as each save fault is.
9. The tests build in WSL and run as Windows programs from both sides on the private desktop.
10. The only write is the session, through the existing atomic writer.
11. Each item names its action, its proof and its cheaper substitute; files are named in the items and the corrections.
12. An ended process leaves the old setting or the new one, never a broken file. Turning a switch back is the way back.
13. The threat model names device order, DPI, theme, contrast, scale and focus changes, held files, failed saves and contacts that cross into the dialog.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T05:55:34Z
- Candidate: 41de33b1a8ae2dcbcc40349851018bfd4c4bc8d2
- Effort: medium
- Lenses: plan
- Lines: 22
- Digest: bf6c5f8b6f2527e7

1. **P2.** Check as I go has an impossible acceptance condition. Path: A player enables checking with a wrong digit already present, or while entering a puzzle. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:891,899,913,918,921` and `engine/game.c:203-209`. The required immediate background change contradicts the stated behaviour. Test that existing entries remain untouched, the next locally legal wrong digit produces feedback only when enabled, and checking begins after Start in entry mode.

2. **P2.** Highlight the same digit omits its notes consumer. Path: A player disables highlighting while matching pencil marks are visible. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:891,918`, `design/layout.json:2259-2260` and `src/grid.c:70-74`. The existing preference controls matching square fills while note emphasis is unconditional. Resolve the discrepancy with `design/sudoku.html:258` and specify and test selected-digit and locked-digit note emphasis independently.

3. **P2.** Count digits left has a contradictory draft requirement. Path: A player changes the setting while typing their own puzzle. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:789,899,918,921` and `src/keys.c:85-95`. Draft keys must remain free of counts. Require that invariant in both switch positions, verify the preference takes effect on Cancel and Start, and verify hiding counts never enables an exhausted digit in play.

4. **P2.** Hidden timer accounting and clock resumption lack a behavioural test. Path: A player hides the timer during a running puzzle, closes Settings, continues playing and finishes. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:887,893,899,918`, `design/layout.json:2271-2272` and `src/window.c:305`. An immediate frame comparison passes even if elapsed time subsequently stops. Test elapsed time across opening and closing, hidden play, redisplay and completion statistics, including an initially stopped clock.

5. **P2.** Modal focus restoration and input cancellation are incomplete. Path: A keyboard user dismisses the theme menu or Settings, or a touch drag crosses a monitor DPI change before release. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:887,889,897,899,908` and `design/SPEC.md:79-81`. Specify and test focus returning to the theme button and the originating page, cancellation of gestures invalidated by scale changes, and suppression of the dismissing event so it cannot activate an underlying control.

6. **P2.** Theme verification can miss a broken live system-following path. Path: A player selects Use system setting, changes Windows appearance, then enters and leaves contrast mode. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:895,899,914,919,924`, `src/main.c:35-38,180-183` and `design/SPEC.md:70`. Choosing all three entries and capturing fixed themes does not prove live following. Require transitions with the dialog open and after restart, checking the selected radio entry, button caption, page, dialog and native frame, including an explicit override that must ignore ordinary Windows theme changes.

7. **P2.** Save recovery proof does not distinguish immediate publication from delayed publication. Path: A player changes a setting, encounters a sharing violation, changes another setting and closes the window. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:893,899,920-921`, `src/store_file.c:136-141,174-182` and `src/main.c:12-16,146-149`. A successful eventual restart could pass with a close-only implementation. Require independent read-back before closing, failed-write preservation of the previous file, retention of both pending changes, and separate recovery tests through the next edit and close. Verify the waiting puzzle survives each draft recovery path.

8. **P2.** The threat model omits material storage failures. Path: Windows runs out of disk space, replacement fails, a process terminates during publication, or a newer save appears before a settings retry. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:908,920`, `design/SPEC.md:151-153` and `src/store_file.c:95-115,131-141`. Extend the model to cover interrupted and failed publication, incompatible and damaged input, and concurrent file changes. Bind the settings integration to §8's existing preservation and recovery guarantees.

9. **P2.** The checkpoint cannot establish production reachability or execute the behavioural proofs. Path: A developer supplies a Settings capture scene while More dispatch remains disconnected, or leaves the new settings test source outside the build. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:899,912,924`, `tools/check_native.py:207-226,231-246`, `tests/capture.c:451-457` and `CMakeLists.txt:9-13`. Require registration of the Settings capture and test sources, execution of the settings, storage and live-window tests, and a production More → Settings interaction that fails when dispatch is removed. The screenshot checker alone cannot prove that interaction.

LENS plan: findings
HIGHEST: P2
PLAN: gaps
OVERALL: needs-attention

## Answers to the plan review

1. Accepted. Check as I go changes no square; the next wrong digit that breaks no rule is told while it is on, and after the entry it begins with Start. The item says so.
2. Accepted, and decided for the setting's own words "And its notes": it governs the notes of the chosen digit too, which `src/grid.c` shows strong today whatever is set. A locked digit's notes stay strong. The prototype leaves them strong always; the words that a person reads win.
3. Accepted. The entry shows no counts either way, Cancel and Start show the setting, and an exhausted digit stays unavailable without its count.
4. Accepted. Time over opening, closing, hidden play, showing again and the finished puzzle's statistics is tested, also with a clock that stood.
5. Accepted. Where the focus goes, what a closing press does under the dialog and what ends a drag are stated and tested.
6. Accepted. Live following is tested with the dialog open and after a restart, with the kept choice in the button and the menu, and an own choice that ignores Windows' light and dark.
7. Accepted. The file is read while the dialog is open, a failed save keeps the old file and both changes, and the next edit and the closing are each tried as the way back.
8. Accepted. The threat model names them and §8's rules are bound to it.
9. Accepted. The build, the test runner and the capture are named, and the live test opens Settings from More.

# Sudoku visual contract

[Approved interactive design](sudoku.html) · [Reference states](frames/) · [Fixture replay](check_preview.py)

The original offline preview approved on 2026-12-16 defines the client layout and interactions. Keep its embedded Selenium UI fonts, SDK symbols, identity and licence notices intact. Use the native C solver, generator, grading, hints and storage in production. The browser bank, answer strings, clock fixtures and example progress belong only to the preview and tests.

## Windows 11 window contract

Every primary window, secondary window and dialog uses the Impossible SDK Windows 11 host and Impossible UI title bar appropriate to its role. Use one caption with SDK icon and title placement, reserved system button bounds, border, corners, backdrop and active, inactive, maximized, restored, theme and DPI states. Follow the host for drag, double-click, resize, system menu, Alt+Space, minimize, maximize, restore and close where supported. Place app actions in SDK title content slots clear of drag and caption hit areas. Preserve their focus order, glyphs, interaction and accessible names. New controls follow the SDK Windows 11 templates. The existing approved Sudoku controls retain their custom appearance and behaviour.

The preview header occupies y=[0,42), including top padding. Keep the theme toggle. At the reference width the client starts with 12 px above the toolbar. Preserve the difficulty picker, clock, puzzle actions, grid, tool and number rows, hints, footer and dialog actions. Coordinates elsewhere in this document refer to the original preview. Map each content point (x,y) to (x,y−42) relative to the first row below the SDK caption at 96 DPI. Scale edges once. Add the measured SDK insets to size the outer window. Preview decoration, title measurements and desktop shadows are illustrative.

The import pin `a5ddf3e5de0a97b91c9dbed7552184d213d7b8f1` lacks the SDK TitleBar from SDK D05 T01 §27. Use the delivered, verified SDK pin and its `tools/winui/pin.json`, WinUI reference cases and gallery metrics when available. Record the revision and state. Continue client work independently. Never draw a substitute caption.

Keep the original PNGs intact. Build deterministic targets from the approved content layer before outer clipping, the approved app actions in their SDK slots and the independently measured SDK window reference. Compare the complete client, SDK chrome and assembled window at native size. Check both seams, corners, caption buttons and hit tests across scales. A one-pixel shift, duplicate title, overlapped action, missing target or stale candidate fails. Require zero differing pixels at 96 DPI for deterministic targets. No masking, scaling or accepting native output as its own reference. Until the SDK references exist, full-window parity stays open.

## Grid and controls

![Playing](frames/playing-dark.png)

The 96 DPI reference is 450 px wide with 16 px side gutters. The following coordinates are relative to the native content origin below the SDK title bar. Use shared fractional edges for paint, touch and hit testing and round only after applying DPI/96. Keep the board square. At narrow widths preserve all nine columns, scale from the available width, and allow vertical scrolling with focused controls in view.

| Element | x, y | Width × height in px |
| --- | --- | --- |
| Difficulty, clock, pause, new puzzle | 16, 12 | 418 × 34 |
| Board | 16, 60 | 418 × 418 |
| Actions | 16, 490 | 418 × 53 |
| Digit keys | 16, 555 | 418 × 48.484375 |
| Footer at rest | 16, 619.484375 | 418 × 22 |

Use nine equal tracks per board axis with 1 px gaps, 2 px separators at the thirds, 9 px board corners and a 1 px outline. Lay out notes on a 3 × 3 mini-grid with 2 px insets. Digit keys have 1% content-width gaps, 7 px radii and a 2 px lower shadow. Messages go between keys and footer with 12 px upper margin and padding. They expand the content without moving the board relative to the toolbar. Preserve the active cell on resize and theme change.

Use Selenium UI Regular and Semibold. At reference width, labels are 13 px, timer 16 px tabular, difficulty 18 px semibold, cells 6.2% of content width, notes 2.9% and digit keys 5.8%. Use the 20 px Regular Impossible Symbols enumerated in `check_preview.py` through the SDK. Keep the identity in `identity/icon-64.png`. The preview CSS defines remaining metrics and state colours.

| Role | Dark | Light |
| --- | --- | --- |
| Content / fixed digit | #1e2936 / #f3f7fc | #edf2f6 / #192c40 |
| Square / minor rule | #273545 / #3c4d60 | #ffffff / #d4e0eb |
| Major rule / secondary | #7590a9 / #b8c9db | #829ab2 / #526980 |
| Peers / same digit | #30465a / #265c72 | #e4eff9 / #bbdef9 |
| Player digit / selection | #72e3ff / #70def9 | #0068ba / #126ac4 |
| Hint / conflict | #ffac61 / #ff9797 | #a64800 / #b52138 |

## Interaction and recovery

- Select by pointer, touch or wrapped arrow keys. Highlight the row, column, box and matching digits. Expose row, column, fixed state, digit, notes and errors to assistive technology. Keep visible keyboard focus, labelled actions, high contrast, underlined conflicts and announced feedback.
- Enter 1 through 9 from the pad or keyboard. Protect clues. Notes (N) toggles pencil input. Erase with Delete, Backspace or 0. Clear the placed digit from peer notes. Undo and redo restore the entry, selection and affected notes together. Clear redo on a new edit. Disable unavailable commands.
- Check identifies an incorrect entry or confirms progress. Hint (H) guides attention, explains the deduction, then shows the digit. Apply is explicit and undoable. Close or Escape leaves the puzzle unchanged. Handle wrong entries before offering a deduction.
- Easy and Medium are the illustrated grades. Keep every native grade. Start time on play. Pause hides the grid and freezes time. Resume restores it. Confirm replacing edited progress before a new puzzle or grade change. Cancel restores the current grade, board and clock. Completion freezes the timer and shows elapsed time. Undo permits recovery.
- Restore entries, notes, puzzle identity, selection, elapsed time, grade and preferences across restarts. Test a clean profile, a saved game, interrupted writes, unreadable data and safe recovery. Never expose a paused board behind a dialog. Use SDK dialog chrome and preserve the approved content and actions.

## Pixel acceptance

Run `python3 design/check_preview.py` with Python Playwright, Chromium 159.0.8154.6, Pillow and the sibling SDK checkout. The optional argument is an alternate SDK checkout. The script verifies the original preview only. It replays the exact fixture indices, actions and frozen elapsed times from `STATES` at scale 1 with a 550 × 960 viewport in English. Use full rasterization and full swaps as configured in the replay to avoid partial repaint differences at the rounded board corner. Wait for both fonts. Keep the pointer outside. Repeat every state in dark and light.

| States under `frames/` | PNG size | Reference |
| --- | --- | --- |
| ready, playing, notes | 450 × 700 | [Notes](frames/notes-light.png) |
| conflict, solved | 450 × 796 | [Solved](frames/solved-dark.png) |
| where, why, digit | 450 × 800 | [Reason](frames/why-light.png) |
| paused, replace | 550 × 960 | [Pause](frames/paused-dark.png) |

The first three rows capture the article. Dialog images capture the viewport to document occlusion and modal behaviour. Use the dialog content and underlying client state with SDK-owned modality and frame metrics. The viewport size is never a native window size.

For native evidence, drive the same 20 states from the compiled candidate with isolated test data. Compare against the Windows 11 window contract above. Save candidate and SDK revisions, binary identity, state, scale, actual PNGs, changed pixel counts and difference images. Reject missing states, a single changed pixel or incorrect dimensions. Also exercise keyboard, pointer, touch, high contrast, narrow sizing, live DPI changes and 125%, 150%, 200% and 300% scale. The screenshots establish no native pass by themselves.

# Sudoku design contract

[Live design](sudoku.html) · [Frames](frames/) · [Every element](layout.json) · [Checker](check_design.py)

Approved by the operator on 2026-12-17: "approve all 3 designs, import the designs for a pixel-perfect 1:1 implementation". It replaces the design of 2026-12-16 whole. 

`sudoku.html` is the design and works: open it and use it. This file says what in it is binding and what a page cannot show. Where the two disagree about the look, the page wins; about behaviour, this file wins. Either way the other is corrected in the same commit. All measures are pixels at 96 DPI.

## Window

The window is the Windows 11 window that Impossible SDK gives every program. Nothing of it is drawn here.

- Title bar 32 px high; icon 16 x 16 at x = 16; title at x = 48 in 12/16 Regular; at least 48 px of free space to drag by. Values are those of the SDK's `TitleBar`.
- Minimise, maximise, restore and close are Windows' own, 46 x 32 each, with snap choices on the maximise button. The red of close, the rounded corners of 8 px, the border and the shadow are Windows' too.
- In an inactive window the title is `TextFillColorTertiary`, the icon half as strong and the surface `SolidBackgroundFillColorBase`.
- The surface runs at 160 degrees, dark `#1f2936`, `#1b232f` at 55 percent, `#1a2434`; light `#eef4fa`, `#eaf0f7` at 55 percent, `#e6eef8`. With Windows' transparency on, the SDK's Mica lies under it and it covers 80 percent; with transparency off it covers all. Frames are taken with transparency off.
- Flyouts are acrylic where the SDK has it. In a frame they have a plain fill, `#2b323c` in dark and `#f9fbfd` in light.

## Colours

| Name        | Where                              | Dark        | Light       |
| ----------- | ---------------------------------- | ----------- | ----------- |
| `dialogtop` | Dialog, upper part                 | `#ffffff0d` | `#ffffffff` |
| `flyout`    | Flyout, over acrylic               | `#2b323cf7` | `#f9fbfdfa` |
| `frame`     | Window border, drawn by Windows    | `#4a545f80` | `#1c3a5c4d` |
| `cyan`      | Accent: chosen, on, operators      | `#6be4fb`   | `#006a86`   |
| `orange`    | Second accent: the one thing to do | `#ffa95c`   | `#b64d00`   |
| `key`       | Key, number                        | `#ffffff14` | `#ffffffe6` |
| `key2`      | Key, other                         | `#ffffff0b` | `#ffffff8c` |
| `hot`       | Key under the pointer              | `#ffffff1c` | `#ffffff66` |
| `line`      | Hair line                          | `#ffffff17` | `#0b254017` |
| `sq`        | Square                             | `#222d3a`   | `#fff`      |
| `ln`        | Line between squares               | `#ffffff1f` | `#cfdce8`   |
| `blk`       | Line between boxes                 | `#8ba7c3`   | `#7c96b1`   |
| `peer`      | Row, column and box                | `#2c4453` | `#dcebf8`   |
| `match`     | Same digit                         | `#3d697b` | `#afd8f7`   |
| `pick`      | Chosen square                      | `#70def9`   | `#0f64bd`   |
| `warn`      | Clash                              | `#ff9b96`   | `#b3221c`   |

The button that matters most runs from `#ffb267` to `#ff9a3d`, its text is `#231504`. There is at most one in a view. Colours that Windows names are taken from the SDK by name:

| Windows resource                  | Dark        | Light       |
| --------------------------------- | ----------- | ----------- |
| `TextFillColorPrimary`            | `#ffffffff` | `#000000e4` |
| `TextFillColorSecondary`          | `#ffffffc5` | `#0000009e` |
| `TextFillColorTertiary`           | `#ffffff87` | `#00000072` |
| `TextFillColorDisabled`           | `#ffffff5d` | `#0000005c` |
| `SubtleFillColorSecondary`        | `#ffffff0f` | `#00000009` |
| `SubtleFillColorTertiary`         | `#ffffff0a` | `#00000006` |
| `ControlFillColorDefault`         | `#ffffff0f` | `#ffffffb3` |
| `ControlFillColorSecondary`       | `#ffffff15` | `#f9f9f980` |
| `ControlFillColorTertiary`        | `#ffffff08` | `#f9f9f94d` |
| `ControlStrokeColorDefault`       | `#ffffff12` | `#0000000f` |
| `ControlStrokeColorSecondary`     | `#ffffff18` | `#00000029` |
| `ControlStrongStrokeColorDefault` | `#ffffff8b` | `#00000072` |
| `ControlAltFillColorSecondary`    | `#00000019` | `#00000006` |
| `SolidBackgroundFillColorBase`    | `#202020ff` | `#f3f3f3ff` |
| `CardBackgroundFillColorDefault`  | `#ffffff0d` | `#ffffffb3` |
| `CardStrokeColorDefault`          | `#00000019` | `#0000000f` |
| `DividerStrokeColorDefault`       | `#ffffff15` | `#0000000f` |
| `SurfaceStrokeColorFlyout`        | `#00000033` | `#0000000f` |
| `SurfaceStrokeColorDefault`       | `#75757566` | `#75757566` |
| `SmokeFillColorDefault`           | `#0000004d` | `#0000004d` |
The selected digit uses the following foreground. The dark peer and match fills above are the final sRGB mixes of the chosen square over the ordinary square at 13 and 34 percent, as rendered by the approved page.

| Name | Where | Dark | Light |
| ---- | ----- | ---- | ----- |
| `selectedText` | Selected digit | `#0d2636` | `#ffffff` |

The theme follows Windows until the person chooses one. In a Windows contrast theme only system colours are used: text on window, highlight for what is chosen, button colours for keys and buttons, grey text for what is disabled. Nothing may be told by colour alone. A clash is underlined, a colour has the sign ●, ▲ or ■ in the corner of its square.

## Type and symbols

- Selenium UI in Light, Regular, Semibold and Bold, embedded from Impossible Fonts. Body is 14/20, small 12/16, the first row's heading 18/24 Semibold, a dialog's heading 20/28 Semibold. All numbers that change have digits of one width.
- Every symbol is an Impossible Symbol of the pinned SDK, 16 px in menus and buttons, 18 px in the first row. `check_design.py --symbols` compares the page with the SDK commit it names. The program's own icon comes from Impossible Icons through `identity/`.

## Controls

Buttons, switches, fields, menus, dialogs and cards are the SDK's, with the measures of WinUI: button 32 high, radius 4; menu item 32 high in a flyout of radius 8 that opens 4 px below its button and stays inside the window; dialog at most 360 wide over a smoke layer, with its buttons sharing the width. Rest, pointer over, pressed, disabled and focus come with them. Focus is a 2 px ring, 1 px outside, shown for the keyboard only.

Escape closes what was opened last: menu, then dialog. A click beside a menu closes it. After closing, the focus is back where it was.

## Layout

450 wide and 656 high. From the top: a row of 40 with the level as heading and menu, time, pause, New puzzle and More; the grid with 16 at its sides, square, radius 8; six tools in a row of 52; the nine digits; the message, when there is one; a foot of 40 with the place, a bar of progress and how many are to go. A message makes the window taller and never moves the grid.

Sizes inside follow the width of the grid, so that a larger window makes all of it grow: digit 6.2 percent, note 2.9, key 12.4 high with digits of 5.8 and gaps of 1. In a window of w x h the grid is as wide as the smaller of w - 32 and the larger of 418 and (h - 302) / 1.124, in whole units, and stands in the middle: 692 in 1920 x 1080. The tools, the texts, the lines and the radii keep their size. The first row and the foot stay at the ends of the window, over its whole width.

The least window is 320 x 320, where a digit key is 29 wide. Nothing is cut. In a narrow row first the time goes under the level, then New puzzle shows its symbol alone in 40 x 36, then the level is in 14. Two buttons of a message that do not fit side by side stand in two lines, the orange one below. What is too tall scrolls between the row and the foot: by wheel, touch pad, finger, pen, Page Up, Page Down, Home, End and a bar of 3 at the right, and by itself to a new message, the control with the keyboard's focus or the chosen square when one of them changes. Larger text or another width keeps the last two in view. Only the chosen square gives way to a player who is scrolling at that moment. The calendar has rows of 32 to 40, so that six weeks fit into a height of 312.

## Grid

- Lines of 1 between squares in `ln`, of 2 between boxes in `blk`.
- Clues are in primary text, entries in cyan, both Semibold. Notes stand 3 x 3 in Regular; those of the chosen or locked digit are Bold and orange.
- The chosen square is `pick` with dark digits (white in light). Its row, column and box are tinted, the same digits more strongly. Both can be turned off.
- A clash is `warn` and underlined, for entries and never for clues. Of one's own puzzle all are.
- A colour lies as a tint over the square's state, orange, green or violet, with a mark of 6 in a corner without a note: a circle, a triangle and a square. C goes through the three and none.
- A hint's square has an orange ring of 3.

## Keys

- Undo, Redo, Erase, Notes, Check, Hint. Notes is cyan on its fill while on. Hint is orange. Each is disabled when it could do nothing.
- A digit has the number left under it and is disabled at none. A double click, a long press or Shift with the digit locks it: ring of 2, the foot says "Tap squares to place 3", and each empty square that is chosen takes it, until the same again or Escape.

## Rules

- Levels are named by the reasoning a puzzle needs: Easy singles, Medium pairs, Hard pointing and boxes, Expert wings and fish, Master chains. Every puzzle has exactly one solution and never needs a guess. The page's puzzles above Medium are stand-ins for the generator's.
- The puzzle of the day is made from its date, the same on every machine: Monday Easy, Tuesday and Wednesday Medium, Thursday Hard, Friday Expert, Saturday Master, Sunday Hard.
- A placed digit leaves the notes of its row, column and box. Undo brings them back.
- The clock starts with the first move and stops in pause and at the end. A replaced puzzle with entries is asked about first.
- With "Check as I go" a wrong digit is told at once; without it only a clash is seen, and a full grid is checked by itself.

## Messages

- Hint, three steps, each on its own button: "Look at row 4, column 7." with Why?; the reason with Show digit; "Row 4, column 7 takes 6." with Place it. A hint that only removes notes ends with Remove notes. When an entry is wrong that is said first.
- Reasons are whole sentences about rows, columns and boxes: "Its row, column and box already hold 1, 2, 3, 4, 5, 7, 8, 9. Only 6 is left." The name of a technique may follow in brackets and never stands alone.
- Check: "Everything is right so far.", "One number is wrong. The first is at row 2, column 3.", "2 numbers are wrong. ..."
- "That number is part of the puzzle.", "Erase the number before adding notes."
- End: "Solved in 07:56." with the best time of the level, Statistics and New puzzle.
- A new best: "Solved in 07:56. That is your best Easy time." A puzzle of one's own has no best time: "Solved in 07:56."
- A hint without a step: "No next step was found." A hint that cannot be shown: "This hint could not be shown."
- The day's last number while Windows gives no date: "Windows gave no date. Place the last number again."
- A last number whose result cannot be counted: "This result could not be saved."
- The file: "Your saved puzzle was damaged and could not be opened. A copy was kept.", "The saved file was damaged. A copy was kept, and your puzzle is saved again.", "Your last changes are not saved yet. Sudoku keeps trying.", "A newer Sudoku has changed the saved puzzle. Your changes here are not saved." They wait for a message of play to go. Under a finished puzzle "Solved in 07:56." stays and they take the place of its second sentence.
- Pause covers the grid: "Your puzzle is hidden. Time stopped at 02:38." and Resume. P and Escape do the same; nothing else can be pressed or typed meanwhile.

## One's own puzzle

The grid is empty, all squares take clues, tools are off and the clock stands at 00:00. "Type the numbers of your puzzle, then choose Start." Pasted text of 81 signs fills it. Start answers "This puzzle has more than one solution. Add a number that is missing." or "These numbers cannot be completed. Look for two alike in a row, column or box.", or begins. Cancel brings back the puzzle that was there, with its time.

- The foot counts the numbers: "0 numbers", "1 number". Numbers, the arrows, Delete and Erase work, and so do the menus and the settings.
- Ctrl+V reads the clipboard. A text that is no grid leaves the numbers as they are and says why: "The grid has fewer than 81 squares.", "The grid has more than 81 squares.", "Use digits, dots, spaces, tabs or line breaks only." or "The pasted text is too long. Paste only the grid."
- Without a text: "There is no text to paste." When the clipboard is refused: "The clipboard could not be read. Try again."
- Start also answers "This grid is already complete." or "This puzzle needs a solving technique that is not available.", and "This could not be saved. Try again." with the numbers kept.
- Numbers that were typed are not kept when the program closes. The puzzle that waits is.

## Menus

- Level: the five with their reasoning, Puzzle of the day with the date, Enter your own….
- Puzzle of the day starts today's. Its date, or Right on the entry, opens a calendar in which today and earlier days can be chosen.
- More: Fill in all notes, Colour this square, Start this puzzle again, Statistics, How to play, Settings. Start again and Enter your own… ask when there are entries.

## Dialogs

- New puzzle: "This replaces your current puzzle and its time." with Start and Cancel.
- Start this puzzle again: "This clears your entries, notes and time." with Start and Cancel.
- A question that throws something away begins with the focus on Cancel, and the orange button stays Start.
- A start again that cannot be saved: the question stays with "This could not be saved. Try again."
- When no puzzle is ready the same dialog goes on with "Making a Hard puzzle…" or "Making the puzzle of the day…", a bar in which a part moves and Cancel, which keeps the old puzzle. "This puzzle could not be made. Try again.", "This could not be saved. Try again." and "Windows gave no date for this puzzle. Try again." come with Try again and Cancel. The old puzzle goes only when the new one is saved.
- Statistics: best and average of each level, then solved, solved without a hint and days in a row. Times are cut to whole seconds, as on the clock. "Not yet" stands where there is nothing. Filling in all notes is not a hint.
- Reset… asks "Reset statistics?" with "This clears all times and counts, also the days in a row.", Reset and Cancel. Enter is Cancel, and a second click on the place of Reset… right after the first does nothing. A save that fails keeps every number and says "This could not be saved. Try again.".
- Statistics and How to play stop the clock while they are open and change nothing behind them. A dialog that is higher than the window keeps its title and buttons, and its text scrolls between them with a thin bar at the right. A value that has too little room stands under its name.
- Settings: theme, Mark clashes, Check as I go, Highlight the same digit, Highlight row, column and box, Count digits left, Show the timer. Each acts at once, on the page behind the dialog too, and is kept at once. None is a move: undo, the clock and the statistics do not know of it. What cannot be saved now is saved with the next change or at the end.
- The button of the theme opens a menu with Use system setting, Light and Dark, the kept one marked. In a Windows contrast theme the choice waits until that theme ends. Tab goes through the seven, Space turns a switch and does the same as Enter and Down on the button. A finger has 40 px of height for each. A card with too little room has its switch under its words, and the cards scroll as the text of Statistics does.
- The start: "Opening your puzzle…" with the same moving bar and Close, only when it takes longer than 300 ms. "Your puzzle could not be read. Another program may be using it." with Try again and Close. "This puzzle was saved by a newer Sudoku. It is kept as it is. Update Sudoku to open it." with Close. The page behind them is empty, no square is chosen, no button of it can be used, and its title is "Sudoku".
- "Close without saving?" with "Your last changes could not be saved.", Close and Cancel, only when the last save fails. Enter is Cancel. The window's own Close tries to save once more.
- Highlight the same digit includes its notes; the notes of a locked digit stay strong. Check as I go speaks of the next wrong digit, not of those that stand.

## Keyboard, touch and screen reader

- Arrows go round the edges. 1 to 9 enter, Delete, Backspace or 0 erases, N notes, H hint, P pause, C colour, Ctrl+Z undo, Ctrl+Y or Ctrl+Shift+Z redo.
- A square is told as "Row 4, column 7, notes 2, 6", with "fixed" for a clue. A clash is told when it is made, a hint as its text and the end as its message.


## Scale and contrast

Right from 100 to 300 percent, on screens of unlike scale and in all four Windows contrast themes. A box is its measure times the scale, rounded once at its edges, so that neighbours never overlap or part. A symbol is a square of whole pixels inside its box. Lines stay at least one real pixel. Text is laid out at its real size and never stretched. Nothing is cut.

Larger text in Windows, up to 225 percent, makes what is written larger and the title bar, rows, tools, keys, message, menus and dialogs grow with it. The digits and notes of the grid and the digits of the keys follow the width of the grid alone. Where the width does not suffice the level stands over the time and the buttons, the tools stand in two lines, and each key has the number that is left without the word. The foot scrolls with the page where less than 160 would be left for the grid.

In a contrast theme a button has the colours that Windows gives it at rest, under the pointer, held and switched off. A given digit is bold and one's own is regular. Notes on stands on the highlight, and under the pointer the two colours change places. In a pause every control but Resume is grey. The bar in the foot has no track.

## Keeping

Everything is kept in one file in the person's own program folder, saved as it happens and replaced in one step. A damaged file is set aside, told once and never in the way of a start. Nothing is sent anywhere.

- What comes back: the puzzle with entries, notes, colours, chosen square, every step back and forward, the time, the use of hints, the numbers and the settings. A message, an open menu or dialog, the lock and the notes switch do not. The clock stands until the next move.
- The time is saved with each move and when the puzzle is paused, minimised, locked away or Windows ends the session.
- The window comes back where it was, whole inside a screen that is still there: in the page's own size, in a size by hand, or maximised. A minimised window comes back as it was before.
- The file is read beside the window, which is there after 300 ms at the latest.
- Play never waits for the file. What could not be saved is tried again with each change and every five seconds, and after "Close" or a file of a newer Sudoku nothing is written any more.

## Left out on purpose

Printing, and variants with diagonals or extra boxes. The operator left both out on 2026-12-17.

## Acceptance

`python3 tools/check_native.py <state...>` draws the built program in each state and both themes, with the clock stopped, transparency off, reduced motion, 96 DPI and grey text smoothing, and gives frames and layout to `design/check_design.py --candidate`. A state passes when all four parts pass:

1. **Layout is exact.** Every element of `design/layout.json` is there and no other. Its box is within half a pixel; its text, size, weight, radius, ink and fill are equal.
2. **Every text and symbol is drawn.** Of the ink of each one that nothing covers, at most 60 percent may be missing or strange; an erased one measures 73 percent and more, a correct one at most 43.
3. **Fills are exact.** Away from text, symbols and edges no more than 0.05 percent of the pixels differ by more than 2 of 255.
4. **The whole frame is equal but for the smoothing of text.** At most 6.5 percent of the pixels differ by more than 16, 3.5 percent by more than 48 and 1 percent by more than 96, and the mean is at most 3.5.

With `--width 320` and `--width 756` it compares playing, all notes, colours and lock, and clash with the page replayed at that width, by the same limits, except that those over the whole frame are lower by 450/756 in the wider one, where the same edges stand in more area, so that a pixel's move is refused there too: at 756 with the foot at the end of a window that keeps room for a message, and at 320 below the first row, which there follows the rule under Layout.

Two correct renderers never smooth a letter alike, so a demand for zero different pixels can only be met by shipping the picture. The limits are about 1.5 times the most that was measured between Chromium on Linux and Edge on Windows with Windows' own text, over every state and both themes on 2026-12-17. All 28 Windows frames pass them. They are never raised to let a frame pass. The checker first proves itself: the same frame moved by one pixel, made three steps lighter, with a text erased, or with an element moved, missing or added has to be refused. The system buttons (138 x 32, top right) are Windows' and are left out.

While the program is being built, `--below-title` leaves out the title bar until the SDK's is hosted, and `--within` compares one element whose neighbours do not exist yet. The finished program passes every state without either.

Motion, sound, speed, scales, contrast and the screen reader are proved by the tests that `todo/` names.

| State | What it shows |
| --- | --- |
| Playing | Easy with four entries and notes in three squares, 02:38 |
| All notes | Medium with every note filled in |
| Hint | The reason, with the square marked |
| Clash | A 9 that is in the row already, and Check |
| Solved | Easy, finished in 07:56 |
| Paused | The grid hidden |
| New puzzle | The question before a puzzle is replaced |
| Own puzzle | Ten numbers typed |
| Difficulty menu | Five levels, the day and one's own |
| More menu | Notes, colour, again, statistics, help, settings |
| Colours and lock | Three colours, and 3 locked |
| Statistics | Numbers of a fixture |
| How to play | Rules and keys |
| Settings | All seven |

The states are fixtures for the checker. A new person never sees their numbers, times or entries, and a release cannot be started in one.

## How to change the design

Change `sudoku.html`, look at it, run `python3 design/check_design.py --write`, correct this file and commit the three together. A change of look needs the operator. `python3 design/check_design.py` replays the page and has to pass before and after.

## Licences

Selenium UI is under the SIL Open Font License 1.1, Impossible Symbols and the measures of WinUI under the MIT licence. Their notices go into the archive. The design itself is GPL-3.0-only, like the program.

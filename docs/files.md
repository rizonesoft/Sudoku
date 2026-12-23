# Your files
<!-- D01 T01 §8 -->

<!-- review -->
In review: The puzzle that waits. The program on `main` does it, and its last checks still run.
<!-- /review -->

Sudoku keeps one file on your PC and sends nothing anywhere. It has no account, and it calls no part of Windows that uses the network.

## Where is my puzzle?
<!-- D01 T01 §8, §18, §22 -->

In `%LOCALAPPDATA%\Sudoku\puzzle.sdk`. Paste `%LOCALAPPDATA%\Sudoku` into the address bar of File Explorer to open the folder.

The file has the puzzle with your digits, notes and colours, the steps that Undo can take back, the time, your settings and your statistics. Sudoku writes it after each move, and the time also when you pause. Close it whenever you like: the next start brings back the puzzle, its steps and the place of the window.

## What if a move cannot be saved?
<!-- D01 T01 §8, §22 -->

Sudoku says "Your last changes are not saved yet. Sudoku keeps trying." You can go on playing. It tries again by itself and with every move, for example until another program lets the file go or the disk has room. A power cut before that costs you what is not written yet.

When you close Sudoku and it still cannot write, it asks "Close without saving?". Cancel keeps the window and your puzzle.

## What is `puzzle.sdk.damaged`?
<!-- D01 T01 §8, §22 -->

If what is in the file is damaged, Sudoku tells you so, sets it aside under this name and begins with a new puzzle. If that name is taken, it uses `puzzle.sdk.damaged.1`, `puzzle.sdk.damaged.2` and so on. Nothing reads these copies again, so you can delete them.

## Why does Sudoku not open my puzzle?
<!-- D01 T01 §8, §22 -->

Three things stop it, and each leaves your file as it is.

- **"Your puzzle could not be read. Another program may be using it."** Close that program and choose Try again. It says the same when it cannot use its folder: look whether `%LOCALAPPDATA%\Sudoku` is a file or a folder that you may not write to, then rename that file or give yourself the right to write.
- **"This puzzle was saved by a newer Sudoku."** Start the newer Sudoku instead.

## How do I remove Sudoku?
<!-- D01 T01 §8 -->

1. Close Sudoku. While it is open it writes the file again.
2. Delete `Sudoku.exe`. The program is that one file, and nothing beside it belongs to it.
3. In `%LOCALAPPDATA%\Sudoku`, delete `puzzle.sdk`, `puzzle.sdk.lock`, `puzzle.sdk.damaged`, and `puzzle.sdk.damaged.1` to `puzzle.sdk.damaged.9999`, where they are there. If the PC went off while Sudoku was writing, there is also a file such as `puzzle.sdk.imtx-5d1c07a2-01dc73f0a1b2c3d4-0000001f.part`: after `imtx-` come 8, 16 and 8 of the signs 0 to 9 and a to f. Delete that one too.
4. Delete that folder if it is empty now. A file with any other name is not Sudoku's, however much it looks like one of these.

The third step deletes your puzzle, its steps, your settings and your statistics, and they cannot be brought back. Leave it out to keep them. Sudoku writes nothing else, and nothing to the registry.

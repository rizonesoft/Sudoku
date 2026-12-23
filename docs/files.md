# Your files
<!-- D01 T01 §8 -->

Sudoku keeps one file on your PC and sends nothing anywhere. It has no account, and it calls no part of Windows that uses the network.

## Where is my puzzle?
<!-- D01 T01 §8 -->

In `%LOCALAPPDATA%\Sudoku\puzzle.sdk`. Paste `%LOCALAPPDATA%\Sudoku` into the address bar of File Explorer to open the folder.

The file has the puzzle with your digits, notes and colours, the steps that Undo can take back, the time, your settings and your statistics. Sudoku writes it after each move. When that fails, because another program holds the file or the disk is full, you can go on playing: Sudoku tries again with the next move and when you close it, and the window stays open until the file is written. A power cut before that costs you what is not written yet.

## What is `puzzle.sdk.damaged`?
<!-- D01 T01 §8 -->

If what is in the file is damaged, Sudoku sets it aside under this name and begins with a new puzzle. If that name is taken, it uses `puzzle.sdk.damaged.1`, `puzzle.sdk.damaged.2` and so on. Nothing reads these copies again, so you can delete them.

## Why does Sudoku not open?
<!-- D01 T01 §8 -->

Three things stop it, and each leaves your file as it is. Another program may hold the file: close that program and start Sudoku again. A newer Sudoku may have written the file: start that newer one. Or Sudoku cannot use its folder: look whether `%LOCALAPPDATA%\Sudoku` is a file or a folder that you may not write to, then rename that file or give yourself the right to write. Sudoku closes again without a word in each case today.

## How do I remove Sudoku?
<!-- D01 T01 §8 -->

1. Close Sudoku. While it is open it writes the file again.
2. Delete `Sudoku.exe`. The program is that one file, and nothing beside it belongs to it.
3. In `%LOCALAPPDATA%\Sudoku`, delete `puzzle.sdk`, `puzzle.sdk.lock`, `puzzle.sdk.damaged`, and `puzzle.sdk.damaged.1` to `puzzle.sdk.damaged.9999`, where they are there. If the PC went off while Sudoku was writing, there is also a file such as `puzzle.sdk.imtx-5d1c07a2-01dc73f0a1b2c3d4-0000001f.part`: after `imtx-` come 8, 16 and 8 of the signs 0 to 9 and a to f. Delete that one too.
4. Delete that folder if it is empty now. A file with any other name is not Sudoku's, however much it looks like one of these.

The third step deletes your puzzle, its steps, your settings and your statistics, and they cannot be brought back. Leave it out to keep them. Sudoku writes nothing else, and nothing to the registry.

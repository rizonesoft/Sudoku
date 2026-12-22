# Your files

Sudoku keeps one file on your PC and sends nothing anywhere. It has no account, and it calls no part of Windows that uses the network.

## Where is my puzzle?
<!-- D01 T01 §8 -->

In `%LOCALAPPDATA%\Sudoku\puzzle.sdk`. Paste `%LOCALAPPDATA%\Sudoku` into the address bar of File Explorer to open the folder.

The file has the puzzle with your digits, notes and colours, the steps that Undo can take back, the time, your settings and your statistics. Sudoku writes it after each move, so a power cut costs you no more than the last one. If another program holds the file, Sudoku tries again with the next move and when you close it.

## What is `puzzle.sdk.damaged`?
<!-- D01 T01 §8 -->

If the file cannot be read, Sudoku sets it aside under this name and begins with a new puzzle. If that name is taken, it uses `puzzle.sdk.damaged.1`, `puzzle.sdk.damaged.2` and so on. Nothing reads these copies again, so you can delete them.

## How do I remove Sudoku?
<!-- D01 T01 §8 -->

1. Close Sudoku. While it is open it writes the file again.
2. Delete the folder that you started it from.
3. Delete `%LOCALAPPDATA%\Sudoku`.

The third step deletes your puzzle, its steps, your settings and your statistics, and they cannot be brought back. Leave it out to keep them. Sudoku writes nothing else, and nothing to the registry.

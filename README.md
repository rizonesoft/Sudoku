# Sudoku

A program for Windows and, later, Impossible OS, built on Impossible SDK. Status: started, no release yet.

## Build

Clone Impossible SDK beside this folder at the commit in `sdk.json`, then run this in Windows or WSL:

```
python ../SDK/tools/app_build.py .
```

Local Windows tests and native frame captures use the pinned SDK’s private desktop. From WSL, install Windows Python so `python.exe` is available through PATH or `where.exe`. The storage controller runs on the same invisible desktop as its child windows so it can exercise close and retry without taking keyboard focus.

`engine/` has no window and calls no Windows function. `src/` is the program around it.

## Design

[design/SPEC.md](design/SPEC.md) is the contract and `design/sudoku.html` the working design. `python3 design/check_design.py` compares the page with its frames; it needs Playwright with Chromium, Pillow and NumPy.

## License

GPL-3.0-only. See [LICENSE](LICENSE).

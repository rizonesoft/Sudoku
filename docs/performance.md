# Speed

Sudoku answers a key, a press or a hover in about 2 ms at 150 percent, and a click on a square in 13 ms. It draws only what changed.

## How long does an input take to its picture?
<!-- D01 T01 §28 -->

Measured on 25 December 2026 with `python3 tools/latency.py`, in a window of 675 by 984 pixels (150 percent), on a PC with other programs at work. "Before" is the program that drew its whole window for every change, measured on 22 December 2026.

| From | Before, median | Now, median | Now, 95th percentile |
| --- | --- | --- | --- |
| a hover | not measured | 4.0 ms | 5.6 ms |
| a press | 26 to 27 ms | 3.7 ms | 5.5 ms |
| a move off what is pressed | 26 to 28 ms | 2.6 ms | 3.5 ms |
| a click on a square | 26 to 28 ms | 13.9 ms | 16.6 ms |
| a press after 120 quick moves | 35 to 47 ms | 2.2 ms | 7.0 ms |
| a digit typed into a square | not measured | 8.1 ms | 11.4 ms |
| a click on the difficulty, to its menu | not measured | 27.6 ms | 32.3 ms |

A menu takes longest because it draws the whole window with its shadow; a click on a square changes the row, the column, the box and every equal digit with it.

The limit is 50 ms at the 95th percentile. `tools/latency.py` ends with 1 when one of the seven is slower in three rounds in a row, and with 2 when an input gets no picture or it could not measure.

## How is it measured?
<!-- D01 T01 §28 -->

`tools/latency.py` starts the released program on a private desktop with an empty folder for its file, so your own puzzle is not touched. It sends the message that Windows sends for an input, and asks the window when its next picture was shown. This is the measure of Impossible SDK (`tools/program_limits.py`). The time that the screen takes to light up is not in it.

## How is a part known to be right?
<!-- D01 T01 §28 -->

`part-tests` plays more than 2,000 events at random by mouse, pen, touch and keys, at 100, 150 and 300 percent, and at 125 percent in all four contrast themes. After each frame it draws the whole window a second time from nothing and compares every pixel. It also makes one part a pixel too small, forgets where the ring was, and forgets where it is now: each of these has to be noticed.

## What are the limits, and who holds them?
<!-- D01 T01 §29 -->

Every run of the tests holds them. The limits of `app.json` are read by Impossible SDK, which measures the program after each build. The others belong to the tools of this repository.

| What | Limit | Held by |
| --- | --- | --- |
| Hover, press and key to picture | 50 ms | `app.json` |
| The inputs above, 95th percentile at 150 percent | 50 ms | `tools/latency.py` |
| Start to the first picture, on any PC that builds it | 500 ms | `app.json` |
| Start to the first picture that answers, slowest but one of 20 | 300 ms | `tools/measure.py` |
| A kept puzzle is on the page | 2 seconds later | `tools/measure.py` |
| Processor time in ten seconds of rest | 10 ms | `app.json` |
| Private bytes and working set 10 s after start, at 100% and 300% | 40 MB each | `tools/measure.py` |
| Growth between 100 and 1,000 actions | 256 KB, 4 handles, no drawing or window object | `app.json` |
| Size of `Sudoku.exe`, and its private memory | what they were, plus a tenth | `app.json` |
| Pixels, frames and allocations of one input | see below | `tests/part_tests.c` |

A limit is made larger only with a measurement and its reason written here.

## How much work is one input?
<!-- D01 T01 §29 -->

A busy PC blurs a time, but not a count. `part-tests` counts what an input asks for until the page rests again, at 100 percent, where the whole window has 295,200 pixels. One frame, one allocation or a tenth of the pixels more fails.

| Input | Frames | Pixels | Allocations |
| --- | --- | --- | --- |
| The pointer moves to another digit | 1 | 6,528 | 119 |
| A digit is pressed | 2 | 15,602 | 349 |
| A digit goes into a square | 1 | 27,142 | 507 |
| A menu opens | 1 | 295,200 | 1,247 |
| The clock ticks | 1 | 1,632 | 78 |

A menu draws the whole window, because it lies over the page with a shadow.

## What if the PC is too busy to tell?
<!-- D01 T01 §29 -->

Then the answer is "not measured", with exit code 2, and never a pass. Exit code 1 always names the limit that was passed. The tools also refuse a `Sudoku.exe` that the build did not link last, or that is older than its sources.

## How is it known that a fault would be found?
<!-- D01 T01 §29 -->

`tests/test_measure.py` starts copies of the program with one fault each: a wait of 60 ms in one kind of input or in one frame of eight, a start that is 300 ms late, 48 MB that are held, a page that never rests, and memory, handles or windows that are lost. Each has to fail by the name of its limit. A drawing object cannot be lost from here, because a program reaches Windows only through Impossible SDK; the SDK plants that fault in a program of its own (`tests/test_program_limits.py` there).

## Release record
<!-- D01 T01 §26 -->

Each release archive has its own committed record in `docs/releases/<version>.md` written by `tools/package.py --record`, so recording a release updates only that single page. The figures below come from commit `3dcb00915fff4f9475c2443ac3439206d270e481` (SDK `f21a5a4623dde1c4db5f29cf93af096d4afb7ae5`, archive `0cd5cfaf231b1b7b5f5fe1b2cee4b3ea3a6ccd57604ee349ae35b2199d2c3d54`, program `a6d4696ec05b360b66c50cca3330738ed3377d4e4e91cc4a711fb9f5c56285b1`).

### Start, memory, and rest

Measured on Windows 11, build 26300.10253, 11th Gen Intel(R) Core(TM) i5-11600K @ 3.90GHz, 63.8 GB RAM.

Command: `tools/measure.py --program /mnt/r/scratch/s26-archive/Sudoku/Sudoku.exe --archive --commit 3dcb00915fff4f9475c2443ac3439206d270e481 --json /mnt/r/scratch/s26-measure.json`

- Slowest-but-one window start: 177.7 ms (limit 300 ms)
- Slowest-but-one puzzle ready: 498.6 ms (limit 2000 ms)
- New puzzle 100% private bytes / working set: 12.06 MB / 8.84 MB
- New puzzle 300% private bytes / working set: 26.83 MB / 23.35 MB
- Kept puzzle 100% private bytes / working set: 12.01 MB / 8.81 MB
- Kept puzzle 300% private bytes / working set: 26.78 MB / 23.33 MB
- Rest CPU seconds (new / kept): 0.0 / 0.0

### Endurance

Seed `20261226`, 20.0 minutes, 4000 frames, 345 saves, 9 restarts.

| Metric | Baseline | Final |
| --- | --- | --- |
| private bytes | 15151104 | 15151104 |
| kernel handles | 413 | 411 |
| GDI objects | 45 | 45 |
| USER objects | 52 | 51 |
| frame_p10_ms | 11.559 | 10.825 |
| frame_p95_ms | 15.203 | 14.835 |

The current release record is [docs/releases/0.9.0.md](releases/0.9.0.md).

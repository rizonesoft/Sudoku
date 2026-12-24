# Speed

Sudoku answers a press or a hover in about 2 ms at 150 percent, a click on a square in 13 ms and a typed digit in 16 ms. A menu opens in 27 ms. It draws only what changed.

## How long does an input take to its picture?
<!-- D01 T01 §28 -->

Measured on 23 December 2026 with `python3 tools/latency.py`, in a window of 675 by 984 pixels (150 percent), on a PC with other programs at work. "Before" is the program that drew its whole window for every change, measured the day before.

| From | Before, median | Now, median | Now, 95th percentile |
| --- | --- | --- | --- |
| a hover | not measured | 2.5 ms | 3.2 ms |
| a press | 26 to 27 ms | 2.1 ms | 3.4 ms |
| a move off what is pressed | 26 to 28 ms | 2.2 ms | 2.7 ms |
| a click on a square | 26 to 28 ms | 13.3 ms | 15.6 ms |
| a press after 120 quick moves | 35 to 47 ms | 2.0 ms | 3.2 ms |
| a digit typed into a square | not measured | 16.3 ms | 20.1 ms |
| a click on the difficulty, to its menu | not measured | 27.2 ms | 29.2 ms |

A click on a square takes longest because the row, the column, the box and every equal digit change with it. A menu takes longer still, because the whole window is drawn under its shadow.

The limit is 50 ms at the 95th percentile. `tools/latency.py` ends with 1 when one of them is slower in three rounds in a row, or when an input gets no picture, and with 2 when it could not measure.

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
| Private memory, and private working set, ten seconds after the start | 40 MB each | `tools/measure.py` |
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
| A menu opens | 1 | 295,200 | 870 |
| The clock ticks | 1 | 1,632 | 78 |

A menu draws the whole window, because it lies over the page with a shadow.

## Does it stay as quick after a long game?
<!-- D01 T01 §26 -->

`tools/soak.py` plays for 20 minutes with keys, mouse and wheel, in an order that it draws from a seed and prints. Two copies of Sudoku run beside each other. One is never closed and is measured each minute in the same state: a new Easy puzzle, nothing open. The other is closed and started again every two minutes, and has to come back with its puzzle.

At the end the first copy may have at most 2 percent, or two, more of each than after five minutes: private bytes, kernel handles, drawing objects and window objects. The lowest tenth of 200 repaints may take 10 percent longer. Of every 20 repaints one may take 50 ms or longer.

`tools/soak.py --control` shows that each of these is noticed. For three minutes each it plays with Sudoku and with three copies that have a fault: one loses 4 KB with each frame, one a handle, and one is 60 ms late with one frame of eight. The numbers of each release stand in its page under `docs/releases/`.

## What if the PC is too busy to tell?
<!-- D01 T01 §29 -->

Then the answer is "not measured", with exit code 2, and never a pass. Exit code 1 always names the limit that was passed. The tools also refuse a `Sudoku.exe` that the build did not link last, or that is older than its sources.

## How is it known that a fault would be found?
<!-- D01 T01 §29 -->

`tests/test_measure.py` starts copies of the program with one fault each: a wait of 60 ms in one kind of input or in one frame of eight, a start that is 400 ms late, 48 MB that are held, a page that never rests, and memory, handles or windows that are lost. Each has to fail by the name of its limit. A drawing object cannot be lost from here, because a program reaches Windows only through Impossible SDK; the SDK plants that fault in a program of its own (`tests/test_program_limits.py` there).

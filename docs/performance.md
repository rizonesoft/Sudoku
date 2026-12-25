# Speed

Sudoku answers a key, a press or a hover in about 2 ms at 150 percent, and a click on a square in 13 ms. It draws only what changed.

## How long does an input take to its picture?
<!-- D01 T01 §28 -->

Measured on 25 December 2026 with `python3 tools/latency.py`, in a window of 675 by 984 pixels (150 percent), on a PC with other programs at work. "Before" is the program that drew its whole window for every change, measured on 22 December 2026.

| From | Before, median | Now, median | Now, 95th percentile |
| --- | --- | --- | --- |
| a hover | not measured | 1.8 ms | 2.2 ms |
| a press | 26 to 27 ms | 1.7 ms | 2.8 ms |
| a move off what is pressed | 26 to 28 ms | 1.7 ms | 2.4 ms |
| a click on a square | 26 to 28 ms | 13.6 ms | 15.3 ms |
| a press after 120 quick moves | 35 to 47 ms | 1.6 ms | 29.3 ms |

A click on a square takes longest because the row, the column, the box and every equal digit change with it.

The limit is 50 ms at the 95th percentile. `tools/latency.py` ends with 1 when one of the five is slower in three rounds in a row, or when an input gets no picture, and with 2 when it could not measure.

## How is it measured?
<!-- D01 T01 §28 -->

`tools/latency.py` starts the released program on a private desktop with an empty folder for its file, so your own puzzle is not touched. It sends the message that Windows sends for an input, and asks the window when its next picture was shown. This is the measure of Impossible SDK (`tools/program_limits.py`). The time that the screen takes to light up is not in it.

## How is a part known to be right?
<!-- D01 T01 §28 -->

`part-tests` plays more than 2,000 events at random by mouse, pen, touch and keys, at 100, 150 and 300 percent, and at 125 percent in all four contrast themes. After each frame it draws the whole window a second time from nothing and compares every pixel. It also makes one part a pixel too small, forgets where the ring was, and forgets where it is now: each of these has to be noticed.

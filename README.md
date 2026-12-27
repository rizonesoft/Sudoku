<!-- page:head -->

<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="identity/banner-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="identity/banner-light.png">
  <img alt="Sudoku: Sudoku with a generator, a solver and hints that explain themselves, for Windows and Impossible OS." src="identity/banner-light.png" width="100%">
</picture>

<br>
<br>

[![Build](https://github.com/rizonesoft/Sudoku/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/rizonesoft/Sudoku/actions/workflows/build.yml)
[![License: GPL-3.0-only](https://img.shields.io/badge/license-GPL--3.0--only-blue.svg)](LICENSE)
[![Windows x64](https://img.shields.io/badge/Windows-x64-0078D4)](https://github.com/rizonesoft/ImpossibleSDK/blob/main/abi/tiers.json)
[![For Impossible OS](https://img.shields.io/badge/for-Impossible%20OS-1B6FE0)](https://impossibleos.co/)

[Website](https://sudoku.impossibleos.co/) · [Impossible OS](https://impossibleos.co/) · [Impossible SDK](https://sdk.impossibleos.co/) · [Impossible Brand](https://brand.impossibleos.co/) · [Impossible Icons](https://icons.impossibleos.co/) · [Impossible Cursors](https://cursors.impossibleos.co/) · [Impossible Wallpapers](https://wallpapers.impossibleos.co/) · [Impossible Sounds](https://sounds.impossibleos.co/) · [Impossible Fonts](https://fonts.impossibleos.co/) · [Impossible Iodine](https://iodine.impossibleos.co/)

</div>

Sudoku with a generator, a solver and hints that explain themselves, for Windows and Impossible OS.

<!-- /page:head -->

<!-- page:status -->

> [!NOTE]
> **Status: drift proof pending repair.** It is being built, and parts of it are missing.

<!-- /page:status -->

## What does it do?
<!-- D01 T01 §2, §3, §4, §5, §6, §7, §8, §13, §14, §15, §16, §17, §18, §19, §23 -->

<!-- page:what -->

- Hints that explain themselves: first where to look, then why, and only then the digit.
- New puzzles at five levels, each with exactly one solution, and a puzzle of the day.
- A puzzle from a newspaper can be typed in, checked and played.
- Play with a mouse, a finger, a pen or the keyboard alone. Screen readers such as Narrator can play it too.
- Notes, three colours, a digit that stays locked, and undo for every step.
- One small program: no installer, no account, and nothing is sent anywhere.

<!-- /page:what -->

<!-- page:screenshots -->

<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/playing-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/playing-light.png">
  <img alt="A puzzle being played: the grid with one square chosen, its row, column and box tinted, and under it the tools and the nine digits, each with how many are left." src="docs/screenshots/playing-light.png" width="450">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/hint-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/hint-light.png">
  <img alt="The second step of a hint: a square with an orange ring, and under the digits the reason. In row 6 every other empty square rules out 4." src="docs/screenshots/hint-light.png" width="450">
</picture>

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/screenshots/colours-and-lock-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/screenshots/colours-and-lock-light.png">
  <img alt="A locked 3 with a blue ring, and squares in three colours, each with a sign in its corner." src="docs/screenshots/colours-and-lock-light.png" width="450">
</picture>

</div>

<!-- /page:screenshots -->

## What works today?

<!-- features -->

| What | State |
| ---- | ----- |
| Play with mouse, touch, pen or keyboard | Works <!-- D01 T01 §13, §14, §15 --> |
| Notes, three colours, a digit that stays locked, undo and redo | Works <!-- D01 T01 §6, §14, §15 --> |
| Hints in three steps that say why | Works <!-- D01 T01 §7, §16 --> |
| Check for wrong digits, and clashes underlined as you go | Works <!-- D01 T01 §13, §16 --> |
| Fill in all notes, and start the puzzle again | Works <!-- D01 T01 §17 --> |
| The puzzle, its steps and its time are kept when you close the window | Works <!-- D01 T01 §8 --> |
| New puzzles at five levels, and a puzzle of the day | Works <!-- D01 T01 §3, §4, §18 --> |
| A puzzle of your own, from a newspaper | Works <!-- D01 T01 §5, §19 --> |
| Statistics, and help in the window | Works <!-- D01 T01 §8, §20 --> |
| Settings | Works <!-- D01 T01 §21 --> |
| Screen readers | Works <!-- D01 T01 §23 --> |
| Small windows, contrast themes and larger text | Works <!-- D01 T01 §24, §25 --> |
| A release to download | Not yet <!-- D01 T01 §26, §27 --> |

<!-- /features -->

"Works" means that it is on `main` and its section of the [roadmap](todo/implementation-plan.md) has been reviewed and verified. The table is written from the roadmap, never by hand.

## How do you play?
<!-- D01 T01 §14, §15, §16 -->

Choose a square and press a digit. The arrow keys, a mouse, a finger and a pen all do. [How to play](docs/guide/playing.md) has every key, how a hint works and what Check tells you.

## Where is my puzzle kept?
<!-- D01 T01 §8 -->

On your own PC, in one small file that Sudoku writes after each move. Nothing is sent anywhere. [Your files](docs/guide/files.md) says where it is and how to remove it.

## Can everyone use it?
<!-- D01 T01 §15, §23 -->

Every part of the page can be reached by keyboard alone. Screen readers such as Narrator read it and can play it. [Accessibility](docs/guide/accessibility.md) lists what works and what does not.

## How do you build it?

<!-- page:get -->

There is no download yet. Build it on Windows or in WSL, with Python 3.12 or newer (in WSL the command is `python3`):

```
git clone https://github.com/rizonesoft/ImpossibleSDK.git SDK
git clone https://github.com/rizonesoft/Sudoku.git Sudoku
python SDK/tools/bootstrap.py
python SDK/tools/app_build.py Sudoku
```

The two folders stand beside each other. The build uses the commit of Impossible SDK that `sdk.json` names.

<!-- /page:get -->

[Building and testing](docs/guide/building.md) has the tools it needs, the tests and where things are.

## License

<!-- page:licence -->

GPL-3.0-only. See [LICENSE](LICENSE).

<!-- /page:licence -->

The names and icons of the Impossible family belong to [Impossible Brand and Impossible Icons](identity/README.md).

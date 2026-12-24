<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="identity/banner-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="identity/banner-light.png">
  <img alt="Impossible Sudoku: Sudoku with a generator, a solver and hints that explain themselves. Beside the name, one row of a puzzle and the icon." src="identity/banner-light.png" width="100%">
</picture>

# Sudoku
<!-- D01 T01 §7, §8, §13, §16, §18, §19 -->

[![Commit checks](https://github.com/rizonesoft/Sudoku/actions/workflows/pre-commit-commits.yml/badge.svg?branch=main)](https://github.com/rizonesoft/Sudoku/actions/workflows/pre-commit-commits.yml)
[![License: GPL-3.0](https://img.shields.io/badge/license-GPL--3.0-1B6FE0)](LICENSE)
[![Windows 11 x64](https://img.shields.io/badge/Windows%2011-x64-0078D4)](docs/building.md)
[![Built on Impossible SDK](https://img.shields.io/badge/built%20on-Impossible%20SDK-262D3A)](https://github.com/rizonesoft/ImpossibleSDK)
[![For Impossible OS](https://img.shields.io/badge/for-Impossible%20OS-1B6FE0)](https://github.com/rizonesoft/impossible-os)

[How to play](docs/playing.md) · [Impossible SDK](https://sdk.impossibleos.co/) · [Impossible OS](https://impossibleos.co/) · [Impossible Brand](https://brand.impossibleos.co/) · [Impossible Fonts](https://fonts.impossibleos.co/) · [Roadmap](todo/implementation-plan.md)

</div>

Sudoku for Windows with hints that explain themselves. It is one small program with no installer, no account and no network, and later it will run on [Impossible OS](https://github.com/rizonesoft/impossible-os) too.

> [!NOTE]
> **Status: being built, no release yet.** You can build it and play as many new puzzles as you like, at five levels. You can also type in one from a newspaper. Small windows and contrast themes come next. The table below says what works.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/pictures/playing-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/pictures/playing-light.png">
  <img alt="A puzzle being played: the grid with one square chosen, its row, column and box tinted, and under it the tools and the nine digits, each with how many are left." src="docs/pictures/playing-light.png" width="49%">
</picture>
<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/pictures/hint-dark.png">
  <source media="(prefers-color-scheme: light)" srcset="docs/pictures/hint-light.png">
  <img alt="The second step of a hint: a square with an orange ring, and under the digits the reason. In row 6 every other empty square rules out 4." src="docs/pictures/hint-light.png" width="49%">
</picture>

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
| Small windows, contrast themes and larger text | Not yet <!-- D01 T01 §24, §25 --> |
| A release to download | Not yet <!-- D01 T01 §26, §27 --> |

<!-- /features -->

"Works" means that it is on `main` and its section of the [roadmap](todo/implementation-plan.md) has been reviewed and verified. The table is written from the roadmap, never by hand.

## How do you play?
<!-- D01 T01 §14, §15, §16 -->

Choose a square and press a digit. The arrow keys, a mouse, a finger and a pen all do. [How to play](docs/playing.md) has every key, how a hint works and what Check tells you.

## Where is my puzzle kept?
<!-- D01 T01 §8 -->

On your own PC, in one small file that Sudoku writes after each move. Nothing is sent anywhere. [Your files](docs/files.md) says where it is and how to remove it.

## Can everyone use it?
<!-- D01 T01 §15, §23 -->

Every part of the page can be reached by keyboard alone. Screen readers such as Narrator read it and can play it. [Accessibility](docs/accessibility.md) lists what works and what does not.

## How do you build it?

Clone Impossible SDK beside this folder and run one command.

In Windows:

```
python ..\SDK\tools\app_build.py .
```

In WSL, where Python is called `python3`:

```
python3 ../SDK/tools/app_build.py .
```

[Building and testing](docs/building.md) has the tools it needs, the tests and where things are.

## License

GPL-3.0-only. See [LICENSE](LICENSE). The names and icons of the Impossible family belong to [Impossible Brand and Impossible Icons](identity/README.md).

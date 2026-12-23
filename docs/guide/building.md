# Building and testing

One command builds Sudoku and runs its tests, in Windows or in WSL.

## What do you need?

- Python 3.12 or later and Git.
- [Impossible SDK](https://github.com/rizonesoft/ImpossibleSDK) in a folder named `SDK` beside this one. The build takes the commit that `sdk.json` names and fetches the compiler itself.
- In WSL, a Python for Windows whose `python.exe` is on the `PATH` or found by `where.exe`. It runs the tests that need Windows.

## How do you build it?

```
git clone https://github.com/rizonesoft/ImpossibleSDK SDK
git clone https://github.com/rizonesoft/Sudoku
cd Sudoku
```

In Windows:

```
python ..\SDK\tools\app_build.py .
```

In WSL, where Python is called `python3`:

```
python3 ../SDK/tools/app_build.py .
```

The program is `build/linux/Sudoku.exe` after a build in WSL and `build/windows/Sudoku.exe` after one in Windows. It is a single file and needs Windows 11 on x64.

The tests open their windows on a private desktop of the SDK, so nothing comes up on your screen and nothing takes the keyboard from you.

## What does GitHub build?

[Build](../../.github/workflows/build.yml) runs the same command for every pushed change of the program, its tests or its documents, on Windows and on Linux beside each other. GitHub's Linux cannot start a program of Windows, so it skips those tests, and the Windows beside it runs them. Two checks need a PC with WSL: whether Windows and WSL build the same file (`python3 ../SDK/tools/prove.py .` after a commit), and the window on a screen at 150 percent.

## Where is what?

| Folder | What is in it |
| ------ | ------------- |
| `engine/` | The rules, solver, generator, hints and save format, with no window and no Windows function |
| `src/` | The window around it |
| `tests/` | The tests of both, run by `python3 -m unittest` |
| `tools/` | Checks and generators |
| `design/` | The working design and [its contract](../../design/SPEC.md) |
| `identity/` | Name and banners from Impossible Brand, icons from Impossible Icons |
| `todo/` | The roadmap |

## How is the window held against the design?

`python3 tools/check_native.py` draws each state with the program and compares it with the design's frames. `python3 design/check_design.py` compares the design's page with the same frames. `python3 tools/check_questions.py` does it for the four questions about the saved puzzle: the design has no frame of them, so its own dialog draws them for the comparison. They run in WSL and need Playwright with Chromium, Pillow and NumPy.

## How is a release made?

A release is one archive with the program, its licence, the notices of what is in it and a `README.txt`. The commands run in WSL, in this order, with the name that the first one prints in the place of `ZIP`:

```
python3 tools/package.py
python3 tools/soak.py --program build/release/ZIP --json build/soak.json
python3 tools/measure.py --program build/release/ZIP --json build/measure.json
python3 tests/clean_windows.py --unrecorded --json build/clean.json
python3 tools/package.py --record build/soak.json build/measure.json build/clean.json
```

The first builds from the last commit in a new folder, so nothing that lies in `build/` gets in, and two people get the same bytes. The next three measure just that program: 20 minutes of play, 20 starts, and a clean Windows 11 on which it is unpacked, played and removed. The last writes `docs/releases/<version>.md`, which is committed by itself.

`python3 tools/package.py --check` then fetches the published source of both commits without a password, builds it and compares it with the archive and its page. It fails when the source is not there, or when anything that goes into the archive has changed since.

`tests/clean_windows.py` needs the test machine of Impossible SDK (`tools/winvm/vm.ps1` there).

## What do the checks of the pages need?

The checks of the window and of these pages run in WSL. They need three Python packages and the browser that Playwright brings. These commands install them in an environment of their own:

```
python3 -m venv ~/.venvs/sudoku
. ~/.venvs/sudoku/bin/activate
python3 -m pip install playwright pillow numpy
python3 -m playwright install --with-deps chromium
```

`--with-deps` also installs the libraries that Chromium needs, and asks for your password to do that. Leave it out if they are there. Then build Sudoku and run the checks from the same terminal:

```
python3 -m unittest tests.test_readme
```

## How are these pages kept true?

- `python3 ../SDK/tools/program_pages.py screenshots .` draws the pictures with the program, and `readme .` writes the parts of the README that come from `app.json`.
- `python3 ../SDK/tools/program_pages.py check .` fails when a picture, a part of the README or the website is no longer what the program says. The build runs it too.
- `python3 tools/readme.py` writes the table of features from the roadmap.
- `python3 tools/readme.py --live` looks at the published pages in a browser and opens every link.
- `python3 -m unittest tests.test_readme` holds the guides against the program, key by key. Each line of the README and of the three guides for players has an entry in `docs/claims.json` with the sections of the roadmap that deliver it, and they have to be those that its heading names. A new sentence fails until somebody has said what it rests on. This page has no entries: it says how to build, and its commands are run.

# D01 T01 §26 review findings

## Plan self-check:

1. Endurance is proved by a program that leaks on purpose, the archive by faults that have to be refused, and the clean Windows by a file planted elsewhere. Each check can fail.
2. A run that ends early, a window that does not answer, a failed save, a dirty folder, a changed archive, a read-only folder and a folder with a foreign letter each have what happens.
3. The sources of what is linked were read: `objects.json` for objects, `#embed` in `src/typeface.c` for the fonts, and the resource that this section adds. What Impossible SDK's `D08 T01` owns, that is installer, file types, updates and signing, is named and left to it.
4. `app.json`, `src/app.rc` and `licenses/` of the pinned SDK, its `tools/app_build.py` and the workflow of the native input were read. The SDK gives a window program a manifest and no version or icon, so the program brings its own resource beside it.
5. `tools/soak.py`, `tools/measure.py`, `tools/package.py`, `tools/pictures.py`, `tools/make_resource.py`, `tests/test_package.py`, `tests/clean_windows.py`, `.github/workflows/archive.yml`, `CHANGELOG.md` and `docs/performance.md` are new; none exists on main.
6. No byte of the saved file changes. The archive holds no kept file, and removing the program keeps the person's.
7. All levels, the puzzle of a day, one's own puzzle, every menu entry and every dialog are in the random run; the icon has eight sizes; memory is measured at 100 and 300 percent.
8. Two programs run beside each other with files of their own. The measured one is alone in its state when it is measured.
9. Soak and measure run on the private desktop of this machine and never on the person's own. Real input is used on GitHub's Windows alone. Every program that a tool starts is stopped with its children at the end and at the limit.
10. The archive names no person, folder or machine. It is not signed, and the README says what Windows will say about that. Nothing is published by this section.
11. Each item names one action, its files, its proof and its cheaper substitute.
12. A stopped soak leaves its folder of kept files in the temporary folder of the system with its name printed, and nothing else.
13. The threat model names long use, a stop at any moment, a changed archive, folders and a busy machine.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T13:46:17Z
- Candidate: b2aa8eba6967a1ae897144641c0d98a95d7d653f
- Effort: medium
- Lenses: plan
- Lines: 34
- Digest: 2f814025cdc50263

1. **P1.** The archive can be replaced together with its checksum. Path: A downloader receives a modified ZIP and a replacement SHA-256 file from the same distribution location. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1217,1221,1239-1240`. The adjacent digest establishes no independent expected value, and the clean Windows job unpacks and executes the download without a specified integrity check. Require verification against a trusted digest bound to the release commit before extraction, document the verification procedure, and test replacement of both files. Signing can remain deferred.

2. **P1.** The endurance and measurement runs can overwrite a person's puzzle. Path: A developer runs the checkpoint on a Windows account already used to play Sudoku. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1207-1213,1237-1238`, `src/store_file.c:6-15` and pinned SDK `src/file.c:735-752`. The release executable selects its save directory through `LOCALAPPDATA`, falling back to `USERPROFILE`. A private desktop does not isolate either. The measurement step specifies no isolation, and the concurrent soak runs need distinct save roots. Require isolated child environments for every test process, refusal if isolation fails, and proof that a pre-existing user save remains unchanged.

3. **P1.** The threat model omits failures while producing the release archive. Path: The build disk fills, another program holds the destination, or packaging is interrupted while replacing an existing release. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1217,1228,1239`. The plan specifies reproducibility and rejection of changed bytes but no publication or recovery semantics for the ZIP and checksum. Add short writes, full disks, sharing violations and interruption to the model. Require staged output, verification before publication, preservation of the previous valid release and tests that prevent an incomplete or mismatched pair being reported as successful.

4. **P1.** A clean checkout does not establish which executable was packaged. Path: A previous build remains in the ignored build directory after the source commit or SDK pin changes. Evidence: traced `.gitignore:1`, `todo/01-sudoku/TODO-01-sudoku.md:1215-1217,1239,1244` and pinned SDK `tools/app_build.py:305-325`. Import checking and a clean Git status do not establish that the executable corresponds to the claimed source. Require packaging to build the exact committed source and pinned SDK or verify their build receipts and executable digest. Test a stale, otherwise valid release executable and a renamed test executable.

5. **P2.** The planted-leak tests have no usable baseline. Path: The required two-minute negative and positive controls execute. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1209-1211,1237`. Both controls finish three minutes before the specified baseline exists. Define the short-run baseline, measurement interval, minimum frame and save counts and comparison limits. Require the clean control to pass the identical measurement procedure and each leaking control to fail for its intended counter.

6. **P2.** Random input can pass without exercising the promised features. Path: A seed misses a menu entry, opens a different dialog, or sends input that the window ignores. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1207-1209,1237`. Responsiveness, resource limits and finding a puzzle after restart prove neither coverage nor successful actions. Require observed state transitions for every listed operation, deterministic coverage alongside random traffic, confirmation of the measurement state, and comparison of a known changed puzzle against its restored state. Test that ignored input and a restart returning a fresh puzzle fail.

7. **P2.** The startup budget conflicts with the specified saved-puzzle opening path. Path: A person reopens a Hard puzzle whose validation takes longer than 300 ms. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:950,1213,1238`. Section 22 permits waiting 300 ms before opening the window, leaving no time to paint and answer within §26's limit. Unspecified kept puzzles let all ten startup samples avoid this path. Reconcile the first-frame deadline with §22, include deliberately slow valid saved puzzles, and distinguish a responsive opening frame from completed restoration. Prove that stock generation also starts after the first frame.

8. **P2.** The icon comparison cannot establish the required 256-pixel resource. Path: Explorer requests the large icon. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1219,1236`, `src/window.h:82`, `src/window.c:204-206,474-482` and `identity/README.md:3`. The window renderer clamps to 64 pixels and decodes only `icon-64.png`. Specify the Brand-supplied `identity/icon-256.png` as the large-size reference or extend the shared renderer to support it. Verify decoded resource dimensions and pixels independently, plus the promised copyright and licence fields omitted from the acceptance test.

9. **P2.** The notice inventory is based on the whole build rather than the shipping link. Path: The normal build produces release, capture and test programs together. Evidence: traced `CMakeLists.txt:8-13`, `build/linux/objects.json:579-580,649-650,829-830` and `todo/01-sudoku/TODO-01-sudoku.md:1205,1215,1239`. The manifest includes objects belonging exclusively to tests. Require the shipping executable's actual link inputs, embedded assets, generated resources and linked runtime dependencies to be reconciled with the notice table. Test an unclassified shipping dependency and verify the actual notice texts against their pinned originals.

10. **P2.** The source notice can point to unavailable or incomplete source. Path: A recipient follows `SOURCE.txt` to obtain the source for the distributed executable. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1215,1239` and `LICENSE:134-147,275-286`. Naming two commits and the location of just the application does not establish access to the corresponding source and build materials. Require usable locations for the exact application and required SDK sources, build instructions, and a check that the referenced revisions are obtainable by a recipient.

11. **P2.** The clean Windows proof misses modifications to existing files and registry values. Path: The executable overwrites an existing profile file or changes an existing registry setting. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1221,1234,1240`. Comparing lists of newly created entries and detecting a planted new file permits both changes to pass. Compare relevant existing contents and registry values, including deletions, and plant an overwrite and registry change to prove detection. Check the extraction directory before removal as well.

12. **P2.** The clean Windows job has no defined source-free test delivery or Windows 11 guarantee. Path: GitHub executes the proposed archive-only job. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1221,1228,1240` and `.github/workflows/native-input.yml:19-27`. The archive contents exclude `tests/clean_windows.py`, and the existing hosted workflow checks out source. Specify how the independent harness reaches the clean machine, how the exact archive is transferred, and how the supported Windows 11 x64 environment and interactive input are established. Require evidence that no checkout, SDK or build dependency supplies anything the executable needs.

13. **P2.** Performance evidence and the final checkpoint do not have a consistent commit boundary. Path: The developer records measurements in `docs/performance.md`, commits them and runs packaging. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1213,1217,1233,1238,1242-1244` and pinned SDK `tools/prove.py:266-272`. Recording the measured commit changes the tracked tree, and committing the report changes the commit being claimed. Define how the measured executable, source commit and subsequent evidence commit are bound, or keep candidate-specific evidence outside the tracked tree. Require the checkpoint to reject stale results and mismatched executable digests.

14. **P2.** README acceptance can pass with missing or incorrect user instructions. Path: A recipient reads the packaged `README.txt` to install, verify or locate saved data. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1217,1223,1241,1244`. The test checks pictures and section references, but does not require the packaged text to match the reviewed documentation or cover extraction, integrity verification, saved-file location, read-only installation, privacy and removal. Require those checks against the actual ZIP and include picture verification in the final checkpoint.

15. **P2.** The promised 1.0.0 transition has no owning implementation step. Path: The operator approves the 0.9.0 archive. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1219,1263-1273`. Section 27 records observations and files remarks only. Assign the approved version and changelog update, rebuilt archive and repeat release checks to an explicit section before publication.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

## Answers to the plan review

1. Accepted. The digest is in a record of the repository, bound to the commit, and is compared before anything is unpacked; the test replaces archive and checksum together.
2. Accepted. Each started program has its own folders, which are checked in the running program before the first input, and a planted kept file of the person stays as it was.
3. Accepted. The archive is written aside, read again and put in place in one step, the record last; four ways to fail are in the threat model and in the test.
4. Accepted. The tool builds the named commit in a new clone and packs nothing else.
5. Accepted. The base is a quarter of the run, with least numbers of frames and saves and the same limits for all three.
6. Accepted. Each operation has a condition that shows it, is done once in order and at least ten times at random, and two broken programs have to fail.
7. Accepted. The first frame has 300 ms whatever is kept, for which the wait of §22 becomes 150 ms, and the kept puzzle has two seconds. The slowest valid puzzles are among the starts.
8. Accepted. The resource is Brand's `identity/icon.ico`, compared with the pictures of 256 and 64 pixels; copyright and licence are compared too.
9. Accepted. The linker's map of the shipping program is the list.
10. Accepted. Two addresses for exact commits, the command, the digest, and a check that fetches them as a stranger would.
11. Accepted. Contents and values are compared, with new, changed and missing ones, and all four are planted.
12. Accepted. The proof moves from a hosted server to the clean Windows 11 of the SDK's test machine, which gets three files and has no network.
13. Accepted. The record is a later commit that names the measured one, and a check binds both by digests and by unchanged inputs.
14. Accepted. The text is read out of the archive and has to have nine named things.
15. Accepted. §27 has the item.

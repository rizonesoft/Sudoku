## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T23:35:28Z
- Candidate: 67559f88ac2d7f6f84eab468ae41a0d74739d99e
- Effort: medium
- Lenses: plan
- Lines: 20
- Digest: 81d9c64f64689455

1. **P1.** Removal instructions can delete unrelated files. §30 lines 1456 and 1479 must restrict deletion to Sudoku-owned files and remove the directory only when empty. Add a test preserving an unrelated file inside the data directory. Path: A player keeps a personal backup in the Sudoku folder and follows the removal guide. Evidence: traced `docs/files.md:25-29` directs deletion of the entire directory, and `tests/storage/transactions.py:175-179` recursively deletes it while testing preservation only in Downloads.

2. **P1.** The threat model omits destructive removal and failed publication. §30 line 1467 must include accidental deletion of unrelated data, interrupted writes, full disks, file locks, GitHub refusal and partial updates, and untrusted external link responses. Path: Players follow removal instructions and maintainers regenerate or publish documentation under ordinary operating conditions. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1456-1467`. Several failure paths are acknowledged in the requirements but excluded from the model that later reviews will lock.

3. **P2.** The checkpoint can pass without checking the published documentation. §30 lines 1460, 1472, 1481 and 1485 must require a successful `python3 tools/readme.py --live` against the published candidate, with unavailable verification recorded as incomplete. Path: A maintainer changes a badge, external destination or page layout and runs the prescribed checkpoint. Evidence: traced `tools/readme.py:30,231-245` checks published `main`, while `tests/test_readme.py:736-767` permits browser tests to skip. Neither checkpoint command establishes that the candidate renders correctly on GitHub.

4. **P2.** The checkpoint does not exercise the documented removal procedure. §30 lines 1456, 1479 and 1485 must explicitly run the storage removal test against the candidate and verify the resulting clean restart. Path: A player follows a guide whose path is correct but whose removal sequence leaves saved state behind. Evidence: traced `tests/test_readme.py:492-509` checks wording, paths and executable imports. The actual deletion and restart assertions reside separately in `tests/storage/transactions.py:150-179`.

5. **P2.** GitHub metadata updates cannot reliably converge and can erase a published address. §30 lines 1462 and 1482 must preserve an existing homepage owned by §31, reconcile surplus managed topics, and test retries after partial changes. Path: A maintainer reruns the metadata command after publication or after a topic changes. Evidence: traced `tools/readme.py:52-53,259-281` supplies an empty homepage and only adds topics before comparing the complete returned set. `tests/test_readme.py:783-809` supplies predetermined responses without testing the requested mutations.

6. **P2.** Clean-clone build verification has no reproducible checkpoint. §30 lines 1480 and 1485 must require the documented commands to run from clean checkouts on both advertised build platforms, with their actual prerequisites and output paths verified. Path: A Windows or WSL contributor follows the building guide without the maintainer's existing build environment. Evidence: traced `docs/building.md:3-20`, `tests/test_readme.py:24,384-389` and `tools/pictures.py:7-8`. The tests consume existing binaries, default to the Linux build directory and omit the building guide from the claim inventory.

7. **P2.** Alternative-text verification accepts descriptions that convey the wrong information. §30 lines 1450, 1460 and 1481 must associate each screenshot and banner with its intended accessible description and reject swapped, generic or misleading descriptions. Path: A screen-reader user encounters a hint screenshot described as ordinary gameplay after a documentation update. Evidence: traced `tools/readme.py:173-176` checks only nonempty text, and `tests/test_readme.py:511-525,552-575` tests missing descriptions and theme selection without verifying what the descriptions communicate.

8. **P3.** The candidate inventories already delivered work as absent. §30 lines 1448 and 1475-1482 must distinguish existing implementation from outstanding verification and repairs. The pinned commit already contains the guides, screenshots, both banners and supporting tools, and the implementation checklist is marked complete.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

## Plan self-check:

1. A copying executable must pass and mutations to geometry, ink and colour must fail.
2. Report the state and theme on nonzero exit, timeout or incomplete output. Retry in fresh scratch.
3. Each theme writes separately. Require matching layouts before combining.
4. The checker accepts --candidate, --states, --below-title and --within. The future app must emit keyed layout.json and state-theme PNG.
5. All 28 references and 14 layouts passed replay. The native launcher is new.
6. No existing capture API or data migration.
7. Resolve against design/layout.json before launch and reject malformed output.
8. Private temporary directories isolate concurrent invocations.
9. Use a process group for Linux and Windows tree termination for native processes. Convert WSL paths.
10. Accept ordinary files in fresh scratch from the trusted app only.
11. The section cites the design inputs and gives concrete mutations and cheaper substitutes.
12. Exercise missing files and hanging children, then retry with the copying fixture.
13. Python 3 on WSL drives the project's own Windows program. Runs share read-only references and use isolated output. Hostile executables are outside this test.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: codex
- Writer model: gpt-6.3-astra
- Run: 2026-12-17T02:33:26Z
- Candidate: 808f17e858440661883d54cda44e4ee9241d6f58
- Effort: medium
- Lenses: plan
- Lines: 20
- Digest: 75f810a4d916b6ae

1. **P1.** The layout merge can conceal a broken theme. Section lines 261 and 263 must define how the two independently captured layouts are combined. Require matching dimensions, elements, geometry, text and typography, preserve each theme's ink and fill, and test a defect confined to either theme. Path: the Windows renderer produces a different element position or property in light mode. Evidence: traced `design/check_design.py:64-68,286-294`. The comparator consumes one combined layout per state. A stand-in copying the combined reference bypasses the merge entirely.

2. **P1.** Partial comparisons accept oversized frames. Section lines 261 and 263 must require dimension validation before cropping and regression tests for both partial comparison modes. Path: the native capture includes an extra row or column from window sizing or DPI rounding. Evidence: ran `python3 -B -c` using `design.check_design.part` and `compare_frame` on `playing-dark.png` padded by one row and column. Output was `(656, 450, 3) (657, 451, 3) None`. The oversized image passed because `design/check_design.py:279-283` crops it to the reference dimensions first.

3. **P1.** Failed captures can reuse valid output. Section lines 253 and 261-263 must extend the threat model to crashes, partial writes, full disks, file locks and Windows launch failures. Require fresh isolated output for each invocation, successful process exit, complete readable PNG and layout data, and a nonzero result identifying the failed state and theme. Test an unsuccessful run following a successful one, including a process that writes valid output before failing. Path: a repeated native check encounters a crashed renderer or interrupted file write. Evidence: traced `design/check_design.py:266-269,274-296`. The comparator trusts whatever files exist and cannot establish which invocation produced them.

4. **P2.** The successful stand-in does not prove the Windows invocation contract. Section lines 261 and 267 must specify executable discovery, Windows-accessible output paths and a stand-in that validates its arguments and emits only the requested state and theme. Assert the exact invocation set for a subset, a multiword state and the no-argument run covering all 28 captures. Test unknown-state refusal. Path: subsequent sections invoke the checker with selected states, while §25 invokes it without arguments. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:376,402,689` and `design/check_design.py:249,259-264`. Copying the entire reference directory can pass despite incorrect selection or invocation counts.

5. **P2.** The partial comparison switches have no meaningful acceptance tests. Section lines 261-263 and 267 must prove `--below-title` and `--within` accept differences outside the selected region and reject differences inside it, including layout changes. Require refusal for an unknown or ambiguous element. Path: §13 checks only the grid and subsequent window sections omit the title bar. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:376,402,455` and `design/check_design.py:148-161,272-292`. An unchanged reference passes even when the wrapper ignores both switches.

6. **P2.** The timeout proof does not exercise descendant cleanup. Section line 262 must use a Windows stand-in that starts a child, record both process identities and verify both terminate within the timeout and bounded cleanup period. Also verify the result identifies the theme and returns failure. Path: a Windows capture hangs with a helper process still running after WSL terminates its launcher. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:253,262` and the supplied global `AGENTS.md` §11. A sleeping process without children cannot prove process-tree termination.

7. **P2.** The difference-picture checkpoint accepts a nonexistent or useless artifact. Section line 264 must require a readable image in scratch associated with the failing state and theme, with a planted difference visible at the expected location. Define diagnostics for missing or unreadable captures and scratch-write failures. Path: an operator investigates a rejected native frame or encounters a full scratch volume. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:264` and `design/check_design.py:283-295`. Printing a path alone satisfies the stated proof.

8. **P2.** The capture contract omits grey text smoothing. Section lines 248 and 261 must explicitly assign that requirement to the native capture implementation in §11 and require verification under the prescribed rendering conditions. Path: Windows captures use desktop text smoothing, producing inconsistent ink comparisons. Evidence: traced `design/SPEC.md:150-157` and `todo/01-sudoku/TODO-01-sudoku.md:316-317`. The deferred implementation covers clock, motion, transparency and DPI but leaves smoothing unassigned.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

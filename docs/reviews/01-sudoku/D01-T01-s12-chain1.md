## Plan self-check:

1. Full frame comparisons and the live hit and command walk must fail when the caption, image or host binding is removed.
2. Failed SDK setup must retry safely or fail visibly without a false capture. The existing save veto still owns close failure.
3. Use SDK controls and OS buttons. Only the embedded Brand icon belongs to the app.
4. Verified the caption API in include/impossible/window.h, gallery and ui/controls/title_bar.h. The exact pin probe reports a receipt mismatch on the requested build.
5. Verified identity/icon-64.png, src/main.c, src/window.c, tests/capture.c and the layout names. The client currently subtracts 32 DIP.
6. Preserve existing save files and SDK receipt semantics. Adopt a newer green stamped pin if necessary.
7. Test bounds at the icon, drag strip, native insets, client and first row over mixed DPI.
8. Reuse atomic publication and existing file contention tests. No new shared state is written.
9. Use the SDK private desktop and the native controller with bounded child cleanup. Keep interactive shell input off the operator desktop.
10. Embed the repository icon at build time. No user path or untrusted runtime file is required.
11. The checklist covers pin, production hosting, OS interaction, inactive state and frame matching. Each has observable failure criteria.
12. Verify setup failure, retry and close veto. Preserve the original frame thresholds.
13. Windows 11 x64, DPI changes, activation, all input methods and save contention are covered. No new permissions or filesystem writes.

## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: codex
- Writer model: gpt-6.3-astra
- Run: 2026-12-21T09:22:50Z
- Candidate: 0a1b1c17e237f4e65a2ac21b6e7d0fb15aee3790
- Effort: medium
- Lenses: plan
- Lines: 11
- Digest: e53d3fa0715384c1

1. **P1.** The threat model omits real save failures during close. Section lines 473, 482 and 491. **Path:** A player closes Sudoku with unsaved changes while the disk is full, a write fails or replacement is refused. **Evidence:** traced `src/main.c:40-45,89-93,137` and `todo/01-sudoku/TODO-01-sudoku.md:307-313`. Both native close and Alt+F4 depend on successful publication. Extend the threat model and require both routes to veto failed saves, preserve the previous bytes and pending game, then close successfully after recovery with verified read-back.
2. **P1.** Hosting the caption can displace gameplay input. Section lines 471, 487 and 490. **Path:** A player selects a square with a locked digit after the title bar extends into the client area. The old 32 DIP offset can direct the move into another square. **Evidence:** traced `src/window.c:153,174-186,204-206`, `src/grid.c:39`, `src/main.c:134` and `tests/capture.c:353`. Capture already overrides the offset independently. Require consistent live rendering, hit testing and tooltip coordinates, with real input verifying the intended square and first-row control after DPI changes.
3. **P2.** The full-frame acceptance check is absent from the existing automated checkpoint. Section lines 473, 493 and 496. **Path:** A subsequent build regresses the caption while the existing three-state comparison continues excluding it. **Evidence:** traced `tests/test_window.py:78-93` and `design/SPEC.md:155-164`. Require removal of `--below-title` from that test, run all three named states in both themes against the committed capture executable, and demonstrate failure for a missing or displaced caption.
4. **P2.** The native interaction walk leaves required routes and outcomes unspecified. Section lines 473, 487 and 491. **Path:** A player uses a pen, clicks the application icon, double-clicks the title, right-clicks the drag area or invokes Alt+Space. A generic system-menu or maximise walk can pass while those routes fail. **Evidence:** traced `../SDK/include/impossible/window.h:327-333` at pin `99e09c4` and `src/main.c:89-96`. Require explicit icon and drag-region routing, pen coverage, keyboard menu navigation and dismissal, double-click maximise/restore, and assertions that cancelled interactions leave window state unchanged.
5. **P2.** Caption setup failures lack a required recovery outcome. Section lines 471, 473 and 487. **Path:** Windows refuses caption installation or icon replacement during startup or a display change. **Evidence:** traced `../SDK/include/impossible/window.h:341-343,354-356` at pin `99e09c4`. The SDK preserves previous state on failure and documents caption repair by retry. Specify checked results, repair or controlled failure, and tests proving that stale hit regions, duplicate chrome and a default host icon cannot silently pass.
6. **P2.** Inactive appearance and reactivation have no exact acceptance assertions. Section lines 471 and 492. **Path:** A player switches applications and returns while Windows transparency or theme changes. **Evidence:** traced `design/SPEC.md:15-16,155` and `src/main.c:11-29`. The standard captures use transparency off. Require live assertions for the tertiary title colour, half-strength icon, solid inactive surface and restoration of the active appearance, including transparency on and off. Verify the actual host icon separately from the rendered left-slot image.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

- Planned: gap 1 in 36e3355
- Planned: gap 2 in 36e3355
- Planned: gap 3 in 36e3355
- Planned: gap 4 in 36e3355
- Planned: gap 5 in 36e3355
- Planned: gap 6 in 36e3355

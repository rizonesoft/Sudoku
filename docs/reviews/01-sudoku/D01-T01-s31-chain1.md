## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T19:28:38Z
- Candidate: 4936a92cab158b8bf4e82a012b9014441f46941b
- Effort: medium
- Lenses: plan
- Lines: 28
- Digest: 6b488d9807fe7c46

1. **P1.** The threat model omits interrupted writes and competing repairs. Path: A scheduled repair encounters a full disk, locked file, process interruption or a newer commit while updating generated content. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1461,1473`. Add these failures to the model and require atomic replacement, preservation of existing content, retry against current `main` and recovery tests.

2. **P1.** A reachable but incorrect family list can replace good links. Path: The SDK publishes a truncated, stale or malformed list, or returns an unsafe destination. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1461,1473-1474`. The checkpoint covers an unavailable list only. Require validation before replacement, persisted last-good read-back, a safe first-run refusal without a valid copy, and tests for incorrect lists and missing reciprocal links.

3. **P1.** Publication has no recovery contract. Path: A deployment stops halfway, an older workflow finishes after a newer push, or Pages continues serving an earlier revision. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1466,1471-1473`. Require deployment ordering, comparison against the intended commit's complete artifact, preservation or restoration of the last good deployment, and automatic recovery from interrupted or stale publication. Exercise each failure.

4. **P1.** Drift detection can reject the very build needed to correct drift. Path: A normal push changes the website while the live site still serves the previous commit, or the first deployment encounters the explicitly unpublished address. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1454,1465-1467,1471-1472,1477`. Separate source validation from post-deployment comparison. Test initial publication and a legitimate update through both stages.

5. **P1.** Automatic repair is proved for only one generated change. Path: A screenshot becomes stale, GitHub metadata changes, a generated link breaks or a live file disappears without a repository change. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1467,1472-1473,1477`. Naming drift satisfies the build order. Require a repair or explicit refusal policy for every detected class, including republication without a source diff, verified convergence and an unchanged second run.

6. **P1.** The workflow authority boundary is untested. Path: GitHub runs the publishing and scheduled repair workflows with repository permissions or untrusted changes in their inputs. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1461,1471-1473` and SDK `todo/01-interface/TODO-01-first-controls.md:878,904`. Require the pinned reusable workflows, explicit minimum permissions for each job, trusted-main-only repair, generated-file write restrictions and negative tests for excessive permissions and unauthorized writes.

7. **P1.** Hostile page inputs lack an acceptance test. Path: README content, documentation, application metadata or the fetched family list supplies executable markup, an external resource or a path outside the intended content directory. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1461,1469-1470,1477` and SDK `todo/01-interface/TODO-01-first-controls.md:824,878,892`. Require the SDK's input and resource restrictions on Sudoku's actual output, with planted unsafe inputs and verification that no foreign resources load.

8. **P2.** The SDK dependency has no explicit adoption checkpoint. Path: The builder finds the planned kit on the SDK work list while Sudoku still references the current SDK revision. Evidence: ran `git -C ../SDK ls-tree -r --name-only ae350ce682b51d4858cbeb93494a30b6a16f7b2a tools/site` and `git -C ../SDK ls-tree main tools/program_pages.py`. The pin contains the SDK site's tools, and the latter command returned no entry. `todo/01-sudoku/TODO-01-sudoku.md:1456,1469` must require adoption of a commit implementing SDK §26 through §29, including the reusable workflows, before exercising the kit.

9. **P2.** The GitHub homepage update falls between sections. Path: §30 finishes before the website answers, then §31 publishes it. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1445,1471-1474`. §30 postpones setting the address until §31 answers, while §31 never performs that update. Require setting and reading back the homepage, description and topics, with drift tests for all three.

10. **P2.** The reader journey can pass with missing content and controls. Path: A visitor wants to learn the game, find the four player and build guides, choose a theme, or obtain Sudoku before a release exists. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1425,1440-1443,1469-1470` and SDK `todo/01-interface/TODO-01-first-controls.md:874-876,886-887`. Require reachable rendered guides, correct navigation and return links, Sudoku's own hero and screenshots, working theme selection and read-back, and the correct no-release/build destination. Test actual destinations and content.

11. **P2.** Accessibility and script-free operation are absent from the acceptance criteria. Path: A reader uses a screen reader, forced colours, a 320-pixel viewport or disabled JavaScript. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1461,1470,1477` and SDK `todo/01-interface/TODO-01-first-controls.md:888`. Require checks on Sudoku's rendered pages for accessible names, headings, alternative text, focus order and visibility, contrast, reflow and usable navigation without scripts.

12. **P2.** The final checkpoint cannot establish end-to-end completion. Path: `tests.test_site` successfully detects planted differences while scheduled repair, issue creation, deployment or reciprocal linking remains disconnected. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1471-1477`. Explicitly create `tests/test_site.py` and require evidence of the real workflow run, committed repair, preserved prose, single issue creation, live read-back and reciprocal family links. A detection-only suite cannot prove those outcomes.

LENS plan: findings
HIGHEST: P1
PLAN: gaps
OVERALL: needs-attention

- Planned: gap 1 in 440b2c0
- Planned: gap 2 in 440b2c0
- Planned: gap 3 in 440b2c0
- Planned: gap 4 in 440b2c0
- Planned: gap 5 in 440b2c0
- Planned: gap 6 in 440b2c0
- Planned: gap 7 in 440b2c0
- Planned: gap 8 in 440b2c0
- Planned: gap 9 in 440b2c0
- Planned: gap 10 in 440b2c0
- Planned: gap 11 in 440b2c0
- Planned: gap 12 in 440b2c0

## Live evidence

- Initial publication commit: `2da4ad1689fd749e49759c355f185218b1a66ca0` (`site: sudoku.impossibleos.co (D01 T01 §31)`), adopting green Impossible SDK `d080f813b0a2f22bcbe9df6641b8f796729540ac` (`Build` `52057530209`, `Site` `52057530233`).
- GitHub `Site` publication run: `https://github.com/rizonesoft/Sudoku/actions/runs/52073506169` (`repair` skipped on `push`, `site / build` success, `site / deploy` success, `site / verify` success byte-for-byte).
- Live HTTPS check: `https://sudoku.impossibleos.co/` returned `HTTP/2 200` (`last-modified: Sun, 27 Dec 2026 07:22:12 GMT`); `https://sudoku.impossibleos.co/site.json` returned `"commit": "2da4ad1689fd749e49759c355f185218b1a66ca0"`.
- GitHub Pages configuration: `build_type: workflow`, `cname: sudoku.impossibleos.co`, `https_enforced: true`.
- GitHub `native input` run on `2da4ad1`: `https://github.com/rizonesoft/Sudoku/actions/runs/52073505625` (`title-bar` success).
- GitHub `pre-commit commits` run on `2da4ad1`: `https://github.com/rizonesoft/Sudoku/actions/runs/52073505674` (success).
- GitHub `Build` run on `2da4ad1`: `https://github.com/rizonesoft/Sudoku/actions/runs/52073505659` (`windows-latest` **success** with zero regressions on SDK `d080f813`; `ubuntu-latest` failed 1/213 solely on `test_live` running inside CI Build, fixed in `b9ae912`).
- GitHub repository metadata updated and read back via `python3 tools/readme.py --github`: `homepageUrl: "https://sudoku.impossibleos.co/"`, matching description and all 9 sorted topics.
- Gap #4 CI separation fix: `b9ae912cf73cbbfcaf885587364bc4238075f6cf` (`test: skip live network check inside CI Build (D01 T01 §31)`); `Build` `https://github.com/rizonesoft/Sudoku/actions/runs/52075213501` **success** on both `windows-latest` and `ubuntu-latest`.
- Proof A planted generated-part drift commit: `c6e51ac046c91ae5f375572fd92bcc8a88b7f563` (`test: plant README generated-part drift for §31 repair proof`); `Site` `workflow_dispatch` diagnostic run `https://github.com/rizonesoft/Sudoku/actions/runs/52075528418` proved `program_repair.py` refuses to push when proof fails (`repair / repair` success, `repair / pin` failed cleanly with `stays as it is, because the proof fails`, `site` skipped). It uncovered two SDK defects: `program-repair.yml` (`pin` job) omitted `Set-DisplayResolution -Width 1920 -Height 1080 -Force` and `TEMP`/`TMP` on `runner.temp`, and `tools/family_sync.py` `prove()` matched lowercase `"error"` inside a passing unittest docstring.
- SDK contribution landed via `contribute.py finish`: ImpossibleSDK `e2d824536db388ad0a9686f4a0338a935373f891` (`Build` `52083028961`: 14/14 jobs **success**), containing `site/family.json` Sudoku entry, dynamic `test_family_sync.Map` fix, `program-repair.yml` 1920x1080 exact check + step-level `runner.temp`, and `family_sync.prove()` failure-line filtering with regression test.
- Restored `main` after Proof A diagnostic (`c6e51ac`) in `d1e634779c8f5222b7dbae0a274a618ce1ac3a01` (`pre-commit commits` `52082503165` success, `Site` `52082503537` success, `Build` `52082503171` success on both `ubuntu-latest` and `windows-latest`).
- Adopted SDK `e2d824536db388ad0a9686f4a0338a935373f891` in `8ad2ef3c843ed9143ad6c23ed5a8b515664200c2` (refreshed `docs/screenshots/made-from.json`, PNG pixels unchanged): `pre-commit commits` `52091277271` success, `native input` `52091277261` success, `Site` `52091277630` success; `Build` `52091277325` failed on `windows-latest` due to new SDK visible-focus/hover invariants.
- Fixed both failures in `e9799e605791d3145523fd7705d47e87fbf2d022` (`src/menus.c`, `tests/menu_tests.c`, `tests/accessible_tests.c`; verified locally via `test_accessible.Accessible.test_the_tree` and `test_window.Window.test_events_and_layout`): `pre-commit commits` `52101706334` success, `Site` `52101706601` success, `Build` `52101706343` **success** on both `ubuntu-latest` and `windows-latest`.
- Proof A second diagnostic run `https://github.com/rizonesoft/Sudoku/actions/runs/52105899075` on `1349a093d3fa25983f7b6d4fb64449711abdcc81` (planted `cf1677b`): `repair / repair` success, `repair / pin` failed in `"A screen that the whole page has room on"` because `Get-DisplayResolution` emits UTF-16 NUL bytes between characters (`1\09\02\00\0x\01\00\08\00`). Restored `main` in `fff683707120a555ac448594971ea6feba5cd591` (`pre-commit commits` `52107725875` success, `Site` `52107726362` success, `Build` `52107725832` success on both `ubuntu-latest` and `windows-latest`).
- Second SDK contribution (`sdk-9j1pvuj1`) proved the verbatim `program-repair.yml` screen step on a hosted `windows-latest` interactive desktop (`https://github.com/rizonesoft/ImpossibleSDK/actions/runs/52113472710`, job `161141575782`: `The new display settings have been saved.`, `1920x1080`, exit 0) and landed on ImpossibleSDK `main` at `039ba2e995509e225c1699ed88171bd79b054a6c` (`Build` `52120841936`: 14/14 jobs **success**).
- Adopted SDK `039ba2e995509e225c1699ed88171bd79b054a6c` in `8c512e9f73297e97575b0e8b20ee0dfadd249673` (`docs/screenshots/made-from.json` updated, PNG pixels unchanged; `program_pages.py screenshots --check`, `program_pages.py check`, `tools/readme.py --check`, `Accessible.test_the_tree`, and `Window.test_events_and_layout` all passed locally; `pre-commit commits` `52128668997`, `Site` `52128669665`, `native input` `52128668998`, and `Build` `52128669071` on both `ubuntu-latest` and `windows-latest` are all **success**).
- Proof A (generated-part auto-repair, live end-to-end): planted `8ca4f4a3f3f1e63156c883fb4732abc85ea62b6b` (`no release yet.**` -> `proof-a drift.**` inside `<!-- page:status -->`); `Site` `workflow_dispatch` run `https://github.com/rizonesoft/Sudoku/actions/runs/52134077251`: `repair / repair` **success**, `repair / pin` **success**, `site / build` **success**, `site / deploy` **success**, `site / verify` **success**; `github-actions[bot]` committed `52d5759bcf157473ab30a64199fafdfca24a86f2` (`docs: the generated parts of the README (status)`) touching ONLY `README.md` (1 insertion, 1 deletion, bytes outside `<!-- page:* -->` identical); `https://sudoku.impossibleos.co/site.json` immediately reported `"commit": "52d5759bcf157473ab30a64199fafdfca24a86f2"`.
- Proof B (prose drift opens ONE bot issue, revert closes it): planted `cb3073b` (`docs/guide/playing.md` -> `docs/guide/missing-proof.md` outside `<!-- page:* -->`); `Site` `workflow_dispatch` run `https://github.com/rizonesoft/Sudoku/actions/runs/52139979463`: `repair / repair` **success**, `repair / pin` **success**, no bot commit pushed (prose preserved, `origin/main` remained at `cb3073b`), opened ONE bot-authored issue (`app/github-actions`): `https://github.com/rizonesoft/Sudoku/issues/2` (`"The pages of this program are not what the program says"`) naming `docs/guide/missing-proof.md`. Restored `README.md` in `75de069995098c550cb2ec2e942d1ed3dfda3800` (`revert: restore README.md guide link after §31 Proof B`) and dispatched `Site` run `https://github.com/rizonesoft/Sudoku/actions/runs/52141732906`: `repair / repair` **success**, `repair / pin` **success**, `site / build` **success**, `site / deploy` **success**, `site / verify` **success**; `github-actions` commented `"Nothing is left."` (`https://github.com/rizonesoft/Sudoku/issues/2#issuecomment-8125871711`, `2026-12-27T17:10:57Z`) and closed issue #2 (`state: "CLOSED"`); `gh issue list --state open --json number,title` returned `[]`; `https://sudoku.impossibleos.co/site.json` reported `75de069995098c550cb2ec2e942d1ed3dfda3800` (22 files).
- Reciprocal family link check (2026-12-27T17:14Z, all 13 `site/family.json` entries return HTTP 200): `icons`, `cursors`, `wallpapers`, `sounds`, and `screensavers` link `https://sudoku.impossibleos.co/`; `brand` links `rizonesoft/Sudoku`; `impossibleos.co`, `sdk.impossibleos.co`, `fonts.impossibleos.co`, `iodine.impossibleos.co`, `calculator.impossibleos.co`, and `minesweeper.impossibleos.co` do not yet link Sudoku (their `site/family.json` updates are owned by those repositories and already notified via `helio` to `impossible/apps`, `impossible/brand`, and `impossible/watcher`).

## Round 1: astra (`gpt-6.3-astra` via `codex`)

- Writer: agy
- Writer model: gemini-pro-orchestrator-neon
- Run: 2026-12-27T18:09:52Z
- Candidate: 337db8cdd1dc564b9350de1c14afb09fe8eba78b
- Effort: medium
- Lenses: adversarial, integration, source-defect, consistency, quality, optimization
- Lines: 52
- Digest: 640da8895c450811

## Adversarial: needs-attention

1. **P2.** Scheduled publication is blocked by an unavailable live site. `.github/workflows/site.yml:23-24` makes publication conditional on successful repair.
   - Path: The daily run encounters an unavailable website returning HTTP 503, with no generated README changes.
   - Evidence: traced. Pinned SDK `tools/program_pages.py:499-502` classifies the response as unknown. `tools/program_repair.py:571,610` propagates that result as exit 1. The dependent publication job then skips, preventing the scheduled recovery required by `todo/01-sudoku/TODO-01-sudoku.md:1657`.
   - Reproduce by supplying HTTP 503 for the live files during an otherwise clean scheduled repair and inspecting the dependent site's job condition.

## Integration: needs-attention

2. **P2.** The workflow authority test examines different workflow revisions from those GitHub executes. `tests/test_site.py:569-575` reads reusable workflows from the pinned SDK, while `.github/workflows/site.yml:18,25` invokes `@main`.
   - Path: Impossible SDK updates its reusable workflows independently of Sudoku's `sdk.json`.
   - Evidence: traced. The test inspects commit `039ba2e99550` through `KIT`, while both reusable workflow references resolve independently against SDK main.
   - Reproduce by advancing the reusable workflow on SDK main while retaining Sudoku's existing pin. The authority test continues evaluating the previous workflow implementation.

## Source-defect: needs-attention

3. **P2.** Scheduled repair can commit screenshots despite the README-only repair contract. `.github/workflows/site.yml:18` adopts a reusable repair workflow whose behavior exceeds `todo/01-sudoku/TODO-01-sudoku.md:1653,1661`.
   - Path: A screenshot becomes stale after a change to the application.
   - Evidence: traced. `app.json:46` declares screenshots. Pinned SDK `.github/workflows/program-repair.yml:163-167` enables screenshot regeneration. `tools/program_repair.py:253-256,299-302` regenerates and includes `docs/screenshots` in the repair commit.
   - Reproduce by introducing a stale screenshot with otherwise valid application sources and running scheduled repair. The contract assigns picture drift to an issue, but this implementation can commit the replacement.

## Consistency: approve

## Quality: needs-attention

4. **P2.** The repair race test does not exercise concurrent prose editing. `tests/test_site.py:487-512` creates the competing commit in `SIDE.txt` and checks prose that already existed before either worker started.
   - Path: A contributor edits README prose while automated repair prepares its generated changes.
   - Evidence: traced. The competing commit never modifies `README.md`. An implementation that restores the original README over the contributor's newer prose could satisfy every assertion in this test.
   - Reproduce by changing the competing commit to append a distinct prose line to `README.md` and requiring that exact line in the final remote README.

5. **P2.** The hostile-input test omits required input combinations. `tests/test_site.py:577-613` exercises five payloads in guides, only a script in `app.json`, and only traversal in the README.
   - Path: A contributor supplies an external image, frame or unsafe link through README content or application metadata.
   - Evidence: traced. `todo/01-sudoku/TODO-01-sudoku.md:1665` requires all five payload categories across all three sources. The test exercises seven of the fifteen combinations.
   - Reproduce by removing refusal of unsafe README links while retaining traversal checks. The corresponding negative test does not exist.

6. **P2.** The reader journey can pass without exercising theme selection. `tests/test_site.py:693-700` conditionally performs every theme assertion under `if toggle.count()`.
   - Path: A template change removes the theme control, and the optional local SDK audit is unavailable.
   - Evidence: traced. `tests/test_site.py:636-638` permits the audit to be skipped. The remaining reader journey accepts a missing toggle and never requires the three theme choices specified at `todo/01-sudoku/TODO-01-sudoku.md:1669`.
   - Reproduce by rendering the site without `#theme` in an environment without the optional audit dependencies. The theme portion executes zero assertions.

## Optimization: approve

The supplied commit changes only the phase log. Findings above concern the §31 implementation present at that exact commit. Verification was read-only and traced against the pinned SDK. No live mutation or workflow dispatch was performed.

LENS adversarial: findings
LENS integration: findings
LENS source-defect: findings
LENS consistency: clean
LENS quality: findings
LENS optimization: clean
HIGHEST: P2
OVERALL: needs-attention

## Done-when check:

- Candidate: 3512fe18123cd655679e0d6d35a4fc80a6f8d4be
1. [PASS] Give `app.json` the line, topics, address, highlights and pictures that the kit reads -> `python3 -m unittest -v tests.test_site` (including `test_now` and `test_hostile_inputs_refused_or_escaped` testing all 5 payloads in `app.json`) + `python3 ../SDK/tools/program_pages.py check . --built build/linux` -> 9/9 local tests OK (`app.json` rejected `<`/`[` payloads with `PageError`); `check: the pages say what the program says` (exit 0).
2. [PASS] Build home page and docs from `README.md` and `docs/` with the kit -> `python3 -m unittest -v tests.test_site.Site.test_reader_journey_and_a11y` (SDK `audit.mjs` + Playwright 1280px/320px/script-free/unconditional 3-theme cycle) + `python3 tools/readme.py --live` -> `test_reader_journey_and_a11y` OK; `5 pages, 23 links and 44 views of pictures at 3512fe1` (exit 0).
3. [PASS] Publish with `.github/workflows/site.yml` on a push to `main` -> GitHub `Site` run `52152818910` on `3512fe1` (pinned `@039ba2e995509e225c1699ed88171bd79b054a6c`, `if: ${{ !cancelled() }}`) + `python3 -m unittest -v tests.test_site.Site.test_live` -> `site / build`, `site / deploy`, `site / verify` all `success`; `test_live` OK (56.365s, 0 skipped, HTTPS live parity byte-for-byte).
4. [PASS] Run the kit's drift check in the build and in GitHub's -> `python3 -m unittest -v tests.test_site` (`test_drift_is_named`, `test_an_old_picture_is_named`, `test_workflow_authority_boundary` incl. HTTP 503 recovery & `@main` rejection, `test_source_vs_live_separation`) + `Build` `52152818162` (`ubuntu-latest` green, `windows-latest` running) -> all 9/9 local checks OK and `test_live` OK.
5. [PASS] Repair on a schedule with the kit's workflow -> Proof A `Site` run `52134077251` (`8ca4f4a` -> bot commit `52d5759`, 1 file `README.md` 1+/1-, 5/5 jobs green), Proof B `Site` runs `52139979463` (opened issue #2 without modifying prose) and `52141732906` (commented `"Nothing is left."` and closed issue #2, 5/5 jobs green), and `test_repair_atomicity_and_recovery` (incl. concurrent `README.md` prose edit) + `test_family_list_validation_and_site_swap` -> all passed end-to-end; `gh issue list --state open` is `[]`.
6. [PASS] Tell lanes `impossible/apps`, `impossible/brand` and `impossible/watcher` that the address answers -> `helio` notices `1798364415527366-f14cfd`, `1798364415672698-318574`, `1798364415802339-c3fda8`; ImpossibleSDK `e2d824536db3` added Sudoku to `site/family.json`; live check 2026-12-27T17:14Z across all 13 `family.json` entries -> all 13 HTTP 200; `icons`, `cursors`, `wallpapers`, `sounds`, `screensavers` link `https://sudoku.impossibleos.co/` and `brand` links `rizonesoft/Sudoku`.
7. [PASS] Set the address of the GitHub page with `gh repo edit` after the site has answered -> `python3 tools/readme.py --github` + `gh repo view --json homepageUrl,description,repositoryTopics` -> `homepageUrl: "https://sudoku.impossibleos.co/"`, matching description, and all 9 sorted topics.

## Completion review: astra (`gpt-6.3-astra` via `codex`)

- Writer: agy
- Writer model: gemini-pro-orchestrator-neon
- Run: 2026-12-27T18:51:51Z
- Candidate: 3512fe18123cd655679e0d6d35a4fc80a6f8d4be
- Effort: low
- Lenses: plan-delivery, record
- Lines: 42
- Digest: 66b1c8d63e28d3f2

## Part 1. Completeness

**The section is incomplete.** Two checked obligations remain unearned.

1. **present**. Required site facts and missing-field refusals. `tests/test_site.py:291-367`.
2. **present**. Generated website, guides, accessibility audit, theme persistence, mobile layout and script-free navigation on the local build. `tests/test_site.py:677-797`.
3. **missing-in-scope, P2**. The required live reader journey remains unproved. The browser tests exercise a temporary local server. The live test checks content drift.
4. **present**. HTTPS publication and byte-for-byte verification. `.github/workflows/site.yml:22-29` and recorded candidate run `52152818910`.
5. **present**. Generated content, screenshot, link, metadata and live-file drift detection. `tests/test_site.py:276-374`.
6. **present**. Family-list validation, interrupted replacement, disk failure, locking and concurrent repair recovery. `tests/test_site.py:375-560`.
7. **present**. Scheduled repair and generated-content republication. Proof A, `docs/reviews/01-sudoku/D01-T01-s31.md:73`.
8. **present**. Prose preservation, issue creation and closure after correction. Proof B, `docs/reviews/01-sudoku/D01-T01-s31.md:74`.
9. **present**. Workflow permissions, pinned reusable workflows and hostile-content checks. `tests/test_site.py:561-675`.
10. **present**. GitHub homepage, description and topics read-back. `docs/reviews/01-sudoku/D01-T01-s31.md:63`.
11. **present**. Three required lane notifications. `docs/phase-runs/2026-12-25-phase-2.md:628`.
12. **missing-in-scope, P2**. Reciprocal family navigation remains incomplete despite the checked item. `docs/reviews/01-sudoku/D01-T01-s31.md:75`.

## Part 2. Excellence

COMPETITOR: Cloudflare Pages with GitHub integration, hosted service

The scheduled lenses limit this pass to delivery and evidence. The candidate has not established superiority while these contractual journeys remain incomplete.

1. **in-scope, P2**. Establish the complete reader journey against production. Target all four guides, return navigation, theme persistence and script-free navigation on the live HTTPS origin.
2. **in-scope, P2**. Complete reciprocal discovery. Target direct Sudoku website links from all 12 other family members.

## Gap list

1. **P2.** Reciprocal family navigation was marked complete prematurely. `missing-in-scope`, `in-scope`.  
   Class: reciprocal-family-links  
   Path: A visitor arrives from another Impossible family website and wants to discover Sudoku.  
   Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1693` against `docs/reviews/01-sudoku/D01-T01-s31.md:75`. Five siblings link directly, Brand links the repository, and six siblings lack a Sudoku link. Notification and external ownership do not satisfy the recorded completion condition.

2. **P2.** The live reader journey lacks the required proof. `missing-in-scope`, `in-scope`.  
   Class: live-reader-journey  
   Path: A visitor navigates the published website, changes themes or follows guides without JavaScript.  
   Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1671-1675` against `tests/test_site.py:269-274,680-722,781-793`. Browser navigation uses `_serve_directory(out)` locally. The live checkpoint calls `program_pages.check` without exercising the production browser journey. The recorded byte comparison cannot establish browser interaction and persistence on that origin.

LENS plan-delivery: findings
LENS record: findings
HIGHEST: P2
COMPLETION: gaps

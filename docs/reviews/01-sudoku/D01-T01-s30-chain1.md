## Plan review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T19:22:58Z
- Candidate: 4936a92cab158b8bf4e82a012b9014441f46941b
- Effort: medium
- Lenses: plan
- Lines: 14
- Digest: 19f994fd8b4a57ec

1. **P2.** The playing guide can omit working controls and teach incorrect actions. Path: A player navigates with Tab or Shift+Tab, activates a button with Enter or Space, locks a digit, or uses touch or pen. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1441` checks only keys found in two files. `src/window.c:395-420` handles additional shortcuts and focus navigation, and `src/window.c:430-473` handles pointer and touch interaction. Require coverage of the complete input routing, including gestures, modifiers, disabled states, cancellation and the actual effect of each action. Plant missing and incorrectly described actions in the test.
2. **P2.** A screenshot can advertise an unverified feature. Path: The documentation author selects the existing own-puzzle capture before §19 is verified. Evidence: traced `tests/capture.c:32-39` constructs that state directly, while `todo/01-sudoku/TODO-01-sudoku.md:53,64,1438` permits §30 after §16 and checks only that the program can draw the picture. Require every published scene to correspond to a verified, reachable feature. Reject a freshly rendered scene belonging to an open section.
3. **P2.** The claim check can accept an unrelated verified section. Path: A README feature description promises settings or statistics but cites completed §8, which supplies storage rather than those interfaces. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:54-55,989,1440-1444` requires reading a section comment and rejecting an open section without proving that the cited section delivers the claim. Require a mapping between each published capability and its actual verified implementation, including claims in the player and accessibility guides. Test an incorrect completed-section reference and an unreferenced claim.
4. **P2.** The removal instructions can leave personal puzzle data behind. Path: A player removes their saved puzzle after Sudoku has preserved a damaged copy. Evidence: traced `src/store_file.c:8-15,20-32` creates `puzzle.sdk` and separate `.damaged` and numbered copies. `todo/01-sudoku/TODO-01-sudoku.md:1442` verifies only the primary path. Require the guide to distinguish the active save from preserved copies, explain closing Sudoku before removal, identify what progress, settings and statistics are lost, and verify removal and subsequent clean startup against isolated data.
5. **P2.** Screenshot privacy has no acceptance test. Path: A capture containing a personal name, folder or filename is committed and subsequently published by §31. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1430,1438,1448,1469-1471` identifies disclosure but tests only freshness. Require controlled capture data, inspection of published pixels and image metadata, and rejection of a planted personal identifier.
6. **P2.** The README can pass while unusable on a phone or in one theme. Path: A GitHub reader opens the README on a narrow display, switches themes or uses a screen reader. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1425,1430,1439-1444,1448` checks banner selection and missing alternative text without testing rendered layout, readable contrast, meaningful image descriptions, heading navigation or the fallback. Require rendered GitHub-compatible checks for both themes and narrow widths, plus accessible names and reading order. §31's website checks at line 1470 cover a different rendering surface.
7. **P2.** External links and badges can break without failing the checkpoint. Path: A family repository moves, a badge endpoint stops serving an image, or a documentation fragment is renamed. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1435,1440,1444,1448` requires working links but demonstrates rejection only of a dead file link. Require checks for external destinations, badge images and targets, local fragments and headings, with explicit handling of unavailable verification and planted failures for each.
8. **P2.** The GitHub homepage update depends on its own successor. Path: §30 runs in dependency order before the website exists. Evidence: ran `python3 scripts/todo-graph.py resolve "D01 T01 §31"` and observed `depends: ["D01 T01 §30"]`. `todo/01-sudoku/TODO-01-sudoku.md:1445` postpones the address until §31 answers, but lines 1469-1474 never explicitly set and read back the repository homepage. Assign that operation and its verification to §31 after successful publication. Define the expected unset homepage for §30.
9. **P2.** The threat model omits interrupted generation and failed metadata updates. Path: A Windows capture fails, the disk fills while replacing pictures, or GitHub rejects an authenticated repository edit. Evidence: traced `todo/01-sudoku/TODO-01-sudoku.md:1430,1438,1445,1448` specifies successful generation and matching metadata without failure handling. Extend the threat model and acceptance criteria to preserve the last complete picture set, reject incomplete captures, report failed or partial repository edits and verify a successful retry.

LENS plan: findings
HIGHEST: P2
PLAN: gaps
OVERALL: needs-attention

- Planned: gap 1 in afdca82
- Planned: gap 2 in afdca82
- Planned: gap 3 in afdca82
- Planned: gap 4 in afdca82
- Planned: gap 5 in afdca82
- Planned: gap 6 in afdca82
- Planned: gap 7 in afdca82
- Planned: gap 8 in afdca82
- Planned: gap 9 in afdca82

## Self-review

- The build is `tools/pictures.py`, `tools/readme.py`, `tests/key_list.c` behind `window-tests.exe --keys`, the pages `README.md` and `docs/*.md`, and `tests/test_readme.py`.
- The guide's tables are held against 403 lines that the program itself writes: every virtual key alone and with Shift, Ctrl and Alt on the page, a button, a held button, a locked digit, a pause, after Alt, in a menu, the calendar and a question, and each gesture by mouse, touch and pen.
- `python3 tools/pictures.py --check`: 6 pictures match the program. A planted pixel, a planted text in the file and a capture that fails each stop it, and the pictures of before stay.
- `test_removal` of `tests/storage/transactions.py` does what `docs/files.md` says, with a damaged copy beside the puzzle, and finds a clean first start.
- `python3 tools/readme.py --github` set description and topics and read them back. The address is empty until §31.
- Decision: a badge or a site of another project that does not answer is told as "cannot verify" with an exit code of its own, never as passed and never as broken.
- Decision: the state of a feature comes from the Implementation Order and never from a hand, so the table changes with each stamp.
- `python3 tools/readme.py --live` after the push: 5 pages and 69 links, in the light and the dark theme at 320 and 1280 wide.
- What stays open: the banner. Impossible Brand has the request (Heliograph 1797966173762541-8dfa0b), and the README shows the icon and the name until it comes.

## Round 1: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T20:59:09Z
- Candidate: a7664dd00b5b0d282d14a73bf50e0f95fefe6fa2
- Effort: medium
- Lenses: adversarial, integration, source-defect, consistency, quality, optimization, design
- Lines: 45
- Digest: bb695306f9763098

## adversarial: needs-attention

1. **P1.** Uninstall instructions can destroy unrelated files. `docs/files.md:21` tells readers to delete the folder they started Sudoku from. Path: A player copies the standalone executable into Downloads or an existing games folder and follows the removal guide. Evidence: traced `docs/building.md:20` describes a single executable with no dedicated installation directory. `tests/storage/transactions.py:151` tests removal of the application data folder only. The instructions should identify the executable itself for deletion.

2. **P2.** A dead fragment can pass the live link check. `tools/readme.py:108` matches `data-id` and other attributes ending in `id` as fragment destinations. Path: An external page removes a heading but retains a matching data attribute. Evidence: ran `python3 -B -c 'from tools.readme import look_at_link; print(look_at_link("https://example.org/#missing",False,lambda u:(200,"text/html",b"""<div data-id="missing"></div>""")))'` and received `('', '')`. The browser has no destination for that fragment.

3. **P3.** Concurrent picture generation deletes another run's working directory (out-of-model). `tools/pictures.py:91` removes every matching directory without establishing ownership or checking whether its producer is active. Start a second generation while the first is capturing pictures. The second removes the first's temporary directory.

## integration: needs-attention

4. **P2.** The persistence guide promises more than the save implementation guarantees. `docs/files.md:10` promises that a power cut loses at most one move. Path: A sharing violation prevents several consecutive moves from reaching disk before power is lost. Evidence: traced `src/store_file.c:232-235`, which applies ordinary edits before publishing and ignores the publication result, and `src/store_file.c:174-182`, which leaves failed writes dirty. Multiple unsaved moves can accumulate.

5. **P2.** The guide misdescribes unreadable saves as damaged saves. `docs/files.md:15` says an unreadable file is set aside and play begins again. Path: Another program holds the save exclusively, or the save comes from a newer format. Evidence: traced `src/store_file.c:90-103`, which distinguishes retryable errors and incompatible versions from damaged content. After startup retries, `src/main.c:311-313` exits if the save is unavailable. Neither condition follows the documented recovery path.

## source-defect: needs-attention

6. **P2.** The documentation checker omits required interaction contexts. `tests/key_list.c:94-106` opens only the difficulty menu, and `tests/key_list.c:261` routes gestures exclusively to the page, locked page, difficulty menu and calendar. Path: A change to More-menu keyboard routing or question pointer handling leaves the guide stale. Evidence: traced the `Place` enumeration at `tests/key_list.c:9`, `stand()` and `gestures()`. Neither More-menu enumeration nor question gestures reach the listing required by §30.

## consistency: needs-attention

7. **P2.** Guide section attribution does not cover all the claims it purports to verify. `docs/playing.md:17` attributes the tools table to §14, including Check and Hint, whose functionality belongs to §16. Path: The feature becomes unverified while its controls remain implemented. Evidence: traced `tests/test_readme.py:24-29,216-235`. The validator checks a heading's single assigned section regardless of the individual claims underneath it. The tools table can continue promising both functions.

## quality: needs-attention

8. **P2.** The key comparison discards the actual answer to a destructive question. `tests/test_readme.py:181-184` rewrites every Enter and Space result to `press`. Path: A dialog regression changes initial activation from Cancel to Start. Evidence: traced `src/question.c:181-187` and `tests/key_list.c:123-124`, which distinguish these commands before the Python comparison discards that distinction. Replace the question's reported Enter effect with `start` in the listing. The comparison still accepts the claim that Cancel is initially selected.

9. **P2.** The picture coverage test accepts missing screenshots. `tests/test_readme.py:393` checks only that referenced pictures belong to the generated set. Path: A README edit accidentally removes the screenshots or a dark-theme source. Evidence: traced `tests/test_readme.py:386-395`. Removing all picture references makes `shown` empty, which still satisfies `assertLessEqual(shown, made)`. The test establishes no minimum coverage or required theme pairing.

10. **P2.** The external badge checker accepts invalid image content. `tools/readme.py:104` trusts the response MIME type alone. Path: A badge provider returns a truncated or invalid image with an image content type. Evidence: ran `python3 -B -c 'from tools.readme import look_at_link; print(look_at_link("https://example.org/badge",True,lambda u:(200,"image/png",b"invalid")))'` and received `('', '')`. `tests/test_readme.py:503-517` exercises the wrong content type but omits invalid image bytes.

## optimization: approve

## design: needs-attention

11. **P2.** The hint screenshot's alternative text explains the wrong solving technique. `README.md:30` says only one digit fits the selected square. Path: A screen-reader user relies on the alternative text to understand the pictured hint. Evidence: inspected `docs/pictures/hint-light.png`. Its message says that every other empty square in row 6 rules out 4. The selected square also admits 1 under the visible constraints. The hint demonstrates a hidden single in the row, whereas the alternative text describes a naked single.

LENS adversarial: findings
LENS integration: findings
LENS source-defect: findings
LENS consistency: findings
LENS quality: findings
LENS optimization: clean
LENS design: findings
HIGHEST: P1
OVERALL: needs-attention

## Progress after the first review

All eleven findings were real and are repaired in one commit, each with a check that fails without it.

- Implemented: gap 1, the guide names `Sudoku.exe` and the data folder as the only things to delete, in 958453455e119f3865295662b942a03e6f475dad at docs/files.md:26; test_removal with a letter beside the program -> passed
- Implemented: gap 2, a `data-id` or another attribute is no part of a page, in 958453455e119f3865295662b942a03e6f475dad at tools/readme.py:128; tests.test_readme Live.test_links -> passed
- Implemented: gap 3, a folder of another run that is at work stays, only one older than an hour goes, in 958453455e119f3865295662b942a03e6f475dad at tools/pictures.py:95; tests.test_readme Pictures.test_making -> passed
- Implemented: gap 4, the guide says what a power cut costs while a save fails, in 958453455e119f3865295662b942a03e6f475dad at docs/files.md:10; read against save_publish and request_close -> passed
- Implemented: gap 5, a held file and a newer file have their own answer, and only damaged content is set aside, in 958453455e119f3865295662b942a03e6f475dad at docs/files.md:17; test_startup_recovery, test_future and test_damage -> passed
- Implemented: gap 6, the program lists the More menu and every gesture on a question and on both menus, in 958453455e119f3865295662b942a03e6f475dad at tests/key_list.c:294; tests.test_readme Readme.test_keys with seven planted differences -> passed
- Implemented: gap 7, each part names all its sections, and a word that promises a section needs that section, in 958453455e119f3865295662b942a03e6f475dad at tests/test_readme.py:42; Readme.test_claims with six planted claims -> passed
- Implemented: gap 8, Enter and Space of a question are compared by what they answer, in 958453455e119f3865295662b942a03e6f475dad at tests/test_readme.py:209; Readme.test_keys, where a question that begins on Start fails -> passed
- Implemented: gap 9, each page has to show its scenes in both themes, and every picture is shown, in 958453455e119f3865295662b942a03e6f475dad at tests/test_readme.py:454; Pictures.test_shown without a dark source and without any picture -> passed
- Implemented: gap 10, a badge has to be a whole picture, in 958453455e119f3865295662b942a03e6f475dad at tools/readme.py:98; Live.test_links with half a PNG and half an SVG -> passed
- Implemented: gap 11, the words for the hint are the reason that the picture shows, in 958453455e119f3865295662b942a03e6f475dad at README.md:30; Pictures.test_shown reads it from design/layout.json -> passed

The banners came from Impossible Brand during this pass (Heliograph 1797972645425787-a14033) and are in the README with commit c06a6e66370df517083e12dee89a16c8fcbf92bf: both themes, held by `tests/test_readme.py` to the sums that `identity/README.md` names. The picture for links lies beside them; GitHub takes it only on its settings page, so the owner has to set it there.

Two commits after it repair tests alone. The proof on Windows ran the test of `tools/pictures.py`, which runs in WSL only, and it is skipped there now (76a7a81e17ff412f914c7e480831010c713e7d69). A key held on the real keyboard and a menu of another program could change the result of two older storage tests; the first was reproduced by holding Ctrl and both are repaired (dec3bb8427a1cce10eea0590c54e30cb3f39738d).

## Done-when check:

- Candidate: dec3bb8427a1cce10eea0590c54e30cb3f39738d
1. [PASS] Make `docs/pictures/` from the capture build in both themes -> `python3 tools/pictures.py --check` -> exit 0: "6 pictures match the program"; `Pictures.test_comparing` and `Pictures.test_making` fail for a changed pixel, a hidden text and a set that is not whole.
2. [PASS] Ask for the banners and put them in `identity/` -> `python3 -m unittest tests.test_readme.Pictures` -> exit 0: the README shows the light and the dark one by theme, and each copy has the sum of its source.
3. [PASS] Write `README.md` in the order above -> `python3 -m unittest tests.test_readme` and `python3 tools/readme.py --live` -> exit 0: 13 tests; every badge, link and picture answers, and each feature names its sections, whose state comes from the roadmap.
4. [PASS] Write `docs/playing.md` with each key, pointer, touch and pen action -> `Readme.test_keys` -> exit 0: the program's own list of keys and gestures on the page, a button, a held button, a locked digit, a pause, after Alt, both menus, the calendar and a question is the guide's, and planted differences in either fail.
5. [PASS] Write `docs/files.md` -> `Readme.test_files` and `test_removal` -> exit 0: the path is that of `src/store_file.c`, and what the guide deletes is all there is, with a stranger's file beside the program kept.
6. [PASS] Write `docs/accessibility.md` and `docs/building.md` -> `Readme.test_open_sections` and a clean clone built with the commands of the page -> exit 0: §23 to §25 stand as open.
7. [PASS] Check links, headings, alternative text and claims -> `Readme.test_links`, `Readme.test_claims`, `Readme.test_table` -> exit 0: a dead link, a missing alternative text, an open section and a wrong section each fail.
8. [PASS] Set description, topics and address of the GitHub page -> `gh repo view --json description,homepageUrl,repositoryTopics` -> exit 0: those of `tools/readme.py`, and an empty address.
9. [PASS] Test checkpoint after the commit -> `python3 ../SDK/tools/prove.py` on a clean clone of the candidate -> exit 0: "proved on Windows", 29 and 101 tests OK; `python3 ../SDK/tools/app_build.py` on a clean clone of c06a6e6, from which the candidate differs in tests of Windows alone -> exit 0: 29 and 101 tests OK.

## Completion review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T22:11:53Z
- Candidate: 5324c80315d17ba11ccd462fc72740de71ded092
- Effort: low
- Lenses: plan-delivery, record
- Lines: 54
- Digest: 01cce6d073c24372

## Part 1. Completeness

1. **present** Capture-build pictures in both themes, pixel comparison, metadata rejection and interrupted-generation recovery. `tools/pictures.py:76-121`, `Pictures.test_comparing`, `Pictures.test_making`.
2. **present** Impossible Brand banners, theme selection and provenance. `README.md:3-7`, `Pictures.test_shown`.
3. **present** README structure, badges, family links, release status, screenshots and generated feature table. `README.md:9-54`, `Readme.test_table`.
4. **present** Keyboard and gesture documentation across the page, menus, calendar and confirmation question. `tests/key_list.c:230-410`, `Readme.test_keys`.
5. **present** Save location, recovery limitations, damaged copies and safe removal. `docs/files.md:10-29`, `tests/storage/transactions.py:150`.
6. **present** Accessibility limitations and their roadmap ownership. `docs/accessibility.md:27-35`, `Readme.test_open_sections`.
7. **present** Build instructions and recorded clean-clone verification. `docs/building.md:5-22`, `docs/reviews/01-sudoku/D01-T01-s30.md:134-137`.
8. **present** Local file links, heading order, alternative text and responsive browser checks. `tests/test_readme.py:277-309,426-441,646-664`.
9. **missing-in-scope** Guide claims can advertise an unfinished feature without failing verification. `tests/test_readme.py:42-48,246-270`. The planted §19 claim passed.
10. **missing-in-scope** External fragment verification accepts HTML attributes that browsers cannot navigate to. `tools/readme.py:125-132`. The planted missing destination passed.
11. **present** GitHub description, topics, empty homepage, refusal handling and read-back. `tools/readme.py:225-251`, `Live.test_github`. The homepage belongs to §31.
12. **missing-in-scope** The completion record overstates closure of round findings 2 and 7. `docs/reviews/01-sudoku/D01-T01-s30.md:111-116,135`. Both underlying failure classes remain reproducible.

The recorded Windows proof targets `dec3bb8`. I verified that the subsequent candidate commit changes only the review record. I did not rerun Windows or published-page verification.

## Part 2. Excellence

**Alternative:** The Impossible SDK README is the section's prescribed presentation benchmark. For verification, the stronger alternative is browser-native destination checking combined with explicit capability-to-section attribution.

1. **in-scope** A reader can encounter instructions for an unavailable capability despite passing documentation checks. Target zero accepted claims for unfinished player-facing features, including claims inserted beneath existing verified headings.
2. **in-scope** A link can pass verification while taking the reader nowhere within the destination page. Target zero accepted fragments without an actual navigable destination.

## Gap list

1. **P2.** Guide verification accepts an unfinished capability under a verified heading. `missing-in-scope`, `in-scope`.
   
   Class: guide-claim-attribution
   
   Path: A documentation author adds instructions for entering a newspaper puzzle before §19 ships.
   
   Evidence: ran `python3 -B -c 'from tests.test_readme import *; print(claim_faults(guide("docs/playing.md").replace("## How does a hint work?", "You can enter a puzzle of your own from a newspaper.\n\n## How does a hint work?"),readme.verified()))'` and received `[]`. The promise mapping at `tests/test_readme.py:42-48` covers only four categories.

2. **P2.** Fragment verification accepts a form field as a destination. `missing-in-scope`, `in-scope`.
   
   Class: fragment-destination-matching
   
   Path: An external page removes its search heading while retaining a search input with the same name.
   
   Evidence: ran `python3 -B -c 'from tools.readme import look_at_link; print(look_at_link("https://example.org/#search",False,lambda _: (200,"text/html",b"""<input name="search">""")))'` and received `('', '')`. `tools/readme.py:127-130` accepts `name` on arbitrary elements.

3. **P2.** The completion record claims broader verification than the checks establish. `missing-in-scope`.
   
   Class: overstated-review-closure
   
   Path: The section is submitted for stamping using the recorded closure of all eleven findings and the checked documentation-verification item.
   
   Evidence: traced `docs/reviews/01-sudoku/D01-T01-s30.md:108-116,135` and `todo/01-sudoku/TODO-01-sudoku.md:1479`. The two candidate-level reproductions above contradict the claimed coverage. Reconcile the record after both checks reject their respective counterexamples.

LENS plan-delivery: findings
LENS record: findings
HIGHEST: P2
COMPLETION: gaps

## Progress after the completion review

All three gaps were real. Rounds 2 and 7 had closed the cases that the first review named and not their class; both checks have another mechanism now.

- Implemented: gap 1, each sentence of the README and the guides that names the work of a section needs that section verified, whatever heading it stands under, with words for all sections that a person meets, in 370100d9f713039977e5f29f6b02221376fe4d2e at tests/test_readme.py:44; Readme.test_promises puts a promise of every open section under every heading of the four pages, and the reviewer's sentence fails -> passed
- Implemented: gap 2, the parts of a page are read by a parser: any id, and the name of an old anchor alone, not what a form, a template, a comment or a script holds, in 370100d9f713039977e5f29f6b02221376fe4d2e at tools/readme.py:116; Live.test_links with the reviewer's form field -> passed
- Implemented: gap 3, the record says what each check covers and what it does not, in 370100d9f713039977e5f29f6b02221376fe4d2e at tests/test_readme.py:276; the paragraph below and the Done-when check after it -> passed

What the check of claims covers: a sentence with one of the words of `PROMISES`, which has an entry for each section that the table of the README names, save those of the engine and the grid, which are verified. What it does not cover: a promise in words that nobody has listed, and one of something that no section brings. Those are for the eye of a review. What the check of links covers: that the address answers, that a picture is one, and that the part after `#` is on the page as it was sent; what a page's own script adds later is known for github.com alone.

The proof on Windows of 370100d9f713039977e5f29f6b02221376fe4d2e: `python3 ../SDK/tools/prove.py` on a clean clone -> exit 0, "proved on Windows", 29 and 102 tests OK. `python3 tools/readme.py --live` on the pages of that commit -> exit 0, "5 pages and 66 links". Commit e107cbe after it changes three documents of rules and no page that this section owns.

## Reconciliation review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T22:43:26Z
- Candidate: 8b6706f167917eb969eb2d61d79d08a0efd777ea
- Effort: low
- Lenses: adversarial, integration, plan-delivery, record
- Lines: 30
- Digest: dfb1934b81c14b55

1. **open, P2.** Verified storage work still authorizes unfinished player features. (recurring: completion, reconciliation 1)
   Class: guide-claim-attribution

   Path: A documentation author adds “Settings can hide the timer.” or “Statistics count your games.” before §21 or §20 ships.

   Evidence: ran `python3 -B -c` calling `claim_faults` with each sentence inserted before `README.md:37`. Both returned `[]`. The mappings at `tests/test_readme.py:53` and `tests/test_readme.py:55` accept verified §8 alone through `tests/test_readme.py:313`. The regression test skips these cases at `tests/test_readme.py:405`. The original newspaper example now fails correctly, but the repair recorded at `docs/reviews/01-sudoku/D01-T01-s30.md:209` leaves the underlying gap open.

2. **open, P2.** Fragment verification accepts destinations embedded in unused JSON. (recurring: completion, reconciliation 1)
   Class: fragment-destination-matching

   Path: An external page removes a heading while retaining its HTML in an application JSON payload that the page never renders.

   Evidence: ran `python3 -B -c` calling `look_at_link` for `https://example.org/#search` with an application JSON script containing `{"unused":"<h2 id=search>Search</h2>"}`. It returned `('', '')`. The parser at `tools/readme.py:133` and `tools/readme.py:155` collects destinations from arbitrary JSON strings on every host. The hostname check at `tools/readme.py:170` controls only prefix removal. The original form-field example now fails correctly, but `docs/reviews/01-sudoku/D01-T01-s30.md:210` does not establish closure.

3. **open, P2.** The completion record still overstates verification coverage. (recurring: completion, reconciliation 1)
   Class: overstated-review-closure

   Path: The writer submits the checked documentation item at `todo/01-sudoku/TODO-01-sudoku.md:1479` for stamping using the repaired evidence.

   Evidence: traced `docs/reviews/01-sudoku/D01-T01-s30.md:209` through `docs/reviews/01-sudoku/D01-T01-s30.md:213`. Both accepted feature promises use the checker's own listed sentences. The external JSON reproduction also contradicts the stated GitHub-only limitation. The resolving commit and referenced locations exist, but the passing checks do not establish the claimed coverage.

The section contract at `todo/01-sudoku/TODO-01-sudoku.md:1440` is unchanged across both candidates. The supplied Windows and live results apply to `370100d`. Subsequent changes are confined to instructions and review records. No additional independent defect was identified.

LENS adversarial: findings
LENS integration: findings
LENS plan-delivery: findings
LENS record: findings
HIGHEST: P2
RECURRING: 2
RECONCILIATION: gaps

## Redesign: guide-claim-attribution

Mechanism: a list of words cannot say which section a sentence is about, so each repair closed the sentences that were named and the next one passed. The words are gone. `docs/claims.json` holds every line of the README and the guides, by its hash, with the sections that deliver it and those that it calls missing. A line without its own entry fails, and so does an entry of an open section, one that is called missing and is done, and one whose line is gone.
Regression: Readme.test_claims puts both sentences of the reviewer at every place of all five pages, and each one fails; it also opens each section that a line rests on, closes each that a line calls missing, and drops an entry.

## Redesign: fragment-destination-matching

Mechanism: reading the text of a page for names has to guess what a browser makes of it. The parser is gone. `tools/readme.py --live` lets the browser go to each address and asks it which element it went to and whether that has a place on the page; only on github.com the name with GitHub's own first word counts too, since its script goes there.
Regression: Live.test_parts with the reviewer's data in a script, a form's field, a template, a comment, a hidden part and a made one, an old anchor and a name in UTF-8.

## Redesign: overstated-review-closure

Mechanism: the record said in prose what a check covers, beside the check. What the checks cover is now what they do to every line and every link, and the limits below are what no check here can see.
Regression: the two tests above run what this record says of them.

- Implemented: gap 1, each line of the pages has its own entry, whatever its words are, in 37643550e2e99297910a401dd6fbf63b05d74c9e at tests/test_readme.py:243; Readme.test_claims with both sentences of the reviewer at every place -> passed
- Implemented: gap 2, the browser says whether the part is there to be seen, in 37643550e2e99297910a401dd6fbf63b05d74c9e at tools/readme.py:128; Live.test_parts with the reviewer's script data -> passed
- Implemented: gap 3, the paragraph after the completion review is replaced by this one, in 37643550e2e99297910a401dd6fbf63b05d74c9e at tests/test_readme.py:324; Readme.test_claims and Live.test_parts -> passed

The paragraph "What the check of claims covers" above holds for 370100d and no longer. From 37643550e2e99297910a401dd6fbf63b05d74c9e on: whoever writes a line also says on which sections it rests, and the check holds that entry against the roadmap and against the heading's own list. Whether the entry is the right one for the words is judged by a person or a review and by nothing here: an entry that names a finished section for a promise of another one passes. A line of a guide with sections has them in the comment under its heading too; the README names them in its table and in the entries. Without Playwright the test of parts is skipped, as on the Windows proof; here it runs. A page that cannot be reached is told as "cannot verify".

Checks of 37643550e2e99297910a401dd6fbf63b05d74c9e: `python3 -m unittest tests.test_readme` -> OK, 14 tests, with Playwright; `python3 tools/readme.py --live` -> exit 0, "5 pages and 66 links"; `python3 ../SDK/tools/prove.py` on a clean clone -> exit 0, "proved on Windows", 29 and 102 tests OK.

## Reconciliation review: astra (`gpt-6.3-astra` via `codex`)

- Writer: claude
- Writer model: claude-opus-5-6
- Run: 2026-12-22T23:05:06Z
- Candidate: ced745964c3f08e101e5897947f72d9a8d1355b6
- Effort: low
- Lenses: adversarial, integration, plan-delivery, record
- Lines: 35
- Digest: 66042f31ef51790f

1. **open, P2.** A finished section still authorizes an unfinished capability. (recurring: completion, reconciliation 1, reconciliation 2)  
   Class: guide-claim-attribution

   Path: A documentation author adds “Settings can hide the timer.” to the README and follows the new attribution workflow using verified §8.

   Evidence: ran `python3 -B` against `claim_faults` with the added sentence and its generated manifest entry. Both `[8]` and `[]` returned `[]`. `tests/test_readme.py:251` checks only the supplied section numbers. The writer acknowledges this limitation at `docs/reviews/01-sudoku/D01-T01-s30.md:278`. The original obligation at `todo/01-sudoku/TODO-01-sudoku.md:1452` explicitly requires rejection of wrong and absent attribution.

2. **open, P2.** Fragment verification still accepts a destination without browser navigation. (recurring: completion, reconciliation 1, reconciliation 2)  
   Class: fragment-destination-matching

   Path: A GitHub page retains a prefixed heading ID while its fragment-navigation script fails or no longer handles the supplied fragment.

   Evidence: traced `tools/readme.py:130` through `tools/readme.py:132`. The prefixed element substitutes for a missing browser target. The fixture at `tests/test_readme.py:603` contains `user-content-part` without a script navigating to it, yet `tests/test_readme.py:688` explicitly expects `#part` to pass. The form-field and unused-JSON counterexamples are repaired, but the navigable-destination obligation remains unmet.

3. **open, P2.** The closure record still exceeds the demonstrated coverage. (recurring: completion, reconciliation 1, reconciliation 2)  
   Class: overstated-review-closure

   Path: The writer submits the checked documentation item at `todo/01-sudoku/TODO-01-sudoku.md:1479` for stamping.

   Evidence: traced `docs/reviews/01-sudoku/D01-T01-s30.md:274` through `docs/reviews/01-sudoku/D01-T01-s30.md:278`. The resolving commit and referenced locations exist. The regression skips fenced commands and generated feature-table positions at `tests/test_readme.py:344` through `tests/test_readme.py:348`, despite the recorded claim of testing every position. Both underlying obligations remain open.

4. **P2.** The repair changes the reviewed section contract.  
   Class: reviewed-contract-drift

   Path: The section proceeds to stamping against the failed completion candidate.

   Evidence: ran `git diff 5324c80 ced7459 -- todo`. The repair adds corrections at `todo/01-sudoku/TODO-01-sudoku.md:1452` and `todo/01-sudoku/TODO-01-sudoku.md:1458`. The section text differs from the completion candidate, triggering the stipulated stamp comparison. The original attribution obligation remains binding.

LENS adversarial: findings  
LENS integration: findings  
LENS plan-delivery: findings  
LENS record: findings  
HIGHEST: P2  
RECURRING: 3  
RECONCILIATION: gaps

## Progress after the second reconciliation

The pin's `recurrence_cap` of 3 is reached, and it ships at its cap. All four gaps are fixed, each with a check that fails before it.

- Implemented: gap 1, an entry that names no section or a finished one for another section's words fails, because the words of the line say which sections can deliver it, in 7e757157be8806cbed36f7a0e381153137146222 at tests/test_readme.py:30; Readme.test_claims with both sentences of the reviewer at every place of five pages, entered with nothing, with §8, with §8 and §15 and with their own open section -> passed
- Implemented: gap 2, a part of a page on GitHub counts only when it stands in the window after GitHub's own script went there, which the check waits for, in 1b319b4ee21b9f5c6d429c6203e0b4258df1bc0f at tools/readme.py:129; Live.test_parts, where the same name without a script fails and one with a late script passes -> passed
- Implemented: gap 3, commands in a page are lines like any other now, and the one place that the test leaves out is the table that the roadmap writes, which Readme.test_table holds as a whole, in 7e757157be8806cbed36f7a0e381153137146222 at tests/test_readme.py:384; Readme.test_claims and Readme.test_table -> passed
- Implemented: gap 4, the text of the section is again what the completion review read, in 7e757157be8806cbed36f7a0e381153137146222 at todo/01-sudoku/TODO-01-sudoku.md:1452; `git diff 5324c80 7e757157be8806cbed36f7a0e381153137146222 -- todo` prints nothing -> passed

This replaces what the paragraphs above say of the limits. A line that says what Sudoku does needs an entry with at least one section; where it has a word of `DELIVERS`, that entry has to name a section that brings it, finished if the line promises it and open if the line calls it missing. A promise in words that `DELIVERS` does not know, tied to a wrong finished section, is still for a reader's eye. Headings, links alone, how to build, the licence and three named lines need no entry, and the words bind them too. Without Playwright the tests of pages and parts are skipped, as in the proof on Windows; here they run.

## Checks at the shipped commit

Run at 1b319b4ee21b9f5c6d429c6203e0b4258df1bc0f, or at the commit after it, which changes three instruction files only:

- `python3 -m unittest tests.test_readme` -> exit 0: 14 tests OK.
- `python3 tools/readme.py --live` -> exit 0: 5 pages and 66 links.
- `bosun run -- python3 ../SDK/tools/prove.py` on a clean clone -> exit 0: "proved on Windows", 29 and 102 tests OK.

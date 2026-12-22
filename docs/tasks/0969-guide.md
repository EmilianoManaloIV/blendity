# 0969: Auto Colliders first walkthrough

- **Status:** in review
- **Authorization:** Owner approved all 39 Auto Colliders 1.2.3 tasks on 2026-12-21. Hub dispatched row 0969.
- **Requirements:** R-09, R-08
- **Decisions:** ADR 0196. No new decision needed.
- **Implementation:** Assigned guidance worker
- **PR:** Hub draft #551

## Goal
A first-time user can fit static collision, diagnose a blocked route and check what reached an engine.

## Scope
- In scope are Learn text, a reproducible building, prop and stair walkthrough, warnings and a capability matrix.
- Outside scope are editor behavior, registration, receiver changes and certification.

## Likely files
- docs/guides/auto-colliders.md
- src/editor/lessons.cpp
- docs/tasks/0969-guide.md
- changelog.d/0969-guide.md

## Acceptance criteria
1. A first-time tester can prepare each example, preview, inspect, apply, undo and check the saved result using only the instructions.
2. A reader can identify a blocked opening, stale fit or budget refusal and recover without losing manual work.
3. Explain advanced versus basic controls, geometric versus Play evidence, export limits and each Live Link receiver including unknown delivery.
4. Preserve existing lesson parsing and commands. No editor regressions.

## Tests and checks to run
- Independent first read and static lesson and fragment checks locally. Compare labels to 0956, 0959 and 0960.
- Hub runs Learn and editor tests, editor stress and first-use replay on the joined build. Record revision, examples, warnings, observed routes and receiver versions. Leave unavailable checks open.

## Risks and edge cases
A legacy single collider competes with the fit. Changing a mesh can invalidate a preview. Receiver negotiation, file export and actual physics have different limits.

## Documentation to update
Guide, existing Learn lesson and changelog fragment with README link per ADR 0123.

## Joined verification follow-up

Owner requested completion and repair through the Hub on e38af8a5590331654805c5ff0ee2c8beb341ec0f. The saved-state check now examines body compatibility and reports skipped Jolt objects. The old inactive message and unqualified triangle fallback can mislead users. Reconcile the guide and existing lesson under the same scope.

- Verify the enabled advanced, legacy and dependency-free cases against the Inspector and physics branches. Cover unresolved materials and receiver limits.
- Give a reproducible blocked and clear segment with the same positions as the joined controller test. Distinguish the result from scene traversal and test the warning labels against source.
- Inspect the hosted book covers and relevant content separately. Route book source changes outside this row to Hub. Preserve Learn controls and repeat independent checks. Interactive evidence remains Hub-owned.

## Manual and book source follow-up

Hub authorized the 0969 documentation extension after the e38af8a5 manual check. Update docs/MANUAL.md, docs/book/chapters/user/stage-files.tex and docs/book/chapters/arch/bridges.tex, this spec and the existing fragment. Keep the historical release descriptions, cover versions, installers, generated indexes and 33fa7653 Learn lesson unchanged.

1. Lead the manual and User Guide reader from Learn to a reproducible segment check, apply and reopen, then explain failure recovery, Play and export limits.
2. Contrast the existing basic snapshot with the advanced controller, segment scope, Jolt handling and negotiated receiver capabilities in the engineering book. Label the added material as a supplement to the historical books.
3. Check the fragment, references and lesson parser under ADR 0104. Build both PDFs in isolated scratch with the available TeX tools and inspect changed pages. Record independent verification and any limits in the Hub return. Commit sources only.

## Doorway padding clarification

Hub authorized only docs/guides/auto-colliders.md and this spec for the a40d4c9922f1e712b8a7d19be50bec8db9fe29c5 finding. Hub observed an unpadded arch pass and a 10 mm padded box refusal under Architecture. The passing 20 mm excess limit was a separate diagnostic.

1. Keep the 0.66 m example conditional on jamb padding. Distinguish passage width from the 10 mm maximum excess and the diagonal displacement of a padded box corner.
2. Check the Inspector and controller before describing available settings. Recommend reducing padding and regenerating. Keep the zero-padding walkthrough usable when a padded fit is refused.
3. Verify the arithmetic and source labels independently. Leave lessons, manual, books and fragment unchanged.

## Editable distance limits

Hub authorized a guide and spec correction for 81de3586bf9c3d5fe420d43bd09a8820d9362f67. Update only docs/guides/auto-colliders.md and this file. The editable Inspector fields supersede the earlier display-only behavior.

1. Name both distance fields and distinguish their meanings and Architecture defaults. Keep the 0.020 m excess example optional and explain the cost of increased tolerance.
2. Verify preset reset, applied settings and explicit reload against the joined source. Keep the zero-padding walkthrough and check both the revised labels and arithmetic independently.

## Outcome
Added the guide and expanded Keep a doorway open in Learn. Independent first-time source walkthrough traced the three setups, preview and recovery paths, file checks and receiver scope. Separated scene budget from object limits after that check. All 553 Try-it lines were preserved. Fragment check passed across 92 entries. Producer snapshots and review evidence are in the Hub return for 0969.

First-time interactive reproduction, joined Learn and editor checks, stress, physics, exports and receivers remain open for the Hub. No runtime results are claimed.

At e38af8a5 the source checks matched the controller test coordinates and seven warning messages. The follow-up keeps the lesson controls intact. Both hosted PDFs say version 1.2.1. The User Guide on printed page 40 covers basic compounds only. This gap prompted the book source follow-up. See the 0969 return for exact checks, review and remaining manual work.

The manual and both book chapters now carry a 1.2.3 supplement while preserving the dated covers. Independent source verification against ed44b391 checked both route outcomes, Apply after Undo, the reopened selection and named export restrictions. All 185 bibliography entries are cited. See the Hub return for scratch PDF inspection and verification limits. Release artifacts require a new build from the joined revision.

Doorway padding check at a40d4c99 confirmed the 0.64 and 0.66 m width thresholds and 17.3 mm corner displacement. Architecture defaults to 0.01 m maximum excess in src/scene/ac123/profiles.cpp. At that revision the Inspector displayed that limit and the controller retained it. The guide keeps zero padding for the walkthrough. The fit results above come from Hub. This follow-up checked source and arithmetic without running the editor.

At 81de3586, source checks confirmed eight UI labels, Architecture defaults, the 17.3 mm example and applied profile encoding. Reset and explicit reload restore fit settings without changing avatar size. See src/editor/ac123/inspector.cpp lines 34–41, 145–159 and 408–419, controller.cpp lines 294–300 and 643–666, and tests/ac123/test_inspector.cpp lines 638–678. No native rerun in this documentation follow-up.

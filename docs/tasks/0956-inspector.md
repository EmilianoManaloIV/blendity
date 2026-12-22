# 0956: Inspect Auto Collider previews

- **Status:** in review
- **Authorization:** Owner approved 0932–0970 for 1.2.3 on 2026-12-21, Hub dispatch 0956. Hub authorized the 0960 editor export hooks in world_kit.cpp as a separate follow-up. Hub subsequently authorized collapsible route and part tools on the pending Inspector preview. Hub authorized the joined-review fix for skipped Jolt objects and Moving Objects access on single and batch selections. Hub requested the 0947 distance override follow-up before local installation. Hub authorized a test-only correction for the joined 81de3586 deletion refusal. Hub authorized the bb65bf13 split-selection correction from joined review 33.
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196, ADR 0145
- **Implementation:** project implementer
- **PR:** pending Hub integration

## Goal
Inspect pending collision shapes, adjust an individual part and see what remains applied before committing.

## Scope
- In scope are Inspector controls, validation and recovery guidance. The follow-up attaches enabled cc2 snapshots for named export and clears copied snapshots on lower LODs. Task 0960 owns validation and serialization. Inspector tools invoke the 0959 controller for supported segments, part edits, protected boxes and shell exclusions.
- Controller lifecycle, persistence, fitting, overlays and test registration belong to their respective rounds.

## Likely files
- src/editor/ac123/inspector.h and inspector.cpp, src/editor/world_kit.cpp
- tests/ac123/test_inspector.cpp

## Acceptance criteria
1. Choose a preset, adjust limits and padding, and reject an invalid avatar capsule before requesting a preview.
2. Edit a pending part by identity including manual geometry, lock, material, inherited or explicit layer and trigger. Preserve unrelated parts and allow cancellation.
3. Distinguish applied, inactive, working and pending states. Suggest repairs for inactive or invalid inputs. Keep the existing single collider guard and basic preview.
4. Navigate controls in draw order by keyboard and activate a control without a mouse.
5. Named export sends the compound once for the base or LOD0 mesh. A stale snapshot must reach preflight and refuse the model write. Turning collider names off skips the attachment.
6. Open collapsible controls on a pending preview, supply supported world foot endpoints and check geometric clearance with the configured avatar. Distinguish blocked, caution and unknown from clear. Allow requiring a segment until Apply or Cancel.
7. Add, delete, split, merge and lock pending parts, protect a local empty box and toggle a complete shell by evaluated face. Identify invalid dimensions, locks and unsafe edits. Never silently apply a refused action.
8. A failed geometry check on an enabled cc2 without a competing single warns that Jolt skips the object and recommends refitting or removal. Keep static legacy fallback guidance separate.
9. An enabled Rigidbody can reach Moving Objects in the single and batch Inspector. Keep preset choice explicit, respect the single Collider guard and preserve basic static controls.
10. Enter independent maximum missed and excess distances in metres for single and batch previews. Keep the exact 0947 defaults on preset changes and untouched keyboard traversal. Reject malformed, non-finite and out-of-range entries outside 0 to 1,000,000 metres. Show current limits and cost guidance. Support loading the saved profile for a refit.
11. The controller must encode both limits and invalidate stale work on changes. Distance settings never bypass protected openings or required routes. Explain how to address a refusal without recommending weaker safety checks.
12. Refusing deletion of the covering box preserves both pending IDs and the selected index. Expect the measured distance to exceed Architecture's 0.02 m missed limit and show the repair advice.
13. After Split Box, select the positive local child as specified by 0955, even when rotation reverses the axis and the selected ID is smaller. The next edit must affect only that child. A failed split retains selection. A merge keeps its new output selected among unrelated parts.

## Tests and checks to run
- Check keyboard focus in both directions, defaults, custom settings, invalid entries, saved profile restoration, preview options and refusal advice. Hub joins 0959 request handling and reruns protected-space and route fixtures.
- Test a stale enabled cc2, single and batch Rigidbody selection and existing static and single Collider controls. Hub verifies 0959 eligibility, Apply and Jolt Play.
- Exercise foldouts, keyboard actions, refusals, selection changes and successful controller operations on a pending preview. Verify unsupported inputs retain saved state.
- Exercise the editor OBJ export path with and without collider names, stale source and LOD generation where decimation is available. Run ac123_export and assets alongside ac123_inspector.
- Hub runs the Inspector tests and editor groups on Windows and Linux, both keymaps, editor stress and full CI.
- Check selection changes, cancelled jobs, stale previews and Undo with the joined controller.

## Risks and edge cases
Avoid rounding doubles on a focus change. Keep invalid text visible and prevent generating from an earlier valid value. Do not infer metre errors from coverage fractions or volumes.
A copied snapshot on LOD1 or later duplicates the owner. A stale enabled compound must never fall through to legacy export.
Route checks assume continuous support and only test pending obstacles. They cannot establish a Play result.
Guard empty previews, invalid dimensions, invalid layers, unsupported hull resizing and changed ownership.

## Documentation to update
- changelog.d/0956-inspector.md and its README entry. Task 0969 covers the guide.

## Outcome
Added Advanced Preview, per-part controls, an explicit saved geometry check and multi-selection preview. Clang 21 syntax checks passed for the three editor units and test file against producer headers. Independent tests cover preset validation, keyboard edits, cancellation and the single-collider guard. Review identified unchanged material commits and duplicate batch counts. Added a no-op Tab check and corrected both paths. Joined runtime, keyboard, stress and platform verification remain with the Hub.

The 0960 follow-up attaches named export snapshots before legacy handling and clears lower LOD copies. Clang 21 syntax checks passed for world_kit.cpp and the independent OBJ regression test. Joined editor export and file checks remain pending.

Route and part foldouts use the 0959 v6 interface in the scrolling Inspector. The independent keyboard test exercises two shells, blocked, caution, clear and unknown checks, a required segment, edit and protection operations, refusals and cancellation. Review found stale clearance markers after endpoint edits. The fix and regression preserve required endpoints and remove the last check markers. Runtime and dock scrolling checks await the joined build.

Joined-review follow-up uses 0959 body_problem for single and batch eligibility. The explicit geometry check explains skipped Jolt objects. Two independent regression tests cover stale records, single Collider priority and enabled, disabled and kinematic Rigidbody controls. Clang 21 syntax checks passed on both editor units and the test file. Runtime checks remain with Hub.

The distance follow-up adds independent double-precision fields, preset reset, explicit loading of saved settings, and metre-based refusal advice. The 0959 controller must compare both values for invalidation and encode them into the snapshot. Independent keyboard and preview tests require that integration. Hub owns native verification and installation.

At 81de3586 the Windows and Linux runs reported the old generic refusal expectation at line 362. The test now checks the metre limit and repair separately from the unchanged IDs and selection. Hub owns the native rerun.

Joined review 33 found that Split Box ignored the appended positive half. The Inspector now selects the appended row only on success. The keyboard fixture checks the next lock and unlock, reversed local X, refusal and a merge with an unrelated part. Native replay remains with Hub.

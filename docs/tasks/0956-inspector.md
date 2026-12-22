# 0956: Inspect Auto Collider previews

- **Status:** in review
- **Authorization:** Owner approved 0932–0970 for 1.2.3 on 2026-12-21, Hub dispatch 0956. Hub authorized the 0960 editor export hooks in world_kit.cpp as a separate follow-up.
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196, ADR 0145
- **Implementation:** project implementer
- **PR:** pending Hub integration

## Goal
Inspect pending collision shapes, adjust an individual part and see what remains applied before committing.

## Scope
- In scope are Inspector controls, validation and recovery guidance. The follow-up attaches enabled cc2 snapshots for named export and clears copied snapshots on lower LODs. Task 0960 owns validation and serialization.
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

## Tests and checks to run
- Exercise the editor OBJ export path with and without collider names, stale source and LOD generation where decimation is available. Run ac123_export and assets alongside ac123_inspector.
- Hub runs the Inspector tests and editor groups on Windows and Linux, both keymaps, editor stress and full CI.
- Check selection changes, cancelled jobs, stale previews and Undo with the joined controller.

## Risks and edge cases
A copied snapshot on LOD1 or later duplicates the owner. A stale enabled compound must never fall through to legacy export.
Guard empty previews, invalid dimensions, invalid layers, unsupported hull resizing and changed ownership.

## Documentation to update
- changelog.d/0956-inspector.md and its README entry. Task 0969 covers the guide.

## Outcome
Added Advanced Preview, per-part controls, an explicit saved geometry check and multi-selection preview. Clang 21 syntax checks passed for the three editor units and test file against producer headers. Independent tests cover preset validation, keyboard edits, cancellation and the single-collider guard. Review identified unchanged material commits and duplicate batch counts. Added a no-op Tab check and corrected both paths. Joined runtime, keyboard, stress and platform verification remain with the Hub.

The 0960 follow-up attaches named export snapshots before legacy handling and clears lower LOD copies. Clang 21 syntax checks passed for world_kit.cpp and the independent OBJ regression test. Joined editor export and file checks remain pending.

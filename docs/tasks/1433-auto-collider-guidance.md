# 1433: Correct the Auto Colliders walkthrough and manual

- **Status:** in review
- **Authorization:** Hub assignment 1433 following the 1429 guide audit under the approved 1.2.6 plan.
- **Requirements:** Q-03 through Q-06
- **Decisions:** ADR 0123 governs fragment routing. No architectural change.
- **Implementation:** project implementer
- **PR:** Hub integration pending

## Goal
Help artists find Auto Colliders on a fresh mesh, choose the right preview or apply action, and understand when a saved compound needs regeneration.

## Scope
Correct the two user documents and test their instructions against the existing controls. Leave editor code, artist126 README and release notes to their owners.

## Likely files
docs/guides/auto-colliders.md, docs/MANUAL.md, tests/artist126/guides, changelog.d/1433-auto-collider-guidance.md

## Acceptance criteria
1. Explain how to open hidden setup outside Play and Edit Mode. Distinguish the immediate single fit from a batch preview, checked apply and cancellation. Remove the obsolete Auto Fit Unassigned instruction.
2. Distinguish Automatic refit preview from saved Collision updates and Manual regeneration. Explain Stair shape choices, Hybrid limits and the Mesh action without directing Mesh users to generate a preview.
3. Keep links, existing examples and manual Learn references valid. Verify labels against src/editor/panels.cpp, world_kit.cpp and ac123/inspector.cpp. Check failure controls on modified text.

## Tests and checks to run
Run focused Python documentation checks, changelog.py check and git diff --check. No editor builds or geometry stress for this documentation-only change. Hub handles joined runtime checks.

## Risks and edge cases
Setup can be hidden on new objects. Preview, direct assignment and committing a batch have different effects. Timing controls depend on saved state.

## Documentation to update
Edit the guide and manual directly. Route the changelog and usability entry through the 1433 fragment. Do not fold.

## Outcome
On e9aee96ed the test engineer passed five focused checks including three modified-text controls. All 15 tests passed with `py -B -m unittest discover -s tests/artist126/guides`. Changelog validation passed all 444 fragments. Source references include editor.cpp:5113-5130 for setup, panels.cpp:2801-2847 for visibility and batch routing, world_kit.cpp:363-373 for immediate application, ac123/inspector.cpp:420-487,516-563 for timing, stairs and batch labels, and ac123/controller.cpp:528-551 for refit scheduling under src/editor. The separate Learn wording at lessons.cpp:676,679 was routed to Hub. Independent review identified the Basic fit exception at src/editor/ac123/controller.cpp:320-321 and src/scene/ac123/save.cpp:196. Both passages now direct Basic users to Preview Colliders. The focused check requires both routes.

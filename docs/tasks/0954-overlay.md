# 0954: Auto Collider viewport

- **Status:** in review
- **Authorization:** Owner approved 1.2.3 dispatch on 2026-12-21, row 0954
- **Requirements:** R-05, Q-04
- **Decisions:** ADR 0009
- **Implementation:** task implementer
- **PR:** Hub integration pending

## Goal
Inspect collision geometry separately and locate fit or route problems on the selected preview.

## Scope
- In scope are six Scene view modes for the current preview and accessible diagnostic labels.
- Diagnostic measurement, controller lifetime, controls and registration belong to their producers.

## Likely files
- src/editor/ac123/overlay.h and overlay.cpp, src/editor/scene_view.cpp
- tests/ac123/test_overlay.cpp

## Acceptance criteria
1. Collision isolates transformed wire geometry for boxes, spheres, capsules and hulls.
2. Coverage, excess, overlap, cost and clearance filter owner-local evidence by mode and revision. Missing evidence reads Unknown.
3. Distinct symbols and words identify Pass, Caution, Blocked and Unknown without colour. Hidden samples stay behind scene depth.
4. Off is inert. Identical redraws reproduce output without modifying depth, picking or requesting more frames. Pilot views stay clean.

## Tests and checks to run
- Overlay and editor groups on Windows and Linux via Hub, full suite on CI. Hub checks real view navigation and idle frames.
- No geometry mutation or stress change.

## Risks and edge cases
Guard invalid dimensions, near-plane clipping, stale samples and narrow panes. Compose after cached scene rendering.

## Documentation to update
- changelog.d/0954-overlay.md

## Outcome
Scene view composition and five native cases are staged for joined testing. Independent test design and static review completed. The interface script matched 0932 v2.2, 0956 mode order and 0959 pending preview access. Whitespace and fragment audits passed. Hub must verify 0959 measurement and route sample delivery, compile and run ac123_overlay and editor, and inspect live pilot and idle behavior.

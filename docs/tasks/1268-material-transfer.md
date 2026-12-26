# 1268: Material transfer

- **Status:** approved for dispatch
- **Authorization:** Owner-approved 1.2.6 plan, Hub wiring round 1268
- **Requirements:** R-04, B-03, Q-07
- **Decisions:** ADR 0164, no new decision
- **Implementation:** Material integration worker
- **PR:** Hub integration

## Goal
Keep each material assigned to the right slot through replacement and give artists control over unsupported effects.

## Scope
Integrate producer tasks 1180–1187 on the sender. Exclude receivers, new codecs and release work.

## Likely files
- src/editor/livelink.{h,cpp}, ll125/ll125_session.{h,cpp}, livelink_window.cpp, panels.cpp, material_assets.cpp, materialwire.h, project_window.cpp (Hub refresh reconciliation)
- src/scene/source2_map.cpp, scene_io.cpp, scene.h and tests/artist126/materialwire

## Acceptance criteria
1. Use the identity provider token for settings and slot reuse. Same-name materials stay separate, conflicts cannot authorize transfer, promotion preserves identity and new variants renew it.
2. Offer Automatic, Ask and closest editable choices. Bind answers to the current source and destinations. Keep legacy peers compatible.
3. Run eligible procedural UV jobs on the existing worker, poll without blocking, reject stale results and avoid sending generated pixels to incapable peers.
4. Preserve normal texture and revision handling, retry missing maps and validate Blockout assignments.

## Tests and checks to run
Focused CPU fixtures, syntax checks against producer overlays and diff checks here. Hub runs joined editor, scene, Live Link groups on Windows and Linux, editor stress, UI and receiver checks.

## Risks and edge cases
Undo, mixed peers, policy changes during encoding, unsupported charts and ambiguous native copies.

## Documentation to update
changelog.d/1268-material-transfer.md

## Outcome
Evidence and joined gates recorded in the Hub return.

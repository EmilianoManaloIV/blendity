# 0960: Auto Collider export preflight

- **Status:** approved
- **Authorization:** Owner approved 0932–0970 on 2026-12-21, Hub dispatch 0960.
- **Requirements:** R-06, R-08
- **Decisions:** ADR 0196 and shared model and wire decisions
- **Implementation:** 0960 task worker
- **PR:** Hub integration pending

## Goal
Identify every omitted compound part before a file export can replace a working asset.

## Scope
- In scope are installed cc2 snapshots, AC2 round-trip checks and named static convex meshes.
- Editor attachment belongs to the world_kit owner. Receiver behavior and legacy fitting are separate.

## Likely files
- src/scene/export.{h,cpp}, src/scene/ac123/export.{h,cpp}, tests/ac123/test_export.cpp

## Acceptance criteria
1. Refuse stale geometry, changed modifiers, unsupported properties or formats, invalid or colliding names and unsupported transforms before writing. Identify all affected owner and part IDs. Leave legacy-only output unchanged.
2. Compare each decoded shape’s transformed bounds and ID with the authored part. Reject discrepancies. Emit one named mesh per accepted part with one owner transform.
3. Check success and rejection with independent fixtures and run affected groups without regressions.

## Tests and checks to run
- Unit filter Auto Collider export, export and editor groups on Windows and Linux, editor stress and full CI through Hub.
- Isolated contract checks here. Independent test and final review per METHOD.

## Risks and edge cases
Tessellation approximates curved surfaces. Mirroring, unsupported shear, duplicate names, modifier modes, lost filter data and partial writes need explicit checks.

## Documentation to update
- changelog.d/0960-export.md

## Outcome
Pending verification and Hub integration.
Clang C++17 syntax checks passed for the writer, preparation module and native tests against the 0932, 0935 and 0952 headers. The independent test engineer found OBJ normalization, reserved-name, missing-face and morph issues. The candidate addresses each. Independent static review found no further blocker for the current producer. Current fits store evaluated geometry with an empty dependency record. The editor adapter refuses nonempty records and cannot distinguish modifier edits that preserve geometry.

Hub must attach the snapshot in add_collider_item, clear copied references for lower LODs and run ac123_export, assets and editor on the integrated revision. Texture baking in the editor precedes export_file and is outside the model file write guarantee. CI and receiver checks remain pending.

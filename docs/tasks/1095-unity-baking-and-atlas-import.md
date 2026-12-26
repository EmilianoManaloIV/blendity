# 1095: Unity baking and atlas import

- **Status:** approved for dispatch
- **Authorization:** owner approved 1.2.5 plan, 1095
- **Requirements:** R-05, R-06, R-11 (lighting, GLB and GI), R-10 (leave camera effects alone), Q-03 through Q-06 (tests, bounded work, reversible copy, cancellation)
- **Decisions:** ADR 0183, 0178, 0123
- **Implementation:** 1095 worker
- **PR:** Hub integration

## Goal
Keep linked HDR lighting on compatible static meshes. Give designers an explicit Unity bake in an isolated scene when native lighting or pipeline constraints conflict.

## Scope
Retain legacy page storage and UV2. Gate direct, direction and shadowmask separately. No new transport, project rendering changes or automatic bakes.

## Likely files
Unity Editor/LiveLinkLightmaps.cs and Editor/NativeBake.cs, tools/ll125/tests/1095.

## Acceptance criteria
1. Preserve linear HDR and UV2 through Built-in and URP reconnect and reopen. Check player assignments independently.
2. Reject unsupported HDRP direct light, unresolved light IDs, unqualified direction and mask with actionable guidance. Preserve native slots and local scale/offset.
3. Estimate work before explicit start. Bake asynchronously only in a new scene copy, expose progress and cancellation, validate output before saving and retain original on failure.

## Tests and checks to run
CPU policy checks, Unity isolated legacy replay and copy bake including cancellation, reopen and player inspection under Hub slot. Joined pipeline matrix and CI via Hub.

## Risks and edge cases
Missing lights, stale geometry, multiple scenes, shared lighting assets, interrupted editor and external bakes. No engine qualification from CPU tests.

## Documentation to update
changelog.d/1095-unity-baking-and-atlas-import.md

## Outcome
The independent test engineer supplied AtlasSmoke1095.cs. Review found a missing UV2 fallback and a retained direct page after a local offset edit. Both fixes have smoke regressions and independent re-review approval. Run check.ps1 with each Unity Editor/Data directory for 32 policy cases and offline API diagnostics. AtlasPlayer1095.cs logs player assets, map and Mixed state separately. Hub return records exact revision and outstanding engine runs. No runtime restoration guarantee.

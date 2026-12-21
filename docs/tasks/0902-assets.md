# 0902: import and export

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-06, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Assets owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile parsing, decoding, mesh conversion and serialization for representative OBJ, FBX, GLB and glTF assets. Include large textures, splats and failed imports. Own import and export adapters.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/scene/import.cpp`
- `src/scene/export.cpp`
- `src/scene/import_splat.cpp`

## Acceptance criteria
1. Compare geometry, units, UVs, PBR maps, animation samples, peak memory and cancellation. Preserve existing format limitations in the report. Verify offline receiver reopen.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0902 cases, then assets and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0902-assets.md` and this task outcome.

## Outcome
Pending implementation and independent verification.

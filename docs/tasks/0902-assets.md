# 0902: import and export

- **Status:** in review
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
- `tests/test_assets.cpp`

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
Source inspection against 7ed6d8e4 found repeated scans of OBJ corner digits, growable FBX mesh arrays despite decoded counts, and an ASCII PLY line table retaining and then erasing all preceding records. The candidate resumes OBJ token scanning at the parsed end, reserves FBX array capacity from ufbx, and counts down preceding nonblank PLY rows without retaining them.

For a mesh with N faces (or baked triangles) and S material slots, glTF previously checked N × S records. Above two slots the candidate groups records once by ordered slot and walks the occupied groups in source order. This trades temporary indices and map storage for fewer scans. UV conversion uses the primitive's private buffers in place. Compare peak memory as well as duration before retaining the change.

Reproduce with the assets filter `0902:` for sparse slots and UV presence on GLB, separate glTF and FBX reopen, signed OBJ corners after a bad index, and ASCII point PLY with metadata and truncation. Only source and diff checks performed here. Hub verification pending for builds, tests, paired 0881 profiling, larger textures, mapped materials, units, animation, baked UVs, Gaussian splats, cancellation and offline receiver reopen. No measured improvement claimed. Existing limitations include static OBJ with separate MTL, FBX Phong materials and flattened object parents on skinned export. No changes to image decoding, jobs, settings, file schemas or receiver APIs.

Hub follow-up. Independent review passed. 38 checks passed per Windows configuration including sparse material slots and paired UV sets. Joined stress and paired measurements remain open.

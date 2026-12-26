# 1075: UV2 preparation and checks

- **Status:** approved for dispatch
- **Authorization:** owner-approved 1.2.5 sender round 1075
- **Requirements:** R-05, R-06, R-11 for render transfer, R-10 camera output unchanged, Q-03 through Q-06
- **Decisions:** ADR 0010, 0183
- **Implementation:** 1075 worker
- **PR:** Hub

## Goal
Prepare lightmap UVs on a detached evaluated triangle stream before baking and binding.

## Scope
Inspect complete secondary coordinates or generate only when absent. Keep stable source references and triangle order. No edits, undo entries, camera changes, serialization, transport or renderer changes.

## Likely files
src/editor/ll125/ll125_charts.{h,cpp}, tests/ll125/test_1075.cpp

## Acceptance criteria
1. Mirrored, scaled, combined and modifier-generated triangles retain owner, vertex and corner references and UV0. Complete valid custom UV2 survives unchanged. Missing UV2 yields deterministic per-corner UV2 and chart IDs.
2. Diagnose malformed or degenerate geometry, bad UVs, positive-area overlap, insufficient inter-chart or page padding and capacity failures. Never return a partial stream. Continuous shared edges within one island are legal.
3. Repeated preparation after a failure recovers without mutating inputs. Preserve legacy and local data by operating only on supplied copies.

## Tests and checks to run
Independent CPU cases for all criteria. Hub joins identity and atlas revisions, registers tests, runs Windows/Linux tests and editor stress, and verifies actual atlas borders, mirrors and receiver persistence.

## Risks and edge cases
Use transformed positions and final winding. Do bounded work off the UI thread. Conservative per-triangle packing can refuse dense meshes. Do not infer missing modifier provenance.

## Documentation to update
changelog.d/1075-uv2-preparation-and-checks.md

## Outcome
Native group ll125_1075 covers detached generation and custom validation. A Python reference sweep (seed 1075, 1,000 pages) found 816 grids with positive usable span and 184 without. Every usable grid preserved float32 margins. Five reference separating-axis cases passed. These arithmetic checks do not run the C++ module. Hub build slot, joined native checks, stress, downstream integration and receiver verification remain pending.

The caller supplies persistent owner keys and evaluated vertex indices, with UINT32_MAX for generated loops. Custom continuity requires exact UV edge matches. Generation fits each triangle independently and can vary texel density. The worker refuses over 100,000 triangles, over 16 million custom sweep comparisons or generated altitudes below one texel.

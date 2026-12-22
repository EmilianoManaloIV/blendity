# 0897: filters and effects

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-05, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Viewport owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile Line Art, Edge Outline, Halftone and Hatching with fixed input frames. Measure CPU preparation and GPU work independently. Share raster changes through the rendering owner.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/render/camera_filter.cpp`

## Acceptance criteria
1. Meet the existing Line Art ratio budget with unchanged comparison work. Compare thin edges, silhouettes, transparency, camera motion and still frames. No automatic quality reduction.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0897 cases, then render and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0897-effects.md` and this task outcome.

## Outcome
The [0872 survey](../perf/0872-studio.md) recorded Line Art at 2.96× Edge Outline
on Windows and 2.11× on Linux. The CPU candidate stops tangent selection at the
first zero bend and skips reciprocal depth when the linear measure already rules
out a step. Neither change stores results between frames. The stress input,
comparison passes, thread count and 2.5× budget with 10% tolerance are unchanged.

The 0897 render fixture checks exact pixels, alpha, depth and IDs through repeated
frames, an eye-distance change and return, a thin object, sky, a crease tie and
two smooth slopes. Independent review and execution are pending. Run render and
editor on both Windows builds and Linux. Compare the unchanged `filters` stress
section on baseline, candidate and joined builds under the [index](../perf/0880-index.md)
controls. Keep absolute times for all four effects alongside the ratio. These
passes have no native GPU PostPass implementation. Record upstream GPU rendering
and readback separately where available. No timing or GPU checks ran here.

Hub follow-up. Independent review passed. All 33 focused full Windows filter checks passed. Joined stress and paired measurements remain open.

# 0894: visibility and redraw

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-05, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Scene scale owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile orbit, drag, culling, draw submission and retained views for 10k and 50k objects. Compare single and split views with the same camera path.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/scene_splats.cpp`
- `src/render/raster.cpp`

## Acceptance criteria
1. Track median and p95 separately. Target at least 10% lower p95 on confirmed slow scenes. Compare selection, changed objects, shadows, occlusion and idle reuse to forced fresh frames.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0894 cases, then render and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0894-visibility.md` and this task outcome.

## Outcome
At base 840457be, Renderer3D::flush tested eight transformed corners per nonempty draw
on the caller thread, then walked the same items in parallel for normal matrices.
The candidate runs both stages in the existing jobs. The join precedes texture
resolution and ordered chunk assembly. No visibility data carries over to a later
frame and no editor cache key changes.

The render case "visibility: large submissions" exercises 50,000 then 10,000
shared cubes with sparse visibility, overlapping surfaces, a missing mesh and
changed camera and transforms. It compares submission and rejection counts,
colour, depth and picking IDs with fresh serial draws of only the known visible
objects. This isolates CPU submission. It does not exercise editor cache hits.

Pending Hub verification with 0881 and independent review. Run the tests above
and the existing render cache cases for selection, undo and shadow invalidation.
For each scene size replay the same camera orbit and object drag in one and two
views, then idle, remove the dragged object and reopen. Compare each view with a
forced redraw including occlusion, shadow and selection changes. Record render
counts and cache hits alongside frame, vertex (includes culling), setup and
raster times. Use the paired controls in the integration index. No build,
runtime result, separate culling timing or speedup is claimed here.

Hub follow-up. Independent review passed. All 30 focused Windows visibility checks passed including fully culled submissions. Joined stress and paired measurements remain open.

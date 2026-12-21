# 0891: brush feedback

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-02, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Sculpt owner with independent verification
- **PR:** pending Hub integration

## Goal
Split brush work, normals, surface updates and redraw on 100k and 500k meshes in sculpt.cpp. Profile CPU and GPU paths separately.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/sculpt.cpp`

## Acceptance criteria
1. Aim for 16.7 ms typical working frames on the reference system. Preserve stroke samples, final positions, symmetry, masks and Undo. Compare slow frames and peak memory.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0891 cases, then sculpt and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0891-sculpt.md` and this task outcome.

## Outcome
The candidate changes the CPU weight filter in Editor::sculpt_weights. Previously every nonempty pass with surviving hits grew separate ID and weight arrays while both gather arrays were live. The filter now writes survivors into the two gather arrays after reading each distance, preserving order. Fully held vertices skip the incident-face normal and alpha lookup. Mask painting still ignores the protection mask. No work crosses a dab boundary. A heavily filtered symmetry instance can retain more unused capacity until the dab ends, so check peak memory with overlapping radial passes too.

The round 891 test compares interleaved full protection with an unmasked Draw control at the same pixel. It checks prefilter count, ordered surviving IDs, bitwise positions and Undo with the mask intact.

### Pending Hub measurements

Repeat the [dense stroke protocol](../perf/0634-dense-sculpt.md) at 100,000 and 500,000 faces on the comparison and joined builds. Keep the same sample stream and compare positions, protected vertices, mask, Undo and displayed output before timing. Include Front Only and radial Draw, with Mask as a control. Use separate CPU and confirmed GPU viewport runs. For attribution sample the stacks inside ms_sculpt, separating sculpt_vertex_normal and face_newell from other brush work and the moved-face update in sculpt_ray_moved. Split Scene surface refresh from raster redraw in ms_scene3d and report GPU timestamp passes and readback separately where supported. These are nested costs. Do not add them to frame totals.

Use the [paired controls](../perf/0880-index.md), reporting first use, median, p95, maximum, peak and retained memory and actual backend. Builds, tests, stress, timings, the 16.7 ms goal and independent verification remain pending. No speedup claimed.

Hub follow-up. Independent review passed. All 19 focused sculpt checks passed with full Windows libraries. Joined stress and paired measurements remain open.

# 0889: Blockout

- **Status:** in review
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** B-06, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Architecture owner with independent verification
- **PR:** pending Hub integration

## Goal
Profile Field edits on 100- and 400-piece interiors. Compare dirty regions and full rebuilds in blockout_field.cpp and blockout_mesh.cpp. Include the narrow wall gap at L-stair seed 442.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0882. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/scene/blockout_field.cpp`
- `src/scene/blockout_mesh.cpp`

## Acceptance criteria
1. Meet the existing interior budgets or record the miss. Target ≤100 ms for the slow 100-room edit. Preserve openings, volume, closure, face labels and clearances. Track the two tiny faces and unresolved region.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0889 cases, then blockout and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0889-blockout.md` and this task outcome.

## Outcome
The [earlier measurements](../PERFORMANCE.md#pass-23-rooms-round-478) missed 100 ms at 0.05 m for interior rooms 100 (193 ms with libraries and 186 ms without). Those are historical results. The [build cache](../../src/scene/blockout.cpp) reuses whole clusters. Each connected interior has one, so a door slide invalidates the whole cluster. No kernel or tolerance change is justified by those timings alone.

Run the [stress section](../../stress/stress_blockout.inc) with --only blockout and BLENDITY_BLOCKOUT_FIELD_EDITS=1 on both revisions with the same harness. Retain the CSV and Markdown. Eight edits alternate between moving the first door 0.3 m and restoring it. Each pair uses identical input, alternating build order every two edits. The table reports upper medians, including grid and face times, plus cluster totals. Quick runs use two edits and omit 400. The rooms variants use 64 and 256 logical pieces. The four-wing control must reuse three clusters per edit. Reject mismatched geometry, labels, closure, volume (0.1% analytical tolerance), opening probes or cluster counts before comparing times.

In a separate run use --only blockout with BLENDITY_BLOCKOUT_PRESET_SWEEP=1, BLENDITY_BLOCKOUT_PRESET=6, BLENDITY_BLOCKOUT_PRESET_SEED=442 and BLENDITY_BLOCKOUT_DEBUG=1. Compare signed plane distances, tiny faces and unresolved counts with [0872](../perf/0872-supplement.md). Keep the overlap warning. Reduced builds report the exact path as skipped.

Full Windows replay in trial889b checked actual cell size and geometry. Four wings reused 24 clusters across eight edits. Each connected interior rebuilt its cluster on every edit. The 100-room variant at cell 0.1 exceeded 100 ms under load. This is a budget warning pending isolated measurements. The separate L stair 442 exact sweep retained 131 faces, volume 38.47679490 m³, two tiny faces, two flagged pairs and one unresolved region. The grid reported 224 unresolved. Preserve the warnings. No production geometry change or measured gain.

Hub follow-up. Independent review passed. Full Windows verified cluster reuse and reproduced the two tiny faces and unresolved exact region at L stair 442. Joined stress and paired measurements remain open.

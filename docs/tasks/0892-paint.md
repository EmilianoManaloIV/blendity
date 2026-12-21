# 0892: stroke latency

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-04, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Paint and sketch owner with independent verification
- **PR:** pending Hub integration

## Goal
Measure first visible dab and final committed texture separately. Cover paint.cpp, paint_layer.cpp, vertex and weight painting and sketch tools. Investigate stale previews and oversized uploads.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0882. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/editor/paint.cpp`
- `src/texture/paint_layer.cpp`
- `src/editor/sketch_tool.cpp`

## Acceptance criteria
1. Compare fast strokes, layered alpha, masks, pen input and large canvases. Preserve every dab, final color and weights, cancellation, Undo, export and reopen. Never count a stale preview as completion.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0892 cases, then sketch,editor and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0892-paint.md` and this task outcome.

## Outcome
Pending implementation and independent verification.

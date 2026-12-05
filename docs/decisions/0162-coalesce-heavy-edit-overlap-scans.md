# 0162: Coalesce automatic heavy overlap scans after repeated edits

- **Status:** accepted
- **Date:** 2026-12-03
- **Requirements:** R-05, Q-01

## Context

ADR 0040 keeps overlap feedback exact, reuses known answers and handles heavy checks off the editor thread. With two CPU cores, an older check still competes with the renderer while a new geometry version is displayed. After task 0668 reduced 5,000-face extrusion to about 8 ms, an earlier worker overlapped the next redraw in all six immediate-repeat trials. Repeat-redraw medians were 52.2 and 41.3 ms in the two executable orders. With the overlay still enabled and the prior worker drained, the medians were 29.9 and 29.8 ms. Foreground overlap refresh was at most 0.28 ms during those immediate redraws, and no rings or lines were drawn.

The 1,000-face fixture spent 12.7–13.6 ms checking in the foreground and 6.1–6.4 ms drawing the overlay. That path needs its own attribution and remains outside this decision.

## Decision

On editor processes with at most two available CPU cores, allow one short quiet interval before starting an automatic full check that already qualifies for a worker after a topology change to the actively edited mesh. Try 45 ms after the latest changed geometry, capped at one existing 50 ms pending-check polling interval after that edit, subject to normal dispatch scheduling. Use the editor's existing wakeup mechanism. During the interval, retain only the latest request identity. Validate the current object and geometry before capturing a worker snapshot and launching a scan. Discard deferred requests when their edit context closes or changes.

Keep the existing cached and local paths available immediately. Explicit count, select and merge commands still finish with exact pairs for the current geometry before returning. Preserve the present immediate check for freshly entered Edit Mode. An automatic request that has been deferred displays the same pending state as an active worker. Display pairs only after they match current geometry. Existing worker completion and stale-key validation remain in force.

The owner approved this decision in the Blendity Hub on 2026-12-03.

## Consequences

A fast edit, undo and repeat can skip full scans for intermediate mesh states. A single settled heavy edit may wait up to one polling interval before the work begins. Measure time to current feedback from the last action and the completion frame alongside repeat-redraw p95 and p99. Retain the change only if it reduces paired redraw tails without transferring a comparable stall to completion, and the exact pair, undo and scene switch tests pass.

Lowering the worker's priority depends on platform scheduling and still spends CPU on intermediate states. Cooperative cancellation would change the overlap-operation pipeline. Test the bounded scheduling policy first.

Sources: [ADR 0040](0040-overlap-check-reused-local-background.md) · [Task 0669](../tasks/0669-overlap-edit-tail.md) · [Overlap refresh and worker](../../src/editor/zfight.cpp)

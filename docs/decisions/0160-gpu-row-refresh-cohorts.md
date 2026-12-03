# 0160: Refresh opaque instance rows in cohorts and transparent rows together

- **Status:** accepted
- **Date:** 2026-12-03
- **Requirements:** R-13, Q-07
- **Updates:** ADR 0125, GPU instance rows

## Context

The GPU row cache can copy a stable instance row across views while its dependencies and card IDs hold. A whole refresh every 64 calls reconstructs each row and keeps its textures and corner resources live. On SideRail the refresh reconstructed all 360 rows on one movement, including a full sort and pack of see-through corners.

Spreading every row independently reduced the number built on one call and caused more see-through sorts. Moving all transparent rows into one common cohort restored the ordinary see-through cost in the scratch comparison.

## Decision

Keep a last valid row-gather call per GPU slot. While row copying is eligible, publish a fresh row for each cohort whose deadline was crossed since the previous valid gather. Opaque rows use their existing row order to select a cohort. Transparent rows share one phase so their periodic see-through jobs remain together. On a gap of at least 64 global calls, gather every row. A call that invalidates row copying uses the existing whole gather.

Use existing row reconstruction to keep every material and baked resource live. Keep the independent full gather and result comparison in verify mode. Continue sorting and packing new see-through work when inputs or the row layout change.

## Consequences

A consistently drawn mostly opaque view can refresh its stable rows over several moves. Transparent content retains a periodic group of jobs. A changed or newly visible row still rebuilds immediately. Interleaved slots require accounting for all crossed phases. The production test checks resources through expiry and pauses, exact output, and full frame cadence during IK/FK movement.

Sources: ADR 0125, `src/editor/gpu_views.cpp`, and [task 0662](../tasks/0662-stagger-gpu-row-refresh.md).

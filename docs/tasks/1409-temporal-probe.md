# 1409: Isolate temporal shader consumption in a disposable Mansion pilot

- **Status:** approved by Hub, 5195e8156, #555
- **Requirements:** R-05, R-10, R-11
- **Decisions:** ADR 0216
- **Implementation:** 1132
- **PR:** #555 via Hub

## Goal
Determine whether the frozen job time and Unity capture global actually drive shader outputs. A clock receipt alone cannot establish consumption.

## Scope and likely files
Dedicated tools/ll125/visual/temporal probe sources, staging, replay, tests, usage and changelog. Emit narrowly anchored instrumentation only for an isolated diagnostic build and fresh pilot package. No edits to production renderer, bridge, main pilot, metrics or other workers' observations. No builds or native, editor or GPU launches here.

## Acceptance criteria
1. Shade separate swatches in the actual CPU Path trace and Unity float pass at both frozen shots. Use the captured clock, a clock-only counterfactual and restored clock on an unchanged input. Preserve main image bytes and state. Fail closed on missing hit, unsupported shader, wrong time, stale output, failed restoration or readback.
2. Bind raw observations to each capture ID and clock, expected renderer, joined run and build using the unmodified 1397 replay. Verify fixed sample order, float values, negative discrimination and cross-renderer agreement at both ticks. Keep a separate blocked report. Reject old diagnostics, malformed, missing, copied, aborted or contradictory controls. Never infer main-scene animation, image quality or review.
3. Give Hub an exact disposable workflow, expected outputs, CPU tests and native follow-up. Preserve approved pilot guards. Coordinate 1410 and 1411 via samples.

## Checks and risks
Independent CPU tests then review. Offline archive negatives and source staging only. Native compilation, paired GPU runs, repeat, interrupted run and reconnect remain with Hub. No stress changes. Only a fresh measured pair can demonstrate consumption.

## Outcome
- In review. Implemented a disposable Path surface shader and Unity float strip, clean-revision staging and separate 1397-bound replay. No production renderer or package edits. The diagnostic verifies its own swatches only. Main scene, camera and transaction evidence remain independent.
- All 11 temporal CPU tests passed including seven independent tests covering per-lane and nonfinite corruption, changed clocks with stale pixels, identity, ordering and restoration. Eight existing pilot tests passed. All 225 fragments validated.
- Independent reviewer approved after moving the Path hook past the rendering flag reset and guarding clean overlay generation before and after writing. CPU checks cannot establish actual renderer consumption. Follow the timing README for the Hub build, fresh paired control, repeat, interruption, reconnect and independent hash checks.

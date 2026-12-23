# 1010: Performance baseline

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Record current empty, no-group and active-scene costs on the same machine. Separate loading, physics, renderer, sync bytes and memory.

## Scope

Own Performance baseline within Data and runtime. Start inputs from none. Additional acceptance inputs from none. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- tools/vg124/baseline.py
- tests/benchmarks/vg124/
- tests/vg124/test_1010.cpp
- docs/tasks/1010-performance-baseline.md
- changelog.d/1010-performance-baseline.md

## Acceptance criteria

1. Keep compiler flags, runtime, fixed steps, hardware, warmups, repetition counts, medians and p95. No timing under competing workloads.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Data and runtime acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Approved measurement protocol

Run the same Windows console probe against both production object sets. Pin the two
1006 Auto fixtures by SHA-256. Compare an empty serialized scene, static case 1,
case 1 with 48 probes and case 2 with 96 probes. Check all 1006 contact endpoints
after 24 warmup and 96 measured Play updates at 60 Hz. Split scene load, start,
mean update, CPU raster, initial Live Link bytes and peak/end working set.
Use fresh processes, alternating pair order, five warmup pairs and 30 retained
pairs per scene. Preserve raw rows, environment, hashes, median and nearest-rank
p95. Reject missing/changed inputs and malformed or failed runs. Test orchestration
with synthetic rows without timing. Hub owns native runs and joined sign-off.

## Hub reproduction

Overlay only the benchmark sources into each isolated revision so the relative
headers match its release objects. Compile probe.cpp with the same compiler,
definitions and release flags. Link each console main with that revision's
production objects, release libraries and a 12 MB stack. Keep probes in DLL-free
directories and use a common runtime. Record the actual flags and hardware.
Run only during the reserved quiet slot with a fresh scratch output directory.

```text
py -3 -B tools/vg124/baseline.py --base BASE_EXE --candidate JOINED_EXE --base-rev BASE_SHA --candidate-rev JOINED_SHA --runtime DLL_DIR --fixtures GALLERY_DIR --compiler COMPILER --flags FLAGS --hardware HARDWARE --quiet-slot SLOT --out NEW_DIR
```

Feed baseline.json to round 1056. The Play update includes scene logic and
physics. CPU drawing measures the second deferred draw at 320 by 180 after
mesh preparation. Sync counts loopback wire bytes including attachments for a
legacy client. Peak and final working sets cover the process with the scene
still loaded at the end. They do not establish a leak. A rejected probe or
missing native check blocks performance conclusions.

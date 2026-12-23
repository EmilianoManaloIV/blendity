# 1056: Performance and stability comparison

- **Status:** in review
- **Authorization:** Owner approved all 52 rounds for Blendity 1.2.4 on 2026-12-22. Approved for dispatch under the Volume Groups and Gameplay Integration plan.
- **Requirements:** R-01, R-07, Q-01, Q-03, Q-04, Q-05
- **Decisions:** ADRs 0196, 0202–0204 and proposed 0208–0210 as applicable
- **Implementation:** assigned task owner, hub integration
- **PR:** pending

## Goal

Measure no-group overhead, occupancy, activation bursts, index update, generation, Play, reload, transport and per-engine cost separately on matched inputs.

## Scope

Own Performance and stability comparison within Quality and delivery. Start inputs from 1010. Additional acceptance inputs from 1051, 1053. Keep other tasks' interfaces and saved 1.2.3 data compatible. Shared hooks outside this row belong to their registered owners.

## Likely files

- tools/vg124/compare.py
- docs/perf/1056-volume-groups.md
- tests/vg124/test_1056.cpp
- docs/tasks/1056-performance-and-stability-comparison.md
- changelog.d/1056-performance-and-stability-comparison.md

## Acceptance criteria

1. Report paired medians, p95, memory, queue lengths, bytes and outliers. Investigate repeatable regressions and rerun after fixes. No performance claim from a failed correctness test.
2. Verify applicable old-scene behavior and invalid or missing input without corrupting data.
3. Recheck against joined inputs before sign-off. Record unavailable checks separately.

## Tests and checks to run

Use focused tests for the criteria above and the relevant native, editor or bridge tests. Coordinate shared checks through the hub. Retain reproducible evidence, inputs and actual outcomes. Quality and delivery acceptance includes the applicable scenarios from the approved matrix.

## Risks and edge cases

Handle stale or missing references, empty and disabled inputs, cancellation, duplicate IDs, partial loading and dependency-free builds where applicable. No silent destructive conversion or unsupported behavior.

## Documentation to update

Keep this spec and its changelog fragment current. Hand off integration and user-guide notes to the hub.

## Measurement design and focused tests

Recompute nearest-rank tails and paired changes by run from 1010 schema 1. Flag
p95 increases over 10%, including growth from zero. Keep group-only candidate
costs separate from historical comparisons. Test missing, duplicate, nonfinite,
mismatched and zero samples, shuffled pairs, outliers and failed correctness.
Exercise analytic indexing, regeneration, event bursts, steady occupancy, Play
sampling, reload and vg1 encode/decode with deterministic boxes. Ordinary
native tests never activate timers. Hub collects exclusive Windows samples and
reviews 1051 stress and 1053 full/lean parity before interpreting results.

## Review and joined prerequisites

Independent test-engineer checked paired statistics and rejection paths.
Independent code review confirmed the receiver byte-count and incomplete
baseline fixes and the idle sender invalidation workload. See
[collection and evidence requirements](../perf/1056-volume-groups.md).
Joined execution, measured comparisons and investigation remain with the Hub.

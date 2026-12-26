# 1250: Load and latency

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 095 belongs to perf.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0056 separates fixture checks and timed measurements. ADR 0123 governs the doc fragment.
- **Implementation:** perf worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Benchmark all profiles with four receivers, large transfers, interrupted edits and slow consumers. Report visible latency, final accuracy and resource use.

## Scope

Plan 095 covers load and latency. Coordinate with 007 Measurements, 021 Adaptive profiles, 023 Final updates, 024 Texture previews, 049 Unity scene bridge, 051 Unreal scene bridge, 053 Godot scene bridge, 055 Blender scene bridge, 089 Test infrastructure. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/perf`, `tests/artist126/perf`, `stress/artist126/perf`, `tools/artist126/perf_checks`. Use only the relevant subset.

## Acceptance criteria

1. Benchmark all profiles with four receivers, large transfers, interrupted edits and slow consumers. Report visible latency, final accuracy and resource use.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1250-load-and-latency.md with the relevant guide changes under ADR 0123.

## Outcome

The [capture guide](../../tools/artist126/perf/README.md) defines the run manifest, capture
procedure and report. The deterministic plan contains 1,040 benchmark cells. The analyzer
matches like workloads across profiles and reports missing cells. Synthetic tests cover all
cells, stage and revision validation, interruption, slow application, shared input and read-only CLI.

Sixteen offline tests passed with `py -3 -B -m unittest discover -s tests/artist126/perf`.
Joined native captures, platform build checks, and real timing and fidelity evidence await Hub
coordination. The independent acceptance suite exercised all 1,040 fixture cells through the
CLI, uint64 bounds, preview timing around release, slow preview application, and reconnect freshness.
Review follow-ups pin release inside the upload window and require distinct hardware tiers and
stable per-receiver packages across matched live cells.
Independent code-reviewer approved the corrected offline analyzer and reran all 16 tests and the fragment check. The Hub handoff identifies the exact commit.

## Approved implementation checks

Implement the standalone offline Python stdlib benchmark analyzer and reproducible workload plan per samples/perf.md, samples/baseline.md and matrix.md lines 15, 49–59. CLI and capture instructions in tools/artist126/perf/README.md. Exercise via python -B -m unittest discover -s tests/artist126/perf. Generate full matrix plan, compare like workloads across profiles and report missing cells. Cover solo and simultaneous receivers, slow consumption and interrupted editing during large uploads. Verify shared edits across simultaneous destinations, ordered evidence, independent exact final revisions and resource fields. Report per-destination median, nearest-rank p95, worst and misses, measuring final complex latency from release. Distinguish fixture, partial and live evidence. Inputs read only. Reject malformed, missing and stale data. Joined runs reserved to Hub.

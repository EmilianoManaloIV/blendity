# 1365: Validate frozen Mansion capture transactions

- **Status:** in review
- **Authorization:** Hub assignment under the owner-approved 1.2.5 release plan
- **Requirements:** R-05, R-10, R-11
- **Decisions:** ADR 0216 and ADR 0055
- **Implementation:** sync1365 worker from 214db0f36
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Give the diagnostic sender, Unity receiver and proof collector a shared, testable definition of a complete frozen pair. Separate saves with matching numbers cannot establish synchronization.

## Scope
Offline v1 evidence schema, lifecycle and CPU validation only. Runtime synchronization, observation, hashing original artifacts, live testing and comparison belong to adjacent lanes. Preserve existing look checks and public transport.

## Likely files
tools/ll125/visual/transaction/ for Python and C++17 validation, contract documentation and shared regression vectors.

## Acceptance criteria
1. Accept complete mono Mansion 0 then 66 records from one session with fresh capture IDs, changed scene revision, stable camera, advancing applied sequence and exact rational clock.
2. Require prepare, ready, capture, both observed saves, completion and acknowledgement. Reject aborts, missing or mismatched bindings, malformed values, drift and stale clocks.
3. Require centered one-sample Path with seed 1 and URP raster with null seed, EV0 and explicit Standard-sRGB. Never infer controls from old records.
4. Exercise the same positive and negative vectors in Python and native code. A pass establishes structural consistency only.

## Tests and checks to run
Focused CPU vectors, independent testing then review, fragment and diff checks. Hub owns joined Windows and Linux editor checks, CI and live acceptance. No geometry or timing changes to stress.

## Risks and edge cases
JSON coercion, duplicate names, integer precision, abort after save and mixing phases across sessions. Static files cannot prove runtime order or readiness.

## Documentation to update
Local contract and changelog.d/1365-transaction.md. Diagnostic tooling only, no user-facing change.

## Outcome
Six focused CPU tests passed with clang++ and Python. The C++17 and Python APIs validate the same phase files. The paired policy preserves URP's null seed. Look v1 equality remains unchanged. All four legacy 1132 v20cd decoded directories failed validation without prepare.json. Hub must verify joined runtime order, applied state, original hashes, calibration, abort recovery and repeats before considering comparison.

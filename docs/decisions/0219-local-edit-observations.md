# 0219: Local edit observations for Live Link measurements

- **Status:** scoped to the approved 1.2.6 measurements plan (1162)
- **Date:** 2026-12-25
- **Requirements:** R-06, Q-03, Q-04, Q-06
- **Builds on:** ADR 0056 and ADR 0212

## Context

The historical tools/ll125/metrics/capture.py Capture.mark records input and visible
times on one driver. Independent producers need to distinguish send, apply and
first correct presentation. A reconnect or proxy can otherwise credit an old
frame to a new edit.

## Decision

Keep observations in separate local JSONL streams. The driver shares an opaque
trial number, connection epoch, destination, edit number and numeric alias for
the stable project, branch, scene, object and component tuple. Keep this map out
of logs. Match revision numbers to the negotiated identity independently of
filenames and display names. Record only allowlisted fields. Consume one host's
shared monotonic nanosecond clock. Retain the first correct preview and exact
final separately. Reject missing evidence. The driver checks frame correctness
and assigns a fresh epoch on reconnect.

## Consequences

This adds no negotiated message or dependency and leaves historical runs readable
with their original tools. Independent hosts require a separate calibrated design.
A valid series proves event consistency only. Receiver-side capture and an
independent comparison remain necessary to claim visual accuracy. Leave resource
and hardware stratification to the performance report.

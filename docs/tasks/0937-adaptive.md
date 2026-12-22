# 0937: Adaptive fit

- **Status:** approved
- **Authorization:** Owner approved 0932 through 0970 on 2026-12-21, Hub dispatch 0937.
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196
- **Implementation:** 0937 geometry worker
- **PR:** Hub integration pending

## Goal
Preserve narrow architectural gaps even on detailed meshes and expose uncertainty near curved or thin geometry.

## Scope
- In: detached box candidates from validated closed planar polygon meshes in local metres.
- Out: topology certification, matching, void validation, simplification, editor and registration.

## Likely files
- src/scene/ac123/adaptive.h and adaptive.cpp
- tests/ac123/test_adaptive.cpp

## Acceptance criteria
1. Retain exact axis cuts beyond the legacy grid threshold, including a gap between sample centres.
2. Subdivide only possible boundary cells to the requested scale. Report sampled uncertainty and insufficient resolution where a thin feature could escape centre tests.
3. Bound subdivision storage, work and part count. Fail atomically on exhaustion or cancellation.
4. Produce deterministic candidates and apply padding once.

## Tests and checks to run
- Unit filter Adaptive fit, affected groups and editor on Windows and Linux, full suite on CI via Hub.
- Stress curved and editor via Hub. Compare problem and overlap counts.

## Risks and edge cases
Conservative face bounds can cost extra work. Centre parity requires closed shells. Keep sampled coverage unknown until independent diagnostics.

## Documentation to update
- changelog.d/0937-adaptive.md

## Outcome
Independent test engineering supplied eight native cases. A Python parity probe
agreed with 0933 solid-angle classification at 51 door and thin-wall centres.
Review identified unnecessary subdivision around a diagonal quad. Plane
rejection now covers polygon fans. A Python model of the 125 mm deep prism
retained 250 mm interior cells. See the Hub return for final review and SHA.
Native tests, stress, joined builds and CI remain pending with the Hub.

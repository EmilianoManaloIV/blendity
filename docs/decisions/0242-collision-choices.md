# 0242: Per-object stair fitting and collision timing

- **Status:** accepted through the approved 1.2.6 plan, rounds 078 and 079
- **Date:** 2026-12-25
- **Requirements:** R-01, R-03, Q-03 through Q-06

## Context

A staircase can serve both players and props. Simplified geometry may arrive during editing. An object can also lose its collider while an earlier fit is still running.

## Decision

Keep stair choice on the optional compound component. Store Automatic, Ramp, Individual Steps, Hybrid and Mesh in that order from zero. Explicit Mesh uses the existing static mesh switch and retains the prior compound for recovery. Keep collision timing on the collider component it controls. Adaptive, Continuous and Manual start at zero in that order. Missing fields select Automatic and Adaptive. Read these choices with the existing component reflection mechanism. Leave the cc2 geometry and Live Link wire unchanged.

Use the validated fit pipeline and its distance, opening and route constraints. A receiver without separate player and prop filtering gets a visible shared-shape fallback. Preserve the explicit component and preview boundaries of ADR 0204. Only evaluated source geometry can feed a fit. Reject obsolete work and retire disabled or absent collision before scheduling replacements.

## Consequences

An old project needs no conversion. Generated shapes still pass through the existing preview, Apply and Undo boundary. An unsupported conversion can leave the previous component unchanged. Timing state belongs to one owner generation and must be discarded on document changes. Receiver behavior requires separate joined verification.

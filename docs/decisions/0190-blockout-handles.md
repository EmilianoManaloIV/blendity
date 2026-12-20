# 0190: Piece-local secondary dimensions

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-02, R-07, R-08

## Context
ADR 0179 exposed independent L flights. Other pieces still required Inspector trips to resize individual parts.

## Decision
Reuse the drag snapshot, named handles and reflected piece fields. Both stair types store the upper run and turn side. On U stairs the extra landing extends past the return flight along local Z. Keep the default return aligned with the foot. Dimension handles change one field at a time, except for separating linked runs and enforcing nested radii.

## Consequences
No new scene schema or separate undo path. A referenced mesh remains controlled by its source and placement. The Inspector retains discrete counts, toggles and angles.

# 0179: Architectural Blockout tools

- **Status:** accepted
- **Date:** 2026-12-19
- **Requirements:** R-02, R-07, R-08

## Context
Give L stairs separate run, width, rise and landing controls with visible Scene handles. Add at least two new adjustable architectural presets such as a portico and a pergola.

## Decision
Use the existing preset expansion and handle transaction. Append preset IDs. Store explicit dimensions with backwards-compatible defaults.

## Consequences
Parameter changes may invalidate cached geometry. Cache signatures include new dimensions and generated parts keep stable owners.

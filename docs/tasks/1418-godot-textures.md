# 1418: Diagnose Godot room shutdown texture reports

- **Status:** in review
- **Authorization:** Hub assignment under approved 1.2.6 plan 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Existing Live Link and ADR 0123
- **Implementation:** textures1418 with independent test and review
- **PR:** Hub integration pending

## Goal

Separate native room data acceptance from GLES3 shutdown diagnostics. Identify any demonstrated ownership defect before changing release behavior.

## Scope

Compare P5b, related single-editor runs and the 3559 four-editor pilot against engine and receiver source. Add an offline log check and a discriminating future trial if ownership is unresolved. Exclude editor launches, builds and speculative cleanup.

## Likely files

- tools/artist126/hub/textures1418/check.py and README.md
- tests/artist126/textures1418/test_shutdown.py

## Acceptance criteria

1. Report lifecycle, GL IDs, per-entry and total reported bytes for each retained log. Identify the repeated pair independently of absolute ID and order.
2. Flag leaks even when data checks passed. Never treat missing, wrong engine, wrong renderer or malformed evidence as clear. No inference of process completion or ownership from a quiet log.
3. Compare engine allocations, receiver lifetime and controls. Specify a bounded native experiment and attribution criteria if necessary.

## Tests and checks to run

Run CPU unittest discovery, read-only retained log comparisons, staged diff and changelog checks.

## Risks and edge cases

Release logs lack allocation labels. IDs are local to each process. Equal byte counts can have different sources.

## Documentation to update

changelog.d/1418-godot-textures.md and the diagnostic README.

## Outcome

The scanner found the same adjacent 349,524-byte pair in P5b live and 3559 fresh import. Seven comparison logs were quiet. The engine allocates a matching pair for a sky, but the records lack ownership labels. No speculative teardown changes. See tools/artist126/hub/textures1418/README.md for lifecycle evidence and the proposed native controls.

# 1443: Isolate Godot shutdown sky allocations

- **Status:** in review
- **Authorization:** Hub assignment under 1.2.6 plan 097, 27 December 2026 isolated Godot grant
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Existing Live Link and ADR 0123
- **Implementation:** sky1443 with independent testing and review
- **PR:** Hub integration pending

## Goal

Separate editor preview, scene sky and live receiver contributions to recurring paired GLES3 shutdown diagnostics.

## Scope

Use only disposable isolated Godot 4.7.2 Compatibility editors. Compare blank, native procedural sky, saved fixture and production LinkClient with a minimal local world sender. No engine changes, builds, product fixes or publication.

## Likely files

- tools/artist126/hub/sky1443/observer.gd, trial.py and README.md
- tests/artist126/sky1443/test_trial.py
- Machine supervisor and retained evidence outside the checkout in D:/blab/n1443

## Acceptance criteria

1. Randomize three blocks. Compare scene sizes 256 and 128, no sky, one and two links, save and scene teardown. Require native PID, version, scene, rendered frame, resource identity and receiver evidence.
2. Preserve all logs, distinguish missing observations from quiet logs and count each adjacent pair including mixed sizes. Never infer exact ownership from a byte count alone.
3. Gate hidden launches by the dated Hub reservation, both predecessor releases, locks and two idle observations. Bound the process tree and publish release only after idle twice even on skip.

## Tests and checks to run

CPU controls for plan, evidence validation, shutdown counts and supervisor gates. Independent review before commit. Native stage only within 17:35–18:25 PST December 27 under Hub conditions.

## Risks and edge cases

Leaks are intermittent. Preview skies and old snapshots can coexist. No attribution from absence alone. An interrupted run is incomplete.

## Documentation to update

Diagnostic README and changelog.d/1443-godot-sky.md.

## Outcome

Eleven CPU controls pass after rejecting stale identities, invalid frame and weak-reference records, and foreign receiver hellos. Native findings remain pending the separate Hub slot.

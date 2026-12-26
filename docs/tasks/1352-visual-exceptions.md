# 1352: Restrict visual qualification exceptions

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved 1.2.5, audit20cd gap 1
- **Requirements:** R-05, Q-03, Q-05, tasks 1132 and 1141
- **Decisions:** ADR 0123 and 0134, no new decision
- **Implementation:** planning task for cross-producer release policy
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub

## Goal
Block qualification when supported gallery jobs are missing, even with signed generic waivers.

## Scope
- In: offline visual eligibility, independent hardware review and migration guidance.
- Out: raw 1130 (1353), bake changes, native runs and deployment.

## Likely files
- tools/ll125/qualification/qualify.py, test_qualify.py and README.md

## Acceptance criteria
1. The signed all-absent CLI fixture exits 1. Even one waived standard profile blocks. Only Unreal Path tracing is hardware-optional per the Hub plan's hardware path and existing Mansion case.
2. A fully absent optional cell requires a distinct digest-checked JSON review matching revision, key, reason, warning, fallback and approved_by. Require decision "hardware-unavailable", hardware, missing capability and a separate probe log pinned by report and sha256 in probe. The approver must be the independent 1132 reviewer and distinct from the preparer. Generic, stale or mismatched decisions block.
3. Count valid exceptions separately. Preserve complete passes, raw replay, partial job refusal, bake exceptions, package recovery and duplicate-key rejection. Preserve candidate fields and document review migration.

## Tests and checks to run
- Unit: py -3 -B -m unittest discover -v -s tools/ll125/qualification
- Stress: none for offline Python policy. Joined checks and CI with Hub.

## Risks and edge cases
Human reviewers still verify identities, hardware facts and actual fallback behavior. No inferred eligibility from missing files.

## Documentation to update
- changelog.d/1352-visual-exceptions.md and qualification README.

## Outcome
Independent test-engineer scratch probes with test_qualify.Qualification found package reuse as a probe. Fixed and retested on qualify.py blob cea4a47a0. A signed all-absent CLI bundle exited 1. Ten valid exceptions preserved 100 visual passes. Thirteen malformed cases, changed log, partial VR job and preparer approval blocked. Synthetic passes use replay doubles. Initial code review found a copied eye receipt could stand in for the probe. On corrected blob 82650d561 independent signed probes rejected a copied reference, copied manifest and raw/device.log while a separate log allowed 109 passes and one exception. Independent code-reviewer approved 82650d561 after recheck. Final qualification discovery above passed 32 tests. All 196 fragments passed py -3 -B tools/dev/changelog.py check. Hub to integrate 1353, rerun joined checks and verify actual hardware evidence and CI before promotion.

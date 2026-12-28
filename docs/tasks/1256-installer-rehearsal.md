# 1256: Installer rehearsal

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 101 belongs to installer.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** [ADR 0033](../decisions/0033-updates-and-library-fallback.md) and [ADR 0123](../decisions/0123-changelog-fragments.md).
- **Implementation:** installer worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Upgrade a disposable prior installation. Check shortcuts, startup, bundled links, offline reopening and rollback after complete and interrupted installation.

## Scope

Plan 101 covers installer rehearsal. Coordinate with 099 Documentation, 100 Clean builds. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`tools/artist126/installer`, `tests/artist126/installer`, `stress/artist126/installer`, `tools/artist126/installer_checks`. Use only the relevant subset.

## Acceptance criteria

### 101 / 1256 Windows installer rehearsal v1

`py -3 -B tools/artist126/installer/rehearse.py PRIOR CANDIDATE`

Inputs are disposable extracted Windows full install trees for 1.2.5 and 1.2.6 (Blendity.exe, docs/MANUAL.md, bridges and packaged runtime), never live installations. Scratch copy upgrade and rollback checks only. Missing files or mismatches exit nonzero. Fixture success cannot approve release. Hub 103 must separately record real installer VM shortcuts, launch, offline reopen and recovery on both paths against 100 package digest with 099 guide.
- Use Python standard library only. Validate actual Windows package layout including the manual, manifests and receiver entry code for all four bridge payloads. Check the respective 1.2.5 and 1.2.6 bridge descriptor versions. Fail safely for missing resources or linked inputs.
- Upgrade a private copy and separately interrupt mid-copy. Check candidate bytes, preserve a synthetic project and restore the entire prior tree byte for byte, including removal of candidate-only files. Leave inputs untouched.
- Document real disposable VM procedure and required observations for both recovery cases alongside the CLI. Distinguish file checks from unexecuted runtime checks.
- Exercise positive, negative, re-entry and preservation cases in tests/artist126/installer via Python unittest discovery.

1. Upgrade a disposable prior installation. Check shortcuts, startup, bundled links, offline reopening and rollback after complete and interrupted installation.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Run `py -3 -B -m unittest discover -s tests/artist126/installer` and `py -3 -B tools/dev/changelog.py check`. Use the [Windows VM runbook](../../tools/artist126/installer/README.md) with the round 99 guide and round 100 package hashes. The Hub schedules application and platform verification.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1256-installer-rehearsal.md with the relevant guide changes under ADR 0123.

## Outcome

The scratch CLI and VM runbook are implemented. All 12 independent Windows fixture tests passed after adding checks for five missing receiver files. Seven existing payload comparator tests passed. See the Hub handoff for independent review. Actual installed-path evidence remains pending the frozen packages and disposable VM.

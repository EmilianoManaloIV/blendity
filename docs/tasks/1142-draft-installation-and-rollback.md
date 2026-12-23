# 1142: Draft, installation and rollback

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 pass, Hub dispatch 1142
- **Requirements:** R-01, R-06, R-07 (launch, reopen and bridge access), Q-03 through Q-06 (regression checks, responsiveness, recovery and cancellation)
- **Decisions:** ADR 0033, 0123, 0134, 0155
- **Implementation:** assigned delivery worker
- **PR:** Hub draft pending

## Goal
Verify both Windows installation choices and establish that a rehearsal can restore the previous setup before promotion.

## Scope
- In: 1.2.5 version, installer inputs, read-only payload and restoration checks, Hub runbook.
- Out: changing external projects, installing on this machine, publishing, tagging or merging.

## Likely files
VERSION, packaging/windows/blendity.iss and tools/ll125/delivery/.

## Acceptance criteria
1. Compare full and lite files against clean build inputs, including all four bridge identities and versions and the Unreal replay. Reject stale, missing or changed files.
2. Compare a restored copy with the original 1.2.4 inventory including generated files, retained setup and shortcut. Detect interrupted upgrades and preserve unknown files.
3. Hub verifies Start Menu target, full and fallback launches, saved preferences, old project reopen and simultaneous four-way smoke on isolated copies. Repeat after restoration and after any authorized deployment.

## Tests and checks to run
Run Python fixture checks for both choices, mismatch and restoration, then fragment validation. Hub owns clean builds, joined suite, stress and CI, real upgrade, cancellation and rollback.

## Risks and edge cases
A matching file tree cannot prove executable provenance, launch or renderer behavior. Preserve overrides and the previous setup. Block promotion on missing evidence.

## Documentation to update
Delivery README and changelog.d/1142-draft-installation-and-rollback.md.

## Outcome
On base 439a18a3, py -3 -B tools/ll125/delivery/test_check.py passed six
fixture tests. py -3 -B tools/dev/changelog.py check passed. PowerShell parsed
shortcut.ps1. Actual 1.2.4 source descriptors matched. Joined 1139 packages,
1141 qualification and all installed or live checks remain pending with Hub.

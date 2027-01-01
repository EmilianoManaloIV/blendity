# 1701 Verify versioned installations and relay handshake for 1.2.7
- **Status:** in review
- **Authorization:** Owner requested verification, packaging and release of v1.2.7 after green checks.
- **Requirements:** Release and Live Link compatibility
- **Decisions:** Keep existing installer layout and prior baseline
- **Implementation:** Hub and relay worker
- **PR:** integration candidate

## Goal
Correct the Windows smoke path to match the version-specific Inno installation. Exercise production Blender hello without a stale candidate.

## Scope
|Owner|Files|
|---|---|
|Hub|.github/workflows/release.yml, tests/test_hub_install_packaging.py, this spec and changelog.d/1701-verification.md|
|Relay|tools/ll125/live/relay.py and test_relay.py|
|Overlay|Other candidate files only|

## Acceptance
- Both install modes use versioned directory and check association opener.
- Production hello accepted as 1.2.7, baseline retained. Run relay tests.

## Evidence
Five installer tests and five relay tests passed locally. The hosted installer workflow verifies both Full and Lite after installation.

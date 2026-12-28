# 1453 Keep macOS CI on one arm64 runner

- **Status:** approved
- **Authorization:** Hub approved capacity repair shared by both PRs on ed55af817.
- **Requirements:** Q-03, protected macos check.
- **Decisions:** Amend ADR 0133 for the macOS scheduling exception only. ADR 0123 fragment.
- **PR:** Hub integration pending

## Goal
Avoid two extra macos-15 acquisitions while preserving artifact-based checks.

## Scope
Change .github/workflows/build.yml, tests/test_macos_capacity.py, ADR 0133 and changelog.d/1453-macos-capacity.md. No changes to release.yml, permissions, other platforms or product code.

## Acceptance criteria
1. Build, package and capture the screenshot once. Give each suite a separate clean checkout and its own download of blendity-macos. Keep the collaboration SDK out of test environments.
2. Preserve suite scripts, alarms, timeout, annotations, collaboration sentinel, performance comparison and uploads. A unit failure or setup failure must not suppress stress after package success.
3. The protected macos job requires successful changes, build and both actual suite outcomes on build-required runs. Preserve the explicit documentation-only bypass. Reject missing, cancelled, skipped and failed required results.

## Tests and risks
Check workflow structure and failure combinations on CPU. Verify command parity against the base, YAML parsing, fragment and whitespace checks. No hosted or native runs here. Check for accidental dependencies on prior build files and default success guards.

## Outcome
Pending review.

# 0840: Release Blendity 1.2.0

- **Status:** approved for dispatch
- **Authorization:** Owner requested stable 1.2.0 after Hub, UV and N-gon work, 2026-12-19.
- **Requirements:** AGENTS.md release workflow
- **Decisions:** ADR 0123, ADR 0169
- **Implementation:** Hub release coordinator with independent verification
- **PR:** [#544](https://github.com/EmilianoManaloIV/blendity/pull/544)

## Goal
Offer installers, optional libraries and manuals for the same stable revision.

## Scope
Include tasks 0832 through 0839 and earlier unfolded fixes. Leave earlier releases and user data intact.

## Likely files
VERSION, README.md, CHANGELOG.md, packaging/windows/blendity.iss, docs/book, docs/AI_DISCLOSURE.md and docs/handoff/README.md.

## Acceptance criteria
1. Pass integration tests, geometry stress comparisons, documentation checks and independent review.
2. Verify three hosted installer builds and the matching Unity bridge.
3. After the authorized merge, verify its revision and publish v1.2.0 through the tag workflow.
4. Check stable downloads, libraries, both manuals and checksums against GitHub assets.

## Tests and checks to run
Run affected native groups, the HCI sweep, fragment and book checks and the hosted build and release workflows.

## Risks and edge cases
Confirm the exact revision before tagging. A successful artifact build alone does not establish a stable release.

## Documentation to update
Fold the fragments per ADR 0123 and refresh the manuals, disclosure, release notes and handoff.

## Outcome
Pending verification. See [the release workflow](../../.github/workflows/release.yml) and [publisher](../../packaging/publish_release.sh).

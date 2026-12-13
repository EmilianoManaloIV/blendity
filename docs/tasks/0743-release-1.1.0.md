# 0743: Release Blendity 1.1.0

- **Status:** approved
- **Authorization:** owner explicitly requested merging the verified work and making the official Blendity 1.1.0 release after GitHub editor integration.
- **Requirements:** release workflow in AGENTS.md and owner-approved GitHub editor rollout
- **Decisions:** ADR 0123, ADR 0169
- **Implementation:** Hub release coordinator with independent verification
- **PR:** pending verified integration

## Goal
Publish stable 1.1.0 from the protected main branch, with the editor, documentation and downloadable packages built from the same commit.

## Scope
Land the reviewed stack, fold merged entries, prepare the VERSION bump and user-facing release notes, and verify the official release. Use the existing release workflow.

## Likely files
`VERSION`, docs and changelog fold outputs, the README, the handoff and release evidence. Release packaging entry points are the existing GitHub release workflow and packaging script.

## Acceptance criteria
1. Verify the feature PR and all release-relevant stack tops, including required checks and independent review. Merge through GitHub with branch protection in force. Verify the merged ancestry.
2. Fold the merged fragments using measured suite counts and the required Docs-fold trailer. Update the release summary, README and guides, land VERSION 1.1.0 by green PR and verify version output.
3. Confirm v1.1.0 is absent, tag the exact merged version commit, then verify the workflow produces an official stable release. Check published version, asset inventory, checksums, installers, manuals and latest-release links.

## Tests and checks to run
Verify pre-merge build, unit and stress checks, docs audit and release workflow validation. Smoke-test a scratch launch with the versioned package and validate GitHub release asset metadata. Save exact commits, run attempts and verification links.

## Risks and edge cases
A failing or stale check suspends release until resolved against the exact head. Inspect existing tags and artifacts before acting so retry is safe. Keep the previous release available.

## Documentation to update
Fold task and release fragments into the README and changelog. Update the GitHub guide, Learn and release handoff with the delivered workflow and boundaries.

## Outcome
Pending the tested integration and the release build.

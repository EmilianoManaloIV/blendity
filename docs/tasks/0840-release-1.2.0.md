# 0840: Release Blendity 1.2.0

- **Status:** in review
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
The candidate passed the local HCI, modeling, editor, collaboration and Live Link groups. The last Disconnect header change was rebuilt and checked in collaboration and HCI on both Windows variants and Linux. Review covered the version bump, PDF sources, installer links and notes. Five bridge archives built locally. A dry run with fixture files and a substituted GitHub client verified nine checksum rows and version-specific release notes. Hosted artifacts, merge and stable publication are separate gates.

The optional hardware GPU group passed 2,714 of 2,716 checks. Two material comparisons failed on this machine. An independent MSVC 14.51 full build of unchanged main aa738323 reproduced the same two failures. In tests/test_gpu.cpp the normal map had 97.31% of 73,613 pixels within three levels (97.5% required), and the tilted local-axis material had 98.89% of 43,134 pixels (99% required). Mean errors were 0.406 and 0.330 levels respectively. No thresholds changed.

The write-up after the feature merge must fold the fragments, update the README download note and verify the published revision before tagging. See [the release workflow](../../.github/workflows/release.yml) and [publisher](../../packaging/publish_release.sh).

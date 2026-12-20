# 0865 Release Blendity 1.2.1

- **Status:** in progress
- **Authorization:** owner-approved 1.2.1 engineering breakdown
- **Requirements:** R-07, R-09, Q-03
- **Decisions:** ADR 0123, ADR 0169 and ADRs 0191 through 0200
- **Implementation:** Hub, with independent verification
- **PR:** [#547](https://github.com/EmilianoManaloIV/blendity/pull/547) carries the first set of changes.

## Goal
Publish one verified set of programs, bridges, installers, guides and checksums after owner review.

## Scope
Update Learn, captures, the manual, guide links, ADR index and privacy and AI disclosures. Record format limits, feature availability, installation steps and recovery. Preserve the 1.2.0 release. Keep paused reviews separate from verified outcomes.

## Acceptance criteria
1. Account for the approved work in 0846 through 0879 and record review gaps. Confirm 0863 display checks, 0864 comparisons and 0872 final stress receipts on the integrated candidate.
2. Check the fragments before folding once. Check links and render both manuals from final sources. Check installer contents, version metadata, executable launch, bridge replays and rollback on each supported system. Require clean release builds.
3. Verify the reviewed PR revision, passing hosted checks and owner merge. Only tag the verified main revision with VERSION 1.2.1. Let release.yml publish. Verify every published checksum, both manuals, installers, bridges and latest download links.

## Tests and checks to run
Use tools/dev/changelog.py check and fold --dry-run before the write-up. Recheck the hosted workflows, artifacts and installed version against the same commit. Reproduce failures before attributing them to this pass.

## Risks and edge cases
An older executable, unavailable engine license or partial test run can give misleading results. Keep build revisions, test environment and skipped checks with each result.

## Documentation to update
docs/MANUAL.md, docs/PRIVACY.md, docs/AI_DISCLOSURE.md, docs/decisions/README.md, guides, README, changelog and handoff.

## Outcome
Pending. The latest verified release name is v1.2.0. The integration branch remains a development build.

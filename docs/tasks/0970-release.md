# 0970: Auto Colliders release readiness

- **Status:** in review
- **Authorization:** Owner approved all 39 Auto Colliders rounds on 2026-12-21, Hub dispatch row 0970.
- **Requirements:** Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** assigned task worker
- **PR:** pending Hub integration

## Goal
Give the Hub a reproducible list of outstanding checks for one integrated candidate.

## Scope
- Track 0932 through 0970 independent tests and reviews, joined checks, producer evidence, clean packages, migration and recovery.
- Exclude publication, tagging, version and installer changes.

## Likely files
- tools/ac123/report.py and docs/handoff/auto-colliders-123.md

## Acceptance criteria
1. Generate a pending JSON checklist for a full joined commit. Reject missing, duplicated, malformed or stale evidence against an explicit expected revision.
2. Show every failed, skipped and pending check with available reasons. Only a complete passing record with distinct test and review identities, log references, platform build and device details, bridge versions and verified package SHA256 values can exit zero.
3. Track 0967 runtime replay separately from metadata, 0968 stress and comparison disposition, and 0969 manual and first-use checks. Document limitations and Hub follow-up.

## Tests and checks to run
Use isolated Python CLI fixtures including a synthetic complete set, stale revisions, missing checks, mixed outcomes and modified artifacts. Hub owns joined native suites, CI and stress.

## Risks and edge cases
Worker receipts may cover a different commit from joined reruns. Keep both identities visible. The Hub verifies log contents and provenance.

## Documentation to update
Add the handoff above and changelog.d/0970-release.md.

## Outcome
Independent test engineer passed 16/16 isolated CLI cases on report.py blob 7d52aec342626b5fa63bdf297bae4386ec3d2be7 using temporary Python fixtures, including a complete synthetic record, malformed and stale records, mixed outcomes and altered PDF. See the handoff for reproduction. Hub integration, log reconciliation, actual packages, CI and joined verification remain pending.

## Approved follow-up for hosted job 157303064011

The Hub expanded 0970 after the Blender datafiles fetch returned HTTP 403 on
Windows in PR #551. Approved for dispatch before implementation.

- In packaging/fetch_blender_libs.sh try the Blender project first and the
  official GitHub Blender mirror second for missing colour data only. Require
  the exact pinned Blender HEAD and config before installing the whole folder.
  Preserve existing origins, library sources, pins, warm configs and safeguards.
  Leave no partial installation after failures.
- In tools/test_fetch_blender_libs.py exercise isolated local fixtures for
  primary success, mirror recovery, both failing, wrong checkout, missing
  config, retries and warm cache. Never contact upstream in local tests.
- Hub retains hosted verification and builds. No workflow or installer edits.

## Approved follow-up for hosted Linux job 157345552685

Hub report on 3035df91 records HTTP 403 on the primary and a mirror smudge
failure for unrelated release/datafiles/DejaVuSans-Lite.sfd.bz2. Approved
for dispatch. Restrict both Blender source checkouts to the colour subtree.
Keep platform library cone selection, pinned HEAD and config checks unchanged.
Demonstrate with offline LFS fixtures that an unavailable ancestor font is
ignored, required nested LFS content is materialized and its absence still
blocks installation. Only lightweight offline checks during the benchmark.
Hub owns hosted replay.

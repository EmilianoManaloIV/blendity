# 0962: Unity Auto Colliders

- **Status:** approved
- **Authorization:** Owner approved the 1.2.3 plan on 2026-12-21 per Hub dispatch.
- **Requirements:** R-01, R-08, Q-01
- **Decisions:** ADR 0196 and 0935 transport
- **Implementation:** Unity worker
- **PR:** Hub integration pending

## Goal
Bring static compounds into Unity with native collision and preserve manual work across refresh.

## Scope
- In scope are negotiated Live Link reception, import and replay checks.
- Sender, export format, moving bodies and project physics settings are outside this round.

## Likely files
- bridges/unity/com.blendity.livelink Editor and Tests/Editor

## Acceptance criteria
1. Map boxes, spheres, Y capsules and convex hulls once from glTF, with trigger, material and supported layer filters.
2. Replace by owner, ignore stale and repeated revisions, retire unavailable sets, preserve manual children and other owners.
3. Reject unsupported combinations without partial collision. Keep legacy replay and named mesh import working.

## Tests and checks to run
Run EditMode import and replay in licensed Unity 2022 and 6 via Hub. Hub runs livelink and editor groups and CI. No native geometry stress change.

## Risks and edge cases
Check mirrored winding, asset resolution, invalid hulls, scale, reconnect, manual component replacement and stale sequences.

## Documentation to update
Unity guide and changelog.d/0962-unity.md.

## Outcome
Local candidate for Hub integration. The receiver uses 0932 v2.2 and 0935 colliderSet v2, supports static owners only, and leaves named mesh file import geometry-only. See bridges/unity/README.md for material resolution, mask mapping and project restrictions.

Independent test engineering supplied three EditMode replay cases. Added named OBJ import and parent-scale regression tests. Independent review found stale collision after parent changes and an unbounded reparent loop. Both fixes passed re-review. Legacy ReplayCheck caught repeated bin fields, so unique keys are enforced for v2 only. The 70-message recording now passes. The parser accepted 11 producer lines and rejected four malformed frames. The result gate rejects missing required cases.

Isolated Roslyn checks passed against 2022.3.22f1 and 6000.6.7f1 assemblies. Test source checks used a UnityTest attribute stand-in. Actual licensed editor import, physics cooking, replay, joined native checks and CI remain pending through Hub. No publication from this worker.

### Approved follow-up for PR #551
Hub authorized correction of the CI metadata mismatch on this branch. Regenerate only Editor/LiveLinkColliderSets.cs.meta with tools/unity_meta.py. Require a clean metadata check, bridge package verification and independent review before the local follow-up commit.

### Licensed replay follow-up
Hub authorized fixing the untitled scene setup failure and subsequent real replay failures on the Unity row. The 4df674bc built-in 2022 run failed all nine cases before test execution. Keep the disposable-project marker mandatory. Preserve existing scenes and restrict any initial scene preparation to fresh batch projects. Verify the complete replay suite against fresh built-in and URP scratch projects with licensed 2022.3 and Unity 6, one editor at a time. Recheck package metadata, obtain independent testing and review and report actual results.

The batch fixture gives the runner's clean untitled startup scene a unique scratch path and checks active scene identity after both opening and reopening. Unity can report false when the requested scene is already active. The replay harness now selects 2022.3-compatible dependencies and requires all nine case names.

Licensed EditMode verification on 2026-12-22 UTC passed 9/9 with zero skips in each of Unity 2022.3.22f1 built-in and URP 14.0.10 and Unity 6000.6.7f1 built-in and URP 17.6.0. Each used a separate fresh marked project. Both snapshots matched all 64 input files. Independent harness testing verified marker refusal, version selection and missing or failed case rejection. Independent review found no blocking issues. This covers the named OBJ import and replay fixture. Live transport, Play Mode physics queries and final joined CI remain separate checks.

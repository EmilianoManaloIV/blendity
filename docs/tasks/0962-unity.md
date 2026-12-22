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

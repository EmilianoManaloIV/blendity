# 1496: Transfer a bake as one revision

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task I6 for local implementation
- **Requirements:** R-05, R-06, R-11, Q-03
- **Decisions:** ADR 0183, 0211 and 0213
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Transfer a bake as one revision as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for I6 is the behavior below. Dependencies include I5, C4.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/bake_revision.h and .cpp, src/editor/ll125/ll125_bake_adapter.cpp and ll125_pages.h and .cpp, tests/test_bake_revision.cpp. Hub owns registration. The approved finding 4 repair includes the atlas receivers and handshake paths under bridges/blender, godot, unity and unreal, plus their transaction tests and tests/artist126/blender/test_atlas_uv.py.

## Acceptance criteria
1. Keep atlas data, UV2, scale, offsets and renderer assignments together. A missing or invalid page leaves the last complete bake active.
2. Preserve existing project data and legacy atlas deltas. With bake127 negotiated send all referenced pages, bindings and ordered UV2 corners in the acknowledged atlas envelope.
3. Refuse incomplete, corrupt, mismatched or stale snapshots before native commit. Advance C4 only on success. Exercise shared pages, replacement, replay, rollback and explicit clear.

4. Verify the complete manifest before publishing resources and acknowledge only a successful transaction or identical replay. Reject a corrupt second page, missing dependencies, failed native changes and stale or conflicting revisions. Exercise explicit clear. Preserve the distinction between Unity installation, Blender and Godot previews and Unreal inspection.

## Tests and checks to run
Run bake_revision and existing ll125 atlas tests in scratch on the joined candidate. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1496-i6-transfer-a-bake-as-one-revision.md

## Outcome
Local candidate on 5e67f8624. BakeAdapter::submit negotiates bake127 and BakeTransfer::prepare includes complete dependencies. bake_revision::apply validates ADR 0213 records before C4 commit. tests/test_bake_revision.cpp covers replacement, failure, replay, clear and paired framing. git diff --check and py tools/dev/changelog.py check passed (471 fragments). Finding 4 extends the existing ll125_atlas receivers. Blender bulk.atlas, Godot bulk_atlas.decode and link_bulk.finish, Unity LiveLinkBulk.ImportAtlas and Unreal FBlendityBulk::AtlasDelta use their native session checkpoints, with the same content ID as bake_revision::content_id. tests/artist126/blender/test_atlas_uv.py passed 10 offline cases including reassembled delivery and simulated link failure. bridges/godot/test_qualify_godot.py passed six offline checks. Native execution, joined verification and independent review remain with the Hub.

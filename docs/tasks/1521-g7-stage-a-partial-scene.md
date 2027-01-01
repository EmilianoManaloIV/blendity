# 1521: Stage a partial scene

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task G7 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Stage a partial scene as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for G7 is the behavior below. Dependencies include G4, G6.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/git_partial.{h,cpp,inl}, tests/test_git_partial.cpp and matching fragment. Hub owns project_git Request fields, Stage dispatch and test/build registration. Reuse ADR 0169 worker and Git session.

## Acceptance criteria
1. Build a candidate staged scene and reload it before applying. Verify a collider-only commit leaves lighting edits, other staged files and working files intact. Offer whole-file staging on unsupported scenes.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Check a reloaded candidate against the reviewed index-to-saved selection. Exercise a real scratch Git repository with an unrelated staged file, an unstaged lighting change and a path-limited commit. Refuse stale snapshots, unsupported inputs and busy index locks without changing files. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1521-g7-stage-a-partial-scene.md

## Outcome
Local candidate on 5e67f8624. src/scene/git_partial.cpp checks G6 review and G5 differences after scene reload. git_partial.inl uses the project Git session and index lock. Unsupported edits including new or deleted objects, reparenting and lossy round trips require explicit whole-file staging.

Scratch Git byte-fixture script passed the selected commit and unrelated index/worktree preservation checks (C:/blab/p127/returns/G7-probe.txt). tests/test_git_partial.cpp adds a native scene regression including stale input and lock refusal. Joined build and execution await Hub registration, G5/G6 and a resource slot. Shared dispatch instructions are in C:/blab/p127/returns/G7-api.md.

Independent test follow-up retained empty, duplicate, unsaved and renamed-object dependency checks. The Hub dispatch patch C:/blab/p127/returns/G7-dispatch.patch binds all three scene fields and routes partial requests after snapshot validation. tests_git_partial now also checks that an absent candidate cannot stage the whole file. Patch applicability checked on G7 and verify. Native execution remains pending.

Review finding 1 requires the staged modifier sequence to follow saved order even when the selection arrives in reverse or inserts before an existing modifier. Compare staged and remaining change identities and kinds after reload. Cover both orders with a working lighting edit in the scratch Git test.

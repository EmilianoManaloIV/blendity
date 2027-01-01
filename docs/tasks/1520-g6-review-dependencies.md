# 1520: Review dependencies

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task G6 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Review dependencies as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for G6 is the behavior below. Dependencies include G5.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/scene/git_dependencies.h and .cpp, tests/test_git_dependencies.cpp and this task fragment. The hub registers both translation units. G5 owns scene_git_diff, G7 builds and reloads candidates, U8 presents review.

## Acceptance criteria
1. List parent, shared geometry, material and metadata dependencies with reasons. Require review before including additional changes. Refuse broken selections.
2. Preserve existing project data and unaffected behavior.

## Tests and checks to run
Use real saved scene pairs and G5 unstaged rows. Check transitive parent and child changes, object metadata, shared geometry and material users, explicit reselection, independent collider and lighting, stale selections and missing geometry. Run git_dependencies and editor with hub slots. No geometry operator or stress changes.

Review is read-only and scoped to serialized scene dependencies. Object metadata means the header saved by scene_io.cpp, including name, active and parent. Global settings and order require whole-file handling. The caller binds review to unchanged index and saved bytes and handles external file status under ADR 0169.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1520-g6-review-dependencies.md

## Outcome
Implemented git_dependencies::review against G5 scene_git_diff::compare. Selection::hierarchy follows changed ancestor headers and transforms. Selection::visit follows removed parents to children. Resources and Selection::shared group changed components by reflected mesh, point cloud and material pointers on both sides. Selection::geometry checks collider shapes and mesh material slots. Review::ready requires no error and no outstanding rows. The function never stages files.

Six tests in tests/test_git_dependencies.cpp cover isolated collider staging, invalid rows, hierarchy, metadata, transitive shared resources, split geometry, parent removal and missing meshes. Pending hub registration, native Windows and Linux checks, editor group, joined G7 execution and independent review. G7 owns candidate support and may require whole-file staging for hierarchy changes. No geometric operations changed.

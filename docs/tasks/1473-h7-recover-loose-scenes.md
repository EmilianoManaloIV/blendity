# 1473: Recover loose scenes

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task H7 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Recover loose scenes as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for H7 is the behavior below. Dependencies include H2, C5.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/hub_recovery.h, src/core/hub_recovery.cpp tests/test_hub_recovery.cpp and src/editor/hub_open.cpp (approved review repair), with shared registration coordinated by the hub.

## Acceptance criteria
1. Find the original project and missing assets. Offer Locate, Import or New Project. Ambiguous matches require selection and cancel leaves originals unchanged.
2. Inspect native scene references against nearby and available H2 project roots. Show found and missing relative dependencies per candidate. Use exact scene contents as stronger evidence than a matching filename.
3. Require an explicit target. Locate without writing. Import or create with project_files, reserving a unique scene name and copying dependencies only from an explicitly selected source without replacing existing files. Cancel and invalid requests leave originals intact.

4. Review finding 5. Share H8 project validation before Locate or Import. Reject a damaged manifest even with Assets/Scenes present, without reserving a scene or copying dependencies. Keep manifest-free legacy folders and valid manifests with unavailable entries usable.

## Tests and checks to run
Use scratch native material and texture scenes, two plausible roots, stale scene input, cancel, locate, import collision and new project. Check C5 room references in joined verification. Run affected groups and relevant stress sections under hub coordination.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1473-h7-recover-loose-scenes.md

## Outcome
Local candidate on 5e67f8624. In src/core/hub_recovery.cpp, inspect reads native references and H2 bookmarks. recover rechecks the scene fingerprint, requires a destination and uses project_files for unique scene copies. tests/test_hub_recovery.cpp retains four scratch cases and adds destination validation coverage. The Hub owns U6 presentation, H8 dispatch and test registration.

py -B tools/dev/changelog.py check passed for 471 fragments. A disposable run of C5 tools/verification/room127.py prepare and verify found six distinct Assets references in the 5,792-byte scene. Native Windows and Linux tests, joined room verification and independent review await Hub coordination. No geometry changes.

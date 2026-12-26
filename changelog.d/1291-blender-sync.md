## 2026-12-26 (round 1291): Pair a Blender mirror with a Blendity project

**Asked:** Preview edits, apply matching geometry and maps and protect missing Blender owners.

**Changed (task 1291, ADRs 0055 and 0212)**
- Manual project pairing isolates the mirror and checks the session and revision before applying previews and exact replacements.
- Protected recovery offers Restore and Unlink. Automatic restore requests a fresh snapshot. Source deletion hides owned objects without purging data.

**Checked:** Offline Blender Python tests cover the session, GLB UVs, material and texture routing, failure recovery and native inventory doubles. Live display and save/reopen remain Hub checks.

<!-- README -->
after: Unity saves linked meshes under
Blender can pair a separate mirror with one project, branch and scene.

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| A missing linked Blender object could return without asking. (round 1291) | Paired Protected Sync offers Restore and Unlink. |

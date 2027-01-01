## 2026-12-28 (round 1527): Preview Live Link bridges from the Project Hub

**Asked:** Check bridge versions and compatibility before opening a project.

**Added (task 1527, ADRs 0086 and 0211)**
- The Live Link page shows bundled versions for Unity, Blender, Godot and Unreal. Preview checks a chosen folder without starting sync. Install and backup with replacement require a separate action. Blender users select their extensions folder and enable the add-on in Blender.
- If the selected folder, bridge files or planned settings change after preview, installation stops before creating backups and asks for another preview.

**Checked:** Manifest and source checks locally. Disposable project and Hub event tests await the coordinated build.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
The Hub previews bridge versions and project changes before installation while sync stays off (round 1527).

<!-- docs/USABILITY.md -->
after: | Live Link took four manual steps each session
| Checking bridge compatibility required entering the editor. | The Hub shows bundled versions, checks the selected folder and asks before installing or replacing a bridge (task 1527). |

## 2026-12-28 (round 1524): Browse projects before opening the editor

**Asked:** Find an existing project by its scene layout, name or location.

**Changed (task 1524, ADR 0184)**
- Search favorites and recent projects, open the first match with Enter, or use Escape to cancel a search. Open a folder directly or go to New Project from an empty list.
- Show a layout thumbnail from the newest supported scene in Assets/Scenes. Unavailable folders stay listed with opening disabled until the drive returns and the artist refreshes.

**Checked:** Static checks only. Shell tests for empty and disconnected folders, cancellation, keyboard opening, favorites and scene previews await the joined build.

<!-- README -->
after: [Blendity Hub](docs/guides/projects.md) lists pinned projects
  Search Projects by name or path, mark favorites and use saved scene layouts to recognize recent projects.

<!-- docs/USABILITY.md -->
after: | A Godot project's scenes couldn't be opened here
| Finding a recent project meant reading folder paths. | Search Projects, filter favorites or identify a folder by its scene layout. Missing drives keep their entries (task 1524). |

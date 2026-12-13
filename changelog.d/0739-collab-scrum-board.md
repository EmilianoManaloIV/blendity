## 2026-12-13 (round 739): A Scrum board for shared projects

**Asked:** Track project work inside Blendity and reconcile card edits after working offline.

**Added (task 0739, ADR 0168)**

- Browse cards by workflow column, filter by sprint and assignee, and open a card's linked shared scene.
- Store each card field separately so edits to different fields can merge through the project's revision history.

**Checked:** Eleven focused cases passed all 159 checks on Windows and Linux, including real widget input, field drafts, offline conflicts, stable ordering and restart recovery. Joined editor and access checks belong to the Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
A shared Scrum board tracks assignments, sprints and linked scenes.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting
| Tracking a shared scene's work required a separate task list. | Open the Scrum board in File → Collaboration to find a card by assignee or sprint and open its linked scene (round 739). |

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `collab::board_edit`, `read_board` | Project each card from stable field keys and publish changes as ordinary collaboration edits | ADR 0168 |

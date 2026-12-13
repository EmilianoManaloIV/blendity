## 2026-12-12 (round 732): Share Blendity projects with peers

**Asked:** Let collaborators work in the same project with real-time scene updates, offline editing and in-app conflict resolution.

**Changed (task 0732, ADR 0167)**

- Add shared-project copies, peer sessions, scene and document revisions, and offline conflict resolution.

**Checked:** Focused lease, message, replica and store checks passed. See the task for integrated build and test evidence.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
Invited peers can edit shared scenes and notes with recoverable local revisions.

<!-- docs/USABILITY.md -->
after: | Getting a scene into Blender or Unity meant exporting
| Collaborators needed to exchange complete scene files by hand. | File → Collaboration hosts or joins a shared project and reviews offline conflicts (round 732). |

<!-- docs/ARCHITECTURE.md -->
after: | `net::Server`, `LineClient`
| `collab::PeerProject` and `EditorCollaboration` | Shared project revisions, resource leases, bounded peer messages and editor-thread scene updates | ADR 0167 |

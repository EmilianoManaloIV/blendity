## 2026-12-28 (round 1479): Mesh history budgets and recovery copies

**Asked:** Bound backup storage while keeping active and frozen meshes safe.

**Added (task 1479)**
- Apply per-mesh counts before the project byte limit, expire least recently used eligible revisions and charge shared payloads once per cache.
- Keep local backups when a selected portable project or engine cache cannot accept its copy. Require separate directories before reporting a second copy.

- Choose a local Unity, Godot or Unreal project for engine backups in Live Link. The destination path stays in this computer's preferences.

**Checked:** Static checks only. Joined Windows and Linux history_budget and editor runs await Hub registration and a build slot. No geometry changes.

<!-- docs/ARCHITECTURE.md -->
after: | `core/jobs.*`
| `core/history_budget.*` | `trim_history` expires completed LinkHistory records by access order. `distribute_history` writes local and selected recovery copies (round 1479). | Project settings and cache metadata | Host supplies protected revisions and free bytes |

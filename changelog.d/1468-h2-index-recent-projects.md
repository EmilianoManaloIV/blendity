## 2026-12-28 (round 1468): Find recent projects after a move

**Asked:** Keep favorites and recent projects searchable when a drive goes offline.

**Added (task 1468)**
- The Hub index reads existing local bookmarks, searches paths and identities and keeps favorites first. Confirming a new location transfers its pin and bookmark identity. Use Locate or Open folder to confirm a move. Ambiguous identities block relocation. Forget removes local metadata only, including the identity when used from the editor.

**Checked:** Scratch tests cover a disconnected folder, a relocated favorite, reused paths, damaged records and unchanged scene bytes. Native execution awaits the coordinated build.

<!-- docs/ARCHITECTURE.md -->
after: | `VersionControlState`
| `hub_projects` | Local project bookmarks, identity lookup and confirmed relocation (round 1468) | core, project_files |

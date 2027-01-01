## 2026-12-28 (round 1481): Restore or download a mesh version

**Asked:** Let artists review an earlier engine mesh, restore both copies or retain the earlier engine version until the next geometry edit.

**Added (task 1481)**
- The history core verifies selected bytes, prepares both destinations before committing and gates sends by the selected policy. A download checks its staged file byte for byte before publishing to a new path.

- Paired Blender, Godot, Unity and Unreal bridges report a restored revision after applying a managed final and recording its revision.

- A two-sided restore now checks the engine before publication. An interrupted final confirmation preserves the source and keeps the selected version available for retry.

- If an engine explicitly refuses a final restore before writing, Blendity reinstates the previous shared mesh only while the source and saved scene remain unchanged. A missing receipt still preserves the published source for reconciliation.

**Checked:** Nine offline Blender managed geometry tests passed, including restore acknowledgement, stale revisions, wrong sources and invalid payloads. Four scratch cases in test_history_restore cover the policies, failed staging, revision checks, corruption and download collisions. Execution awaits the joined Hub build.

<!-- docs/ARCHITECTURE.md -->
after: | `tests_round382`
| `HistoryRestore::apply`, `history_download` (`core/history_restore.cpp`) | Stage verified Live Link history before swapping managed meshes or publishing a new file | Mesh history | task 1481 |

## 2026-12-03 (round 671): Restore exact-path assignment for recreated materials

**Asked:** Assign a new material immediately after recreating a deleted material at the same filename.

**Fixed (task 0671)**

- Make the new asset available after its file is written successfully. Older Undo and Redo snapshots can still restore their inline material while leaving the new file and its shared state intact, including after a Unity material refresh.

**Checked:** Reproduced the failed assignment on Windows and Linux stock. The candidate passed 62 focused checks on each build. Modeling the earlier deletion in a snapshot verifies the restored inline material, exact-path lookup and the current on-disk and shared materials. Standalone Windows and Linux asset and editor groups passed.

<!-- README -->
after: Textures cards follow paint Undo and Redo (round 639).
  Recreated materials can be assigned at the original path immediately after they are saved (round 671).

<!-- docs/USABILITY.md -->
after: | Only text and number fields could take the keyboard:
| A recreated material could still be unavailable at the deleted filename. (round 671) | After Blendity successfully writes the new material at that filename, assignment resolves it immediately. Undo can restore the older inline material. |

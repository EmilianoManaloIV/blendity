## 2026-12-26 (round 1191): Protect the source after a local deletion

**Asked:** Distinguish a local removal from a closed scene or partial sync.

**Changed (task 1191, ADR 0212)**
- Protected Sync offers Restore or Unlink after explicit removal with complete destination evidence.
- Persist Unlink for the affected destination and reject obsolete choices.

**Checked:** Focused two-destination, checkpoint and incomplete-inventory fixtures. Joined destination checks are pending.

<!-- docs/USABILITY.md -->
after: | Live output, shared edits and Git publication have different destinations.
| A local deletion needs a destination-specific choice. | Protected Sync offers Restore or Unlink for the affected destination. Closed scenes and incomplete updates leave links alone (round 1191). |

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Protected Sync lets you restore a deleted copy or unlink it in one destination (round 1191).

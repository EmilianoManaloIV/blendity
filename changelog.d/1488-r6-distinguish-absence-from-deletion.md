## 2026-12-28 (round 1488): Keep engine references through temporary absence

**Asked:** Preserve references when a connection drops, a scene unloads or a layer disappears from view.

**Added (task 1488)**
- Classify filtered placements separately from deletions. Only a fresh explicit deletion or omission from a complete matching inventory can reach the recovery policy.
- Ignore incomplete batches, contradictory rows and evidence from another scene or connection.
- Send confirmed native removals through the paired Unity, Unreal, Blender and Godot bridges. Hidden and unsupported geometry stays outside deletion evidence.

**Checked:** Six Blender dispatcher tests passed offline. Six focused receiver tests written, including a live reference store in a scratch scene. Execution awaits the coordinated build.

<!-- docs/ARCHITECTURE.md -->
after: | `Snapshot`, `read_snapshot`
| `reference_inventory::Inventory::evaluate` (`src/scene/reference_inventory.cpp`) | Checks inventory membership and source scope against a placement checkpoint before recovery | - | task 1488 |

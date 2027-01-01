## 2026-12-28 (round 1460): Live Link mesh and placement identity

**Asked:** Keep placements distinct when they share a mesh across renames and reconnects.

**Added (task 1460, ADRs 0212 and 0221)**
- Derive a component binding and shared mesh key for each level of detail from existing persistent IDs. Reject incomplete IDs, foreign scopes and unsupported levels.

**Checked:** Fragment validation passed. Native tests await Hub registration and a build slot. No geometry changes or stress runs.

<!-- docs/ARCHITECTURE.md -->
after: | `ColliderSender` and `collider_snapshot`
| `link_identity::keys` (`scene/link_identity.cpp`) | Trusted project, branch and scene, persistent component target and level of detail | Placement and shared mesh keys for Live Link | task 1460, ADR 0221 |

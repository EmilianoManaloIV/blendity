## 2026-12-25 (round 1203): Protect the last valid lighting bake

**Asked:** Keep a known good bake while new lighting is staged.

**Changed (task 1203, ADRs 0183 and 0114)**
- Fence lighting replacements by scope, session and attempt, with durable references for reopen and rollback and tombstones for deleted probes.

**Checked:** The focused recovery cases cover rejected replacements, re-entry, reopened records, protected edits, rollback and deletion. Joined editor and receiver verification remains with the hub.

<!-- docs/ARCHITECTURE.md -->
after: | `lightmap_layout`, `LightmapUvCache`
| LightingRecovery (editor/artist126/lighting/a126_lighting_recovery.cpp) | Fence lighting replacements by scope, session and attempt, with durable references for reopen and rollback and tombstones for deleted probes. | Task 1203 |

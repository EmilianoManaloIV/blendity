## 2026-12-26 (round 1296): Match Godot material updates to source slots

**Asked:** Diagnose the Office Ceiling material check and investigate additional Godot material issues.

**Changed (task 1296, ADR 0215)**
- Resolve material descriptors through the source slot saved on each GLB surface. Keep revision checks with that slot when an earlier slot disappears or surfaces change order.
- Report missing slots separately from missing material keys. Keep the sender's native asset names and preserve artist overrides.

**Checked:** Ten offline room controls passed. The original room run failed the name check and lacked the reconnect session at capture. Fresh Godot replay remains pending.

<!-- README -->
append:
- Godot Live Link applies material updates by source slot even when earlier slots have no faces.

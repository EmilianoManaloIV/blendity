## 2026-12-22 (round 1148): One Unity object for aligned box compounds

**Asked** Reduce hierarchy overhead for large static compounds where Unity can represent the same contacts on one object.

**Changed (task 1148)**
- Unity groups aligned solid boxes on the same layer as individual BoxCollider components on one Colliders object. Rotated boxes, triggers and mixed-layer sets retain their own transforms.
- Each box keeps its own identifier, center, size, material and collision exclusions.

**Checked** Unity 2022.3.22f1 replayed a 113-box room, a 156-box compound, manual components, reconnects, mixed sets and trigger groups. A separate Play Mode comparison matched all 2,048 query results across both layouts.

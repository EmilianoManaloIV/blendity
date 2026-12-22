## 2026-12-20 (round 887): First use of Grid, Array and Spin

**Asked:** Keep the first operation within 100 ms and preserve editing and history.

**Changed (task 0887)**
- Grid and Array use the first preview produced by the operator. Grid batches neighbour cuts where edge marks and corner colours need no transfer. Array checks matching face normals once per outline. Spin shares rotations across vertices and identifies isolated vertices while creating strips.

**Checked:** 1273 joined Windows checks passed, including exact Grid positions and Spin history. Joined benchmarks remain open.

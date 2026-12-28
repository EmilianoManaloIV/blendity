## 2026-12-25 (round 1181): Verify generated Blockout surfaces

**Asked** Verify inherited and overridden materials, corner UV scale and offset, seams and the Bake to Mesh round trip.

**Changed (task 1181, ADR 0129)**
- Validate generated corner UVs and face material bindings while keeping the implicit default slot.
- Exercise parent, room, piece and face material bindings and projected UVs through the native Blockout route.

**Checked** The focused surface guard passed 13 checks. The editor fixture passed a Windows Clang syntax check. Joined bake and unbake, platform suites and receiver matrix remain pending.

<!-- docs/ARCHITECTURE.md -->
after: holder, a hash of the baked mesh);
The material workstream's `valid_blockout_surface` checks generated mesh corner UVs and renderer material bindings before their use (task 1181).

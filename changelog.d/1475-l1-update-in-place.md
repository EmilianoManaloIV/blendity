## 2026-12-28 (round 1475): Update linked mesh geometry in place

**Asked:** Keep linked placements attached to one validated destination mesh.

**Changed (task 1475, ADRs 0178, 0212 and 0221)**
- Send the persistent mesh source on base, LOD and deformation messages to paired peers that offer managed geometry. Check worker geometry before export and withhold empty exports.
- Validate scoped static mesh updates before swapping geometry into the existing resource. Preserve renderer references and retain omitted UV channels only when corners still match.
- Keep a shared source per compatible level. Resend full geometry when the source or instance mode changes. Use the original Blockout placement for its editable representation.
- Replay unchanged box volume groups, baked pages and bindings when an existing socket finishes pairing. Other clients keep their delivery state.

**Checked:** Added mixed-client coverage for implicit base level zero, explicit LODs and owner removal. Static checks only. The joined build, loopback and native asset checks await hub scheduling.

<!-- docs/ARCHITECTURE.md -->
after: | `blockout::Faces::field_operands`, `blockout_finish_mesh`
| `link_update::upsert` | `src/scene/link_update.cpp` | Applies validated static geometry to a managed mesh using a scoped level key and revision journal (round 1475). |

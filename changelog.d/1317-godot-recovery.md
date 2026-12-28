## 2026-12-26 (round 1317): Recover Godot Live Link files

**Asked:** Protect local work when linked objects are removed.

**Changed (task 1317, ADRs 0212 and 0230)**
- Bind private mesh and texture copies to paired owners. Move verified copies to Recovery after explicit deletion and a complete sync. Recheck local permission before expiry.
- Offer an undoable local removal in two-way mode and ask separately before requesting deletion in Blendity.

**Checked:** Added a disposable Godot catalog fixture. Native editor and sender verification remain pending.

<!-- README -->
append:
- See bridges/godot/README.md for paired Recovery settings and the two-way removal prompt.

<!-- docs/ARCHITECTURE.md -->
append:
- Godot project_catalog.gd tracks private final payloads by pair, owner and component. The linked scene carries their revision and fingerprint. A complete catalog126 inventory gates recovery.

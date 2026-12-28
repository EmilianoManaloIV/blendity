## 2026-12-26 (round 1208): Preserve Godot surface overrides during Live Link updates

**Asked:** Keep Godot scene edits when Blendity updates mesh surfaces and collision.

**Changed (task 1208, ADR 0055)**
- Keep local materials by source slot across reimport, delayed mesh delivery and save/reopen. Retain user children under generated physics bodies.
- Validate mesh and deform payloads before retiring lighting previews or material bindings. Track deformed meshes as managed resources.

**Checked:** Static diff check passed. Native replay and joined checks remain pending.

<!-- README -->
append:
- Godot Live Link preserves local surface overrides by source slot when empty slots disappear and return. See bridges/godot/README.md.

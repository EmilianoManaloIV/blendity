## 2026-12-22 (round 1107): Godot Live Link snapshot recovery

**Asked:** Keep a complete scene across interruptions and reconnects.

**Changed (task 1107)**
- Stage incoming snapshots outside the edited scene until the object count matches. Limit incoming frames and negotiate renderer modules for each connection.

- Enable material, light and reflection probe updates in the editor. Select a changed linked object and choose Stage selected transform, then Send staged transform for review. Undo cancels a staged transform before sending.

- Share static mesh and material resources across linked objects. Preview transferred color atlases on verified UV2 geometry, with Undo and protection for existing LightmapGI data.

- Apply linked gradient skies with neutral reflection intensity and zero rotation while keeping fog and exposure settings.

- Derive tangent directions and signs on split mirrored UV islands when a mesh supplies normals and UVs without tangents.

**Checked:** Godot 4.7.2 headless loopback, interrupted save and offline reopen. Live sender and GPU checks remain pending.

<!-- README -->
after: Godot Live Link can replace static compound collision
  Godot keeps the previous linked scene while receiving a replacement snapshot (round 1107).

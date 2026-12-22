# Transfer collision shapes

Use **Window > Live Link** for editable engine primitives. Use a named mesh export for static collision geometry when you need a file.

1. Select a static mesh. Add an enabled **Collider** and choose Box, Sphere or Capsule. Choose Mesh only for deliberate triangle collision. For multiple shapes on one object, use [Auto Colliders](auto-colliders.md) and apply the compound. Remove a single collider before adding a compound.
2. For a sensor, use **Trigger (overlap only)** on an advanced compound part. Keep sensors on a separate owner for Unreal. Use uniform positive scale, default materials and matching layers.
3. Install the matching bridge from Live Link, connect the target project and sync. Check the collision display in [Unity](../../bridges/unity/README.md), [Godot](../../bridges/godot/README.md) or [Unreal](../../bridges/unreal/README.md). Blender records metadata only. Older receivers may omit advanced sets.
4. Move a player through the sensor and into a solid. Confirm the overlap event and the blocked movement. Disable or remove the collider, reconnect and verify that generated collision disappears. Keep independent manual collision on separate components.

For files, choose the target engine under **Colliders** in export settings. Unity uses the bridge import postprocessor, Unreal uses UCX names for simple collision, and Godot recognizes collision suffixes. Named meshes approximate curves. Disable automatic collision generation in the receiving importer if you want visual-only meshes to stay nonblocking. Use Live Link for triggers and filters.

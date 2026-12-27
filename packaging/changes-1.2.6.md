## What's new in Blendity 1.2.6

- Choose Free, Blockout or Editor while using Draw Piece in the Scene view. Blendity remembers the placement mode for each project.
- Select a door leaf and choose **Add Component > Physics Door** to fit a box collider and add a kinematic Rigidbody.
- Review a mixed selection before adding components. Choose **Apply to Compatible** to leave unsupported objects alone.
- In **Window > Live Link**, choose how to handle a linked object deleted in another editor. Protected Sync offers Restore or Unlink on supported destinations. You can also set how long Recovery keeps unused generated assets.
- Live Link now keeps both sides of a mirrored UV seam separate when it reuses a static mesh. This fixes a case where Unity rejected an unchanged mesh.

Back up both projects, linked textures and baked lighting. On working copies, choose your destination under **Window > Live Link > Preview Bridge Changes** before updating to the 1.2.6 bridges. For Blender, use an isolated installation and profile for the trial. Change one ceiling texture, then save and reopen the destination offline. Check the pattern, nearby walls and local material edits in your target renderer.

If Unity pauses cleanup after a restart, open **Window > Blendity Live Link** and check the mesh number and LOD. Leave **Expire after** off while investigating a missing mesh. If enabled, cleanup can permanently delete eligible recovery copies once the displayed period has elapsed. **Recheck unused Unity meshes** can move unused assets into Recovery. When offered, **Keep original mesh** protects the existing mesh from future paired writes.

Some Godot room tests reported two textures still allocated at shutdown. The cause is still unknown.

See the [1.2.6 migration and rollback guide](https://github.com/EmilianoManaloIV/blendity/blob/v1.2.6/docs/guides/artist126/README.md).

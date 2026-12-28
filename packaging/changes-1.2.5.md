## What's new in Blendity 1.2.5

- Adjust the material scale on the Blockout parent to keep the pattern consistent across walls. For sequential texture baking, use **Mesh > Bake Blockout to Mesh** first, then group the baked parts.
- Unity Live Link keeps source material names and fills blank placeholders in older linked scenes when textures arrive. Live Link keeps local material replacements and shader changes. Refreshing a linked material can overwrite local edits to its color or smoothness.
- Unity refreshes lightmap UVs when linked geometry changes. **Back up the saved scene first.** With **Override Unity Lightmaps** on, an incoming Blendity bake can detach Unity baked lighting from the whole scene, including unlinked objects. This can also happen on reconnect. Lighting files stay on disk. Turning the option off stops future overrides but does not restore previous lighting. To replace the lighting in a saved scene with a Blendity bake, enable **Override Unity Lightmaps** in the Unity Live Link window. This option starts off.

### Before opening an existing project

Back up both projects, including external textures. Update the receiving bridge alongside Blendity. Test a small section in a scene copy and check its materials and lighting before saving over your original.

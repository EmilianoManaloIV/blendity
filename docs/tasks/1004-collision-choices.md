# 1004 Per-object collision choices

Allow the owner to select trigger boxes, solid primitives or static mesh fallback from Auto Colliders. Minimize active collision work, retain authored shapes, keep scene visibility independent and make changes undoable. R-01, ADR 0196 and 0204.

- Hub owns editor/world_kit.cpp, editor.h and integration. Give static objects a separate bounds trigger when requested, use saved triggers on existing advanced sets. Solid modes are exclusive. A single Mesh overrides a fitted compound without deleting its data. Preserve manual options, avoid silently overwriting components and refuse unsupported cases.
- Runtime worker owns CompoundColliderComponent flags in scene.h, installed_compound filtering in ac123/save.cpp, physics binding refresh and consistency across saved previews and transport where needed. Existing scenes default to enabled. Keep Part data and source validation intact.
- Test worker owns tests/ac123/test_physics.cpp for persisted mixed categories and contacts. Verify disable, enable, mixed sources, scene reload, manual data, and single-component precedence.
- Verify editor selection, Undo, reload, focused native checks and repeat the room traversal on the updated build. No automatic mesh fallback or changes to the original artwork.

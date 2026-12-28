## 2026-12-25 (round 1261): Keep Live Link geometry and lighting current

**Asked** Preserve final edits, protect engine lighting and cancel obsolete transfers.

**Changed** Live Link checks geometry channels on edits and sends exact geometry when an edit finishes. Removed objects lose queued mesh and clip work. Project lighting and object overrides control baked atlas transfers. The sender requires negotiated support and a revision provider before sending display previews.

**Verification** The sender and Live Link window passed isolated C++17 syntax checks with the contributing modules. Runtime checks remain pending.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Live Link offers project and per-object lighting policies and a bake timing selector.

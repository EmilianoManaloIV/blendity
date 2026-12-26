## 2026-12-26 (round 1265): Texture copy settings

**Asked:** Control transfer copies per texture and reuse compression for PNG exports.

**Changed (task 1265, ADR 0226)**
- Open Texture copy below a material map to choose a Live Link format and long edge. JPEG needs explicit selection and opaque color. Choose PNG for transparency or data and EXR for floating-point lighting on supporting receivers.
- Set PNG effort or JPEG quality from 0 to 100. Use -1 for automatic settings. PNG effort also applies to generated maps, baked maps and packed metallic and roughness exports.

**Checked:** Focused Windows CPU image, codec and settings fixtures. Joined editor and receiver checks remain with the Hub.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Use Texture copy below a material map to set Live Link resolution, format and compression for that texture (round 1265).

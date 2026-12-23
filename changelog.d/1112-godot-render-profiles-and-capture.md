## 2026-12-22 (round 1112): Godot render profiles and camera evidence

**Asked:** Compare two views without replacing a local WorldEnvironment.

**Added (task 1112)**

- The Godot add-on exposes read-only Forward+, Mobile and Compatibility profiles. A local script can await Capture.export_frame(camera, context, directory) for an active, fixed-exposure mono camera in a clean viewport. A fresh directory receives image.png and manifest.json with pose, lens, native effects, quality and image digest.
- This is display evidence only. The caller freezes the scene and supplies identity and timing. Unverified effects and missing linear or depth data require separate checks.

**Checked:** Standalone grammar check and source inspection. Godot display, joined peer tests and stress measurements await the Hub.

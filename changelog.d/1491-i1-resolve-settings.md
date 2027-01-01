## 2026-12-28 (round 1491): Resolve export preferences per field

**Asked:** Let a platform limit a texture to 1K while keeping the shared format and compression.

**Added (task 1491, ADR 0223)**
- Resolve texture and lightmap fields separately across global defaults, project settings, the engine profile, shared asset settings and the selected platform. Clearing a field restores inheritance.

- Add a platform selector to Texture copy and use the selected project's target when preparing negotiated Live Link previews and final copies. Hold unapproved lossy copies and show actual dimensions, format and compression after the final frame queues.

- Reload Profiles in Live Link reads saved Hub changes without reconnecting. It retires pending texture copies and lets artists retry after repairing a damaged profile.

**Checked:** The base and joined patches passed applicability checks. The saved-profile test exercises the Hub reader through outgoing PNG encoding and decoding. Windows and Linux runs remain pending Hub integration.

<!-- README -->
after: MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
In Texture copy, choose Shared or a target platform to override individual Live Link texture settings. Use Reload Profiles in Live Link after changing Hub profiles in another window.

<!-- docs/ARCHITECTURE.md -->
after: | `src/texture/`: `ProceduralTexture`
| `export_preferences::resolve` (`src/image/export_preferences.cpp`) | Resolves each texture and lightmap field from global, project, engine, shared asset and platform settings without changing saved values (round 1491) | ADR 0223 |

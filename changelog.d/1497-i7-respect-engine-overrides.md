## 2026-12-28 (round 1497): Preserve manual engine import settings

**Asked:** Let artists choose automatic, enforced or export-only imports per project or asset.

**Added (task 1497, ADR 0211)**
- Plan compatible writes for managed textures and lightmaps. Automatic mode compares each field with the last successful engine readback. Enforce reapplies compatible settings and export only leaves engine settings untouched.
- Set project and texture import modes in the Texture copy inspector. Platform choices inherit the shared texture mode, then the project default.
- Connect final paired texture import directives to all four bridges. Preserve local settings during automatic updates and reapply compatible defaults on enforce.
- Signal export only explicitly to paired receivers that understand import modes. Leave the material binding unchanged, including an empty slot.

**Checked:** Nine offline Blender qualification tests passed. The Unreal wire fixture passed Clang C++17 syntax checks. Native bridge verification pending. The Hub still needs to register and run the import override tests with project settings and editor on Windows and Linux.

<!-- docs/ARCHITECTURE.md -->
after: | `src/texture/`: `ProceduralTexture`
| `import_overrides::plan`, `confirmed` (`src/image/import_overrides.cpp`) | Selects managed image settings to apply and records successful engine readbacks per field (round 1497) | ADR 0211 |

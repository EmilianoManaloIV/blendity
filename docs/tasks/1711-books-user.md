# 1711 Blendity 1.2.7 user documentation
- **Status:** in review
- **Authorization:** Owner requested both books and the project README for this release.
- **Requirements:** Discoverable, accurate documentation
- **Decisions:** No architecture changes
- **PR:** release documentation
## Goal
Bring the user material through 1.2.7. Give readers practical guidance for the Hub, linked Blockouts, decals and save-based Live Link including bridge limitations. Verify wording against code and remove contradictory obsolete instructions. No speculation.
## Scope
|Owner|Files|
|---|---|
|User author 1711|docs/book/user-guide.tex, docs/book/chapters/user/|
|Architecture author 1712|docs/book/architecture.tex, docs/book/chapters/arch/|
|Hub 1713|Shared chapters, generated assets and PDFs, README, changelog and shared documentation fold|
Each author owns the corresponding spec and changelog fragment.
## Acceptance
Correct 1.2.7 covers dated December 2026. Maintain historical references. Practical and current instructions, valid links, readable layout, matching published book names.
## Verification
Hub compiles both PDFs, checks the extracted text, rendered pages, validation scripts and release artifacts. Authors verify against code and cite paths and symbols in the spec.

## Outcome
User Guide sources in C:/bdwork/books127 on 910f429a1 cover the following verified workflows.

- Projects, favorites and verified migration copies follow src/editor/hub_projects_page.cpp (Projects::draw, migration_page) and src/editor/hub_newproject.cpp (Create and Open Project).
- The retired 2D tabs and commands follow ADR 0255, src/editor/modules.cpp (kModules), src/editor/editor_commands.cpp (retired_drawing_command) and src/editor/quick_menu.cpp (retired_wheel_mode). The guide retains 3D modeling, Board, texture painting and VR guidance.
- Blockout selection, preview, conflict highlighting, conversion and return to source follow src/editor/blockout_editor.cpp (blockout_menu_items), src/editor/blockout_review.cpp (Editable and Convert modes), src/editor/blockout_conversion.cpp (draw_blockout_pair) and the Snapping and joining Blockouts lesson in src/editor/lessons.cpp.
- Decal setup, wrapping, UV projection and fallback follow src/editor/editor.cpp (GameObject menu), src/editor/decal_ui.cpp (SurfaceDecal::reflect, change_settings and Inspector actions) and the Surface Decals lesson. The collider example follows Keep a doorway open in src/editor/lessons.cpp.
- Saved delivery and clip limits follow src/editor/livelink.cpp (use_saved_scene, clip_uses), src/editor/saved_link.h (include_auto), src/editor/livelink_window.cpp (Sync on save and Install a Bridge), src/editor/livelink_install.cpp (draw_bridge_install) and the Unity bridge Editor/LiveLinkProject.cs (PairSettings), NativeReferences.cs (PollReferences) and LiveLinkLightVolumes.cs (custom bake API).

The source audit confirmed matching braces and nested environments in all 13 User Guide files, both 1.2.7 cover labels, and removal of obsolete 2D authoring instructions. The Hub owns PDF compilation, rendered pages, references and hosted artifact checks.

Independent review approved the book and release page updates. Both PDFs compiled and 29 Windows documentation checks passed. See C:/bdwork/booktests1713.log and C:/bdwork/bib1713.log. The Unity package import paragraph was shortened after layout review.

# 1712 Blendity 1.2.7 arch documentation
- **Status:** in review
- **Authorization:** Owner requested both books and the project README for this release.
- **Requirements:** Discoverable, accurate documentation
- **Decisions:** No architecture changes
- **PR:** release documentation
## Goal
Bring the arch material through 1.2.7. Give readers practical guidance for the Hub, linked Blockouts, decals and save-based Live Link including bridge limitations. Verify wording against code and remove contradictory obsolete instructions. No speculation.
## Scope
|Owner|Files|
|---|---|
|User author 1711|docs/book/user-guide.tex, docs/book/chapters/user/|
|Architecture author 1712|docs/book/architecture.tex, docs/book/chapters/arch/, docs/book/diagrams/livelink.tex (Hub extension)|
|Hub 1713|Shared chapters, generated assets and PDFs, README, changelog and shared documentation fold|
Each author owns the corresponding spec and changelog fragment.
## Acceptance
Correct 1.2.7 covers dated December 2026. Maintain historical references. Practical and current instructions, valid links, readable layout, matching published book names.
## Verification
Hub compiles both PDFs, checks the extracted text, rendered pages, validation scripts and release artifacts. Authors verify against code and cite paths and symbols in the spec.

## Evidence
Updated the architecture cover, introduction, editor, scene, bridges, context, version, research and limits. The prior sequence diagram described a per-frame feed. It now follows eligible saves and paired reference returns.

- Startup follows src/app/startup_route.h (startup::route) and src/editor/hub_open.cpp (resolve_target, dispatch_installed).
- src/editor/modules.cpp retains retired window IDs. ADR 0255 and requirement R-15 preserve legacy art in Board and Sequencer.
- src/editor/blockout_review.cpp (Editor::build_blockout_review) and src/editor/blockout_conversion.cpp distinguish editable joins, linked conversions and shared boundary controls. ADR 0244 specifies the origin choice.
- ADRs 0251 and 0252 describe projection and attachment. src/editor/decal_ui.cpp, src/editor/decal_editor.cpp and src/image/decal_bake.cpp (separated) show the frozen patch, derived maps and endpoint check.
- src/editor/livelink.cpp (Link::use_saved_scene, Link::saved_revision, Link::tick, exclude_reference_routes, clip_uses) and src/editor/saved_link.h establish eligibility and scope. src/editor/reference_session.cpp handles saved references.
- bridges/unity/README.md, bridges/godot/README.md and bridges/unity/com.blendity.livelink/Editor/LiveLinkLightVolumes.cs cover destination bakes and the 3.0.1 atlas status check.

The Hub owns PDF compilation, rendering, release validation and review.

Independent review approved the book and release page updates. Both PDFs compiled and 29 Windows documentation checks passed. See C:/bdwork/booktests1713.log and C:/bdwork/bib1713.log. The Unity package import paragraph was shortened after layout review.

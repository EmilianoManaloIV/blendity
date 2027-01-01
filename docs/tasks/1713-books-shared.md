# 1713 Blendity 1.2.7 shared documentation
- **Status:** in review
- **Authorization:** Owner requested both books and the project README for this release.
- **Requirements:** Discoverable, accurate documentation
- **Decisions:** No architecture changes
- **PR:** release documentation
## Goal
Bring the shared material through 1.2.7. Give readers practical guidance for the Hub, linked Blockouts, decals and save-based Live Link including bridge limitations. Verify wording against code and remove contradictory obsolete instructions. No speculation.
## Scope
|Owner|Files|
|---|---|
|User author 1711|docs/book/user-guide.tex, docs/book/chapters/user/|
|Architecture author 1712|docs/book/architecture.tex, docs/book/chapters/arch/|
|Hub 1713|Shared chapters, deployment and layers diagrams, linked INSTALL and MANUAL corrections, generated assets and PDFs, README, changelog and shared documentation fold|
Each author owns the corresponding spec and changelog fragment.
## Acceptance
Correct 1.2.7 covers dated December 2026. Maintain historical references. Practical and current instructions, valid links, readable layout, matching published book names.
## Verification
Hub compiles both PDFs, checks the extracted text, rendered pages, validation scripts and release artifacts. Authors verify against code and cite paths and symbols in the spec.

## Evidence
The owner approved merging the documentation follow-up when green and tagging its merge for 1.2.7. The README uses the stable names in packaging/publish_release.sh sort_files. The Linux count comes from job 164438982645 in run 53102232643 (1,115,539 checks in 6,196 tests). The new-project steps match hub_projects_page.cpp and the decal entry points in editor.cpp and texture_window.cpp. The save boundary is in livelink_window.cpp. The Mac installer names its bundle in packaging/macos/make_dmg.sh. The File menu and Unity Scene picker use editor.cpp.

The WSL LuaLaTeX build produced an 81-page User Guide and 71-page Architecture and Engineering. Poppler checks included both covers, guide pages 8, 32 and 48, and architecture page 28. Both versions and all 185 citations validated. Windows Full passed 29 documentation checks (C:/bdwork/booktests1713.log). README preview had 65 links with no missing local targets. Hosted checks and release downloads remain pending.

Independent review approved the book and release page updates. Both PDFs compiled and 29 Windows documentation checks passed. See C:/bdwork/booktests1713.log and C:/bdwork/bib1713.log. The Unity package import paragraph was shortened after layout review.

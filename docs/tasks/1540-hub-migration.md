# 1540 — Migrate an older Blendity project
- Status in review
- Owner requested one-click Hub migration to 1.2.7 with automatic backup. Local only, no PR.
- R-01, R-07. ADR 0182, 0184.

Projects offers Migrate to 1.2.7 with folder selection, background work, result paths and explicit open. On a closed local project create a unique sibling folder. Copy every file and empty folder and verify bytes before conversion. Leave both source and backup immutable. Use the 1.2.7 reader for compatible scenes without lossy reserialization. Preserve Assets paths, materials, textures, scene lighting sidecars and unrelated files. Promote loose root scenes with their same-stem lighting directories under Assets/Scenes. Set current editor preference and entry scene in the converted copy, honoring existing valid entry. Reject links, unrecognized projects, invalid scenes, collisions and failed copies without publishing partial projects. No collection of assets outside the selected tree.

Test legacy and manifest layouts, preservation, failure paths and repeat migration. API in src/editor/hub_migration.h, bl::hub::migrate_project(const std::string &absolute_folder) returns MigrationResult with string project, backup, error. Empty project on failure.

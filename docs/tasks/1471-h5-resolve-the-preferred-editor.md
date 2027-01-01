# 1471: Resolve the preferred editor

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task H5 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0184 and ADR 0223
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Resolve the preferred editor as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for H5 is the behavior below. H2 and H8 supply validated folders. H4 supplies discovered editors. C3 stores preferred_version. H6 owns backup and installation. The Hub owns UI and launch wiring.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/hub_versions.h, src/core/hub_versions.cpp and tests/test_hub_versions.cpp, with shared registration coordinated by the hub.

## Acceptance criteria
1. Remember each project’s choice. Offer the original or a compatible installed version, allow cancel and avoid silent migration.
2. Preserve existing project data and unaffected behavior. Resolve and select without writes. Only remember an explicit choice, refusing concurrent settings changes.
3. Default to current for unset preferences and exact for installed preferences. When missing, recommend an available original installer and require an explicit selection. Conservatively offer newer stable patches within the same major.minor series. Signal a backup offer before switching versions.

4. Review repair 6. Preserve the exact project settings bytes when remembering 1.2.6. Use a separate C3 record under .blendity-hub for that choice and subsequent switches. Refuse legacy handoff and installer recommendations for projects carrying settings the old reader rejects. Test the actual artist126 reader and a template project.

5. Recheck issue 1. In src/editor/hub_newproject.cpp and .h, check the original release asynchronously for compatible missing versions from either Hub or direct opens. Distinguish available installer metadata from unknown availability and suppress incompatible offers. Preserve cancellation and compatible options. Cover the page in tests/test_hub_newproject.cpp.

## Tests and checks to run
Exercise two scratch projects, exact and unavailable versions, offline and released originals, cancel, malformed settings, stale settings and vanished executables in test_hub_versions. Hub schedules Windows and Linux runs with editor. No geometry stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1471-h5-resolve-the-preferred-editor.md

## Outcome
On base 5e67f8624, hub_versions::resolve reads the C3 Store, filters H4 entries and checks releases::installable plus releases::checksums for the original. Plan::select and Plan::requires_backup_offer support a cancellable H6 decision before Plan::remember writes through C3. Compatibility is an assumption limited to newer stable patches, with no downgrade or preview substitution for a saved preference.

Review repair 6 keeps preferences for legacy-readable projects in .blendity-hub/Blendity.settings using the same C3 serialization and project_files publisher. Existing extended projects keep inline preferences unless already using the separate record. Reject conflicting preference records and suppress legacy targets for extended settings. The 1.2.6 reader round trip, competing first choice and template gate are covered in test_hub_versions. Joined execution is pending.

Recheck 1. Inventory::check_original looks up the exact stable tag off the UI thread. Plan::check_releases requires matching platform installer and checksums. original_release skips incompatible offers and keeps offline choices cancellable. UI tests in test_hub_newproject.cpp cover direct scene dispatch, unavailable metadata and incompatible template settings. Native execution awaits the Hub.

The fragment audit passed with 471 fragments using py tools/dev/changelog.py check. Tests in tests/test_hub_versions.cpp await joined builds and independent review. Hub registration and H8/U3 dispatch including backup and cancel remain integration checks. No publication requested.

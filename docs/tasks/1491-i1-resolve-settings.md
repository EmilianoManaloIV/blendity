# 1491: Resolve settings

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task I1 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0223 (scoped artist settings)
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Resolve texture and lightmap export preferences independently from the current settings at each scope.

## Scope
- In scope for I1 is the behavior below. Dependencies include C3.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/image/export_preferences.h, src/image/export_preferences.cpp and tests/test_export_preferences.cpp. The Hub owns registration, UI and export call sites. C3 owns project storage.

Hub approved follow-up for the negotiated Live Link sender. Own src/editor/export_session.h and .cpp, tests/test_export_session.cpp and returns/I1-wiring.patch for livelink.cpp, livelink.h, livelink_window.cpp, editor.h, editor.cpp and panels.cpp. Include the C3 legacy payload bridge for settings reads and writes. U7 owns profiles, C3 project storage, I6 bake sender and adapters own native import readback. Preserve legacy PNG framing.

## Acceptance criteria
1. Apply global, project, engine and asset settings per field. A platform-specific resolution override must retain shared format and compression.
2. Apply nonempty values from global defaults, C3 project settings, selected engine profile, shared asset and exact platform in that order. Missing or unknown platforms use shared values. Keep empty fields unset if no scope provides them.
3. Preserve project and asset data across repeated reads, resets and platform switches. Keep explicit choices equal to inherited values.

4. Snapshot U7 profiles and C3 settings at revision changes. Resolve explicit legacy asset values, platform values and I2 fallbacks. Bind I3 permissions and use I4 on the sender worker for preview and final. Report I8 results and refuse unapproved loss. Preserve delivery fences.
5. Use the existing texture scope for Inspector platform overrides. Round-trip shared and platform IDs through the legacy and C3 stores.
6. Expose effective lightmap and import settings to I6 and I7 consumers. Leave native writes to verified adapters.

7. Verify the actual U7 profile reader with scratch Global and engine files through export_session::load, target and encode. Refresh after reset, keep users isolated and reject malformed records without partially updating the session. Provide returns/I1-verify.patch for the joined sender, Inspector and test registration gaps identified after the U7 test-engineer report. Hub owns applying it and refreshing sources.

8. Hub-approved repair of review finding 7. Offer explicit Reload Profiles in the running Live Link window and via the console. Re-read saved Hub profiles without closing the project or reconnecting, retire pending old revisions even on load failure, retry unchanged texture sources and recover after a damaged profile is repaired. Avoid per-frame filesystem reads. Provide a candidate-relative patch for src/editor/livelink.h, livelink.cpp, livelink_window.cpp, tests/test_export_session.cpp, the spec and fragment.

## Tests and checks to run
Test a Quest ceiling texture, independent lightmaps, project reset, explicit equal values, empty inputs and unknown platforms. Run export_preferences, project_settings and editor under Hub coordination on Windows and Linux. Check sender patch applicability, project and engine precedence, platform fallback, encoded dimensions, loss refusal and I7 manual preservation in export_session. Drive the reload button in a headless editor, change and reset a saved engine profile, reject damaged input and retry after repair. Check the delivery revision and retained connection. No geometry or timing changes require stress.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1491-i1-resolve-settings.md

## Outcome
Implemented export_preferences::resolve and three cases in test_export_preferences(). Compared the six keys with task 1461 src/core/project_settings.cpp and Store::get. The fragment passed py tools/dev/changelog.py check (471 fragments). Hub registration and joined Windows/Linux runs remain pending under C:/blab/p127/HUB.md. U7 and export callers must supply only explicit asset values.
Integration follow-up added export_session::load, asset_settings, effective, target and encode. The six-file C:/blab/p127/returns/I1-wiring.patch passed git apply --check --whitespace=error against 5e67f8624. The fragment still passes with its README line. test_export_session() adds three unrun cases for the persisted platform scope, worker output and I7 behavior. Hub must apply the patch and join C3, C6, U7 and I2-I8 before native verification. No loss confirmation UI or adapter readback verified. I6 still passes empty page preferences in BakeTransfer::prepare.

U7 review follow-up. The joined tree had U7 calls when rechecked, but its Link::Impl::queue_texture still used two arguments for the three-argument asset_settings. The Inspector selector and export_session tests were missing there. C:/blab/p127/returns/I1-verify.patch repairs these gaps for that joined snapshot. git -C ../verify apply --check --whitespace=error passed without editing verify. In src/editor/export_session.cpp lines 14-19 load reads Global and four separate engine stores via hub::read_preferences and hub::export_defaults. tests/test_export_session.cpp lines 11-67 add the fourth session case for real saved profiles through PNG decoding, reset, corruption and user isolation. No native execution under the Hub restriction. Apply the joined patch and run p127_export_session, p127_hub_settings, p127_export_preferences and editor.

Review finding 7. The candidate-relative I1-fix.patch adds Reload Profiles and the livelink reload-profiles command. Explicit reload advances texture_settings_revision_ and calls Link::texture_settings immediately, reusing pending-job cancellation, source recheck and the revision guard in Link::Impl::queue_texture checked by pump_transport. A failed reload blocks negotiated texture jobs until a successful reload. Already transmitted frames cannot be recalled. No background polling. The new test in test_export_session exercises the headless button, effective Unity target, reset, failed load, repair and stable port. Static patch applicability and fragment checks only. Hub run p127_export_session, p127_hub_settings, livelink, ll125 1083 and editor on Windows and Linux. No native test result yet.

# 1665 Paired recovery after a failed wall backup
- **Status:** in review
- **Authorization:** Owner requested stress testing and Live Link fixes.
## Acceptance
Determine why the paused 200-wall test fails after removing a damaged backup in linux-all.log and linux1663c.log. Verify complete new geometry and LOD, no premature deliveries, with diagnostics before altering pass criteria. Respect unchanged geometry suppression. No weakened expectations.
## Ownership
Hub handles scratch diagnostics in WSL. Test engineer owns tests/test_link_history_session.cpp for a verified test-only correction. Separate review before distribution.
## Saved revision extension
In the same 200-wall case additionally exercise use_saved_scene and saved_revision. When draining a bounded transport queue, each retry must be eligible for comparison on the next tick against the same saved revision even after the settle timer expired. No geometry from later live edits. No extra saves, atlas publishes or permanent polling. Hub owns src/editor/livelink.cpp plus changelog.d/1665-recovery.md. Test engineer owns both variants in tests/test_link_history_session.cpp.
## Diagnostic evidence
linux1665probe.log showed the continuous fixture at 181/200 by pump 400, then 200/200 by 437. linux1665extra.log with use_saved_scene and saved_revision showed 64/200 for pumps 200 through 900. The saved mode had consumed the settle timer while the worker paused. Link::Impl::pump_transport invalidated the next item without scheduling comparison. A one-shot retry flag now schedules comparison against the existing snapshot with no new publish or save event. Both variants verify nonempty changed bytes and the original LOD.
## Combined verification
Independent reviewer approved the revised implementation. Full and Lite passed 1,161 checks each including 831 in the paired fixtures. Linux linux1665c.log passed both variants and the two-client idle, UV2, late pairing and atlas tests. Worker recovery wakes an idle editor once. The last retry keeps it scheduled, and the pending atlas waits through that retry. One live wall was reverted after saving to check snapshot separation. No direct test yet combines a damaged backup and a pending atlas on the same peer. The earlier aggregate Linux run reported 36 failed assertions across 15 tests. Reruns target the failures, not a second full suite.

Seven Linux decal groups passed 10124 checks on the final revision, including keyboard access, real event workflows and curved sender updates. See local-build/verification/audit1650/decal_*-1665.log.

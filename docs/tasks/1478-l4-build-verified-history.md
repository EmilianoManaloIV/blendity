# 1478: Build verified history

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task L4 for local implementation and Hub approved L4-L7 Live Link and recovery integration
- **Requirements:** Q-03
- **Decisions:** Existing ADRs 0178, 0221 and 0230. No change to native asset identity or wire format.
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Build verified history as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for L4 is the behavior below. Dependencies include C4.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/link_history.h and .cpp, tests/test_link_history.cpp, this spec and matching fragment. Also own src/editor/history_session.h and .cpp, tests/test_link_history_session.cpp and a narrow shared wiring patch for the Hub. Hub owns registration and joined application.

## Acceptance criteria
1. Keep completed changes in a local cache outside imported asset folders. Repeated identical content adds no duplicate payload. Reject corrupt snapshots.
2. Preserve existing project data and unaffected behavior. Reject missing, altered or incomplete payloads without changing caller output. Reject conflicting replays.
3. Store only caller-confirmed C4 ChangeRecord values in a dedicated project cache. Verify bytes on reuse and restore, persist access order for L5 and retain shared payloads until their last entry expires. L5 owns retention and destination selection, L6 failure policy and L7 restore actions.

4. Integrate completed scoped Live Link source GLBs on the mesh worker with L5 distribution and retention and L6 backup refusal. Exclude previews. Expose the same path and validated L7 recovery visitor to U6. Report missing native transaction or UI providers without fabricating engine success.

5. Hub-authorized sender repair for review findings 1–3 and 5. Hold the full comparison batch on pause, guard all dependent levels, commit history only on accepted delivery, expose trusted engine storage and protect frozen revisions and configured counts. Include sender, settings, UI and retained regression tests in the candidate patch.

## Tests and checks to run
Run link_history, link_history_session and editor in scratch under Hub coordination with C4 present. Cover reopening, binary payloads, corruption, duplicate references, expiry and rejected import roots. No geometry or timed stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1478-l4-build-verified-history.md

## Outcome
Implemented LinkHistory in src/core/link_history.cpp on 5e67f8624. The caller selects a dedicated absolute project cache outside all import roots and serializes operations. The storage guard rejects Assets and Content path components. The C4 journal owns ordering of live changes. Historical rows do not modify that journal.

Static checks on 2026-12-28 passed with py tools/dev/changelog.py check. Inspected C4 ChangeRecord and L5 history_budget.cpp, L6 history_failure.cpp and L7 history_restore.cpp call sites. Hub registration and joined Windows/Linux execution of tests/test_link_history.cpp and editor remain pending under the resource schedule. No native results claimed.

Integration follow-up on the same base. src/editor/history_session.cpp Session::release retains the previous exact static source GLB in memory until changed, runs L5 distribution and trimming through L6, and exposes prompt/answer and deletion invalidation. history_session::bind supplies U6 RecoveryAccess through a synchronous host transaction. C:/blab/p127/returns/L4-wiring.patch passes git apply --check on L1 livelink.h/.cpp, L4 livelink_window.cpp and U6 hub_recovery.cpp separately. Tests in tests/test_link_history_session.cpp cover source backup, scoped recovery and stale prompt answers. Builds and native runs remain unscheduled.

The source export is not a native acknowledgement. The patch covers paired canonical level-zero static mesh sends. Native restore, engine cache discovery, authoritative frozen revisions and per-mesh limits, plus pause across other message types need host providers. Restore stays disabled without a real transaction. The Hub applies the patch and registers the tests on the joined candidate.

Repair candidate against the joined 5e67f8624 workspace. Review findings 1–3 and 5 supersede the initial sender design above. Session::prepare and Link::Impl::preflight now check the pending comparison together, retaining denied jobs through pause. Only accepted exact sends advance history. Levels and followers wait for their base, and cancelled tickets cannot replace the last accepted source. The worker persists placement pins under the local cache. Live Link exposes per-source counts. Link::history_engine_cache receives the dedicated path from L5 without recreating the session. This is socket queue acceptance, not a native checkpoint.

Retained tests/test_link_history_session.cpp coverage and added a 200-source pause case, a 200-wall socket case including LOD, supersession, engine cache changes, frozen retention and reopen. C:/blab/p127/returns/L4-fix.patch passes git apply --check --whitespace=error against the joined workspace. Build, native loopback and independent review await the Hub. L5 supplies the trusted cache selection caller separately.

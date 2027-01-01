# 1479: Budget and distribute history

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task L5 for local implementation
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Keep completed mesh backups within disk and artist limits and send optional recovery copies to the selected cache.

## Scope
- In scope for L5 is the behavior below. Dependencies include L4, C3.
- Exclude publication, deployment and unrelated changes.

## Likely files
- src/core/history_budget.h and .cpp, tests/test_history_budget.cpp and the round fragment. Hub owns registration and host calls.

## Acceptance criteria
1. Test low disk space, project budgets, per-mesh count limits, optional portable and engine copies. Evict least recently used eligible history first and preserve active or frozen data.
2. Count shared payloads once. Active stream revisions are outside limits. Frozen backups count but cannot be evicted. Report unsatisfied limits.
3. Apply stream count limits before global bytes, using L4 access order. Zero count disables retention for that mesh. Use C3 byte limits or an adaptive tenth of available plus reclaimable space above a 64 MiB reserve.
4. Store locally first. C3 project or engine mode adds one copy using L4. Report copy failure and keep the local backup. Repeated writes must be safe. Require distinct directories even when different cache objects or equivalent paths refer to the local folder. Report CopyFailed if directory identity cannot be established.

5. Live Link passes a locally chosen Unity, Godot or Unreal cache to the current history session before revision setup. Keep the folder in local preferences scoped by source project. Reject missing, ambiguous, redirected and imported cache paths. Only engine storage mode writes an engine copy.

## Tests and checks to run
Run history_budget and editor on Windows and Linux in scratch under Hub coordination. No geometry or UI stress applies.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1479-l5-budget-and-distribute-history.md

## Outcome
The host repair uses Editor::livelink_pref and the Live Link folder picker, Link::history_engine_cache from L4 and the existing project history_storage setting. Additional scratch coverage in test_history_budget checks engine cache locations and a Session replacement. Joined execution is pending.
Implemented trim_history and distribute_history in src/core/history_budget.cpp. Twelve tests in tests/test_history_budget.cpp cover the criteria, including unavailable storage and an unknown space reading.
The changelog check passed. A separate arithmetic model checked 69,984 small combinations of free, pinned, reclaimable and capped bytes. Native verification awaits Hub registration and a joined build with C3, C4 and L4. The L4 companion handles the session, free space, counts and pins. The L5 repair supplies the local engine destination. No release or publication requested.

Independent test repair for criterion 4 retains the copied-object test and adds a trailing-dot engine alias and a successful retry that survives local expiry. distribute_history now requires LinkHistory::distinct_cache after both stores so both directories exist. C:/blab/p127/returns/L5-L4.patch supplies the L4 method using cache_path and filesystem::equivalent, subject to Hub integration outside L5 ownership. git -C ../L4 apply --check passed. Native tests remain pending.

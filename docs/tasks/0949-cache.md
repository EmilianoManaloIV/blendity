# 0949: Reuse detached Auto Collider fits

- **Status:** in review
- **Authorization:** Owner approved 0932–0970 on 2026-12-21, dispatch row 0949.
- **Requirements:** R-01, R-02, R-08
- **Decisions:** ADR 0196
- **Implementation:** 0949 implementer
- **PR:** Pending Hub integration

## Goal
Reuse equivalent local collision previews across repeated objects while preserving independent edits.

## Scope
- In: Thread-safe, entry-bounded in-memory FitCache over 0932 snapshots and successful results.
- Out: Fitter calls (0958), registration (0966), persistent cache, editor and scheduling.

## Likely files
- src/scene/ac123/cache.h and cache.cpp
- tests/ac123/test_cache.cpp

## Acceptance criteria
1. Matching instances receive the cold result with current request and owner bindings. Changing input or returned nested data cannot mutate cached output.
2. Exact geometry including topology, modifier dependencies, effective options, transform, constraints, budgets and algorithm revision separate entries even on source collisions.
3. Reject failed, stale, manual or locked output and bypass previous compounds. Misses leave output unchanged.
4. Dirty faces invalidate overlapping source regions and unknown coverage conservatively. Empty dirty lists invalidate the source. Unrelated regions survive.
5. Hits refresh eviction order, replacement uses one slot, zero capacity disables storage and clear releases entries.
6. With protected input, refuse a Caution result without filling the cache. Accept a passing result for disjoint protected space, retain all key separation checks and recover the passing observation on a hit.

## Tests and checks to run
- Unit: Auto Collider cache filter, affected groups and editor on Windows and Linux via Hub, full CI per ADR 0134.
- Stress: Hub integrated repeated instances, editor and scene switching. No geometry kernel changes.

## Risks and edge cases
Source fingerprints may collide. Compare complete local records and require callers to encode all extra settings. Only detached validated fits qualify. Keep apply validation and cancellation at the consumer.

## Documentation to update
- changelog.d/0949-cache.md

## Outcome
Implemented against 0932. Independent test engineer added five tests. Clang C++17 syntax passed for cache and tests with producer headers combined in memory to avoid duplicate worktree math definitions. Template and input field inventory checked. Independent reviewer approved tree cdf1f85d (cache.cpp lines 58–143 and test_cache.cpp lines 53–195). Native group ac123_cache, joined 0958 cold versus warm comparisons, editor stress and CI remain pending.

Hub MSVC release follow-up on d12cdd20. Four tests passed. The fingerprint test failed at lines 92 and 122 (second/results.log lines 100–106). The updated 0932 check_apply requires Pass for protected input. Correct the synthetic fixture, explicitly assert refusal of Caution and retain the production guard. Hub rerun required.

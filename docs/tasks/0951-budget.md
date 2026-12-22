# 0951: Scene budget for Auto Colliders

- **Status:** in review
- **Authorization:** Owner approved 0932 through 0970 on 2026-12-21, Hub dispatch row 0951.
- **Requirements:** R-01, R-02, R-03, R-08
- **Decisions:** ADR 0196
- **Implementation:** project implementer
- **PR:** pending Hub integration

## Goal
Show how many shapes a preview needs and estimate simulation work across the scene. Protect locked edits and refuse unaffordable fits intact.

## Scope
- In scope are validated compound previews, independent limits, reservations and per-owner accounting.
- Editor wiring, fit selection, geometry, actual physics measurements and shared registration belong to other rounds.

## Likely files
- src/scene/ac123/budget.h and budget.cpp
- tests/ac123/test_budget.cpp

## Acceptance criteria
1. Count each part once. Estimate relative simulation units per sphere (1), box (2), capsule (3), hull (4 plus vertex and triangle counts). Double moving costs only. Include triggers.
2. Reserve locked costs across all owners first, even above either limit. Allocate remaining whole unlocked owner groups in ascending owner ID when both costs fit. Skip unaffordable groups. Return sorted owner records independent of input order.
3. Report full requested, reserved and positive scene overages per dimension. Admit only if both limits cover every part. Never mutate parts, padding or clearance. Empty and exact limits work.
4. Invalid compounds and duplicate owners fail closed without partial accounting. Maximum unsigned limits work.

## Tests and checks to run
- Unit tests for all criteria via run_ac123_budget_tests, then affected groups and editor on Windows and Linux and full CI through Hub per ADR 0134.
- No geometry changes or timed stress in this module.

## Risks and edge cases
Relative units do not predict frame time. Never subtract excess reservations from smaller unsigned caps or interpret partial allocations as geometry.

## Documentation to update
- changelog.d/0951-budget.md (ADR 0123)

## Outcome
The template and cost constants passed script checks. A separate Python reference model checked 46,875 allocation cases. The Hub handoff at C:/blab/p123/returns/0951.md includes the reference script. Independent review approved tree 08103bf2 with two documentation notes addressed here and in the architecture fragment. Six independent tests plus an all-locked regression await native execution and joined verification.

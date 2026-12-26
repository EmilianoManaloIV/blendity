# 1236: Interface system

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 081 belongs to interface.
- **Requirements:** R-01, R-02, R-07, Q-03 through Q-06
- **Decisions:** Extend ADR 0027 workspace presentation and ADR 0123 documentation. Record any new architectural decision before implementation.
- **Implementation:** interface worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Define Simple and Advanced modes, compact labels, progressive disclosure and a shared keyboard focus order. Keep critical warnings visible in both modes.

## Scope

Plan 081 covers interface system. Coordinate with 006 Settings. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/interface`, `tests/artist126/interface`, `stress/artist126/interface`, `tools/artist126/interface_checks`. Use only the relevant subset.

## Acceptance criteria

1. Define Simple and Advanced modes, compact labels, progressive disclosure and a shared keyboard focus order. Keep critical warnings visible in both modes.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

4. Implement and check a126_interface_controls. Exercise the v1 Control API in the interface sample. Check critical rows override hide, pins reveal advanced tools, disabled rows skip focus, reverse traversal wraps and stale focus recovers.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1236-interface-system.md with the relevant guide changes under ADR 0123.

## Outcome

Implemented Mode, Control, visibility and focus order in a126_interface_controls. Mode persistence and consumer checks require the joined Settings and editor paths.

Focused Clang C++17 syntax check passed. The grouped Windows CPU run passed 335 checks across 1236, 1237 and 1242 using the proposed native focus patch. Independent review and joined acceptance remain with the integration handoff.

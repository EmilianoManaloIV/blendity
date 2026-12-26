# 1159: Capability exchange

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 004 belongs to capabilities.
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Apply ADR 0211. Reuse ll125::parse_offer, check and matches. Record any new architectural decision before implementation.
- **Implementation:** capabilities worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

List geometry, texture, lighting, collision and recovery features per receiver. A 1.2.5 peer must report unsupported features before changes.

## Scope

Plan 004 covers capability exchange. The Hub integrates the editor and session call sites. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`src/editor/artist126/capabilities`, `tests/artist126/capabilities`, `stress/artist126/capabilities`, `tools/artist126/capabilities_checks`. Use only the relevant subset.

## Acceptance criteria

1. List geometry, texture, lighting, collision and recovery features per receiver. A 1.2.5 peer must report unsupported features before changes.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1159-capability-exchange.md with the relevant guide changes under ADR 0123.

## Outcome

The Hub receives the candidate revision and review evidence in the round 004 handoff.

## Approved implementation detail

Implement the capability catalog in `src/editor/artist126/capabilities/a126_capabilities_exchange.h` and its matching .cpp. The ADR 0211 hello stays within 511 bytes before LF and carries only explicitly supported keys. An example offer for an exact mesh and collision request is `1|unity-a|ready|geometry126=1,collision126=1`. Check transport and acknowledgement requirements separately. Include a deterministic per-offer listing of all nine names, version and decisions, usable by the existing Live Link status UI via Hub. Use version 1 of `geometry126`, `texture126`, `lighting126`, `collision126`, `recovery126`, `material126`, `hdr126`, `alpha126` and `volumes126`. Deny empty requests, invalid enums, stale or cross-peer bindings and partial support before dispatch. No new framing or persistent state. Verify fresh, partial, legacy, malformed, busy, incompatible and reconnect cases with four synthetic peers and preserve existing feature decisions. Use tests/artist126/capabilities/a126_capabilities_exchange.cpp and the Hub global entry. Hub owns status display, session wiring and joined builds. Run isolated CPU checks only.

## Implementation evidence

- `a126_capabilities_exchange.h` exposes the nine-row listing and enum-list and string-key preflight. The required version in each row is compared with the advertised version by `ll125::check`. A successful preflight also requires the offer's peer and the current binding to match the requested peer, scene and session.
- `tests/artist126/capabilities/a126_capabilities_exchange.cpp` exercises four synthetic receivers, 1.2.5 gates, malformed offers, wrong versions, compound requests and stale completion.
- Windows MSVC 14.51 and Clang 21 each passed 377 checks, including the independent 511-byte hello regression. Clang also accepted both proposed Hub integration hunks in syntax-only checks. The independent code reviewer approved this module. The Hub display proposal now distinguishes missing offers from version mismatches after review. Joined editor checks and the native receiver matrix remain pending.

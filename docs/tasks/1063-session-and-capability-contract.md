# 1063: Session and capability contract

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1063 at 439a18a3
- **Requirements:** R-05, R-06, R-10, R-11 (gate optional rendering, asset, camera and GI data independently), Q-03 through Q-06
- **Decisions:** ADR 0055, 0183, 0211
- **Implementation:** contract owner
- **PR:** Hub integration pending

## Goal
Keep a 1.2.4 bridge connected while a newer bridge receives only the operations it explicitly supports.

## Scope
- In scope are a bounded client hello parser, exact feature checks with reasons, and sender session binding.
- Transport, persistent IDs, permission to edit, bake selection and receiver adapters belong to their respective owners. No scene edits or undo entries.

## Likely files
- src/scene/ll125/ll125_protocol.{h,cpp}
- tests/ll125/test_1063.cpp

## Acceptance criteria
1. An unchanged legacy hello, silent peer and valid extended hello coexist without cross-peer state.
2. Missing, malformed, incompatible or unready offers deny new operations with an explanation. Reject ambiguous and truncated input.
3. Bind the advertised peer to sender scene and connection session. A replacement invalidates stale bindings.

## Tests and checks to run
Exercise mixed hellos, invalid input, readiness, version mismatch and reconnect with CPU fixtures. Hub runs joined Windows and Linux Live Link and editor tests, responsiveness stress and CI.

## Risks and edge cases
The server retains only the first 512 bytes. Bound work per hello and avoid per-frame parsing. A late offer must never inherit another connection's permissions.

## Documentation to update
ADR 0211 and changelog.d/1063-session-and-capability-contract.md.

## Outcome
Implemented against 439a18a3. Independent test engineer matched the 221-byte Unity legacy fixture to LiveLinkDiscovery.cs. PowerShell checked sample JSON, lengths and matching 1071/1091 announcements. Changelog validation passed. See Hub return 1063 for review and candidate revision. Native --group ll125_1063, Live Link, editor, stress, four-bridge and CI checks await Hub slots.

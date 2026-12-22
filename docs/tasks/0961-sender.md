# 0961 Live Link collider sender

- **Status:** in review
- **Authorization:** Owner approved 0932–0970 on 2026-12-21, Hub dispatch row 0961.
- **Requirements:** R-01, Q-01, Q-03, Q-04, 0961 in the Auto Colliders plan
- **Decisions:** ADR 0055, 0196 and 0203 (0935 wire contract)
- **Implementation:** assigned sender worker
- **PR:** Hub integration pending

## Goal
Send only changed owners after initial sync. Preserve openings and report when a receiver cannot confirm application.

## Scope
Negotiate per client, replay complete owner replacements and retirements, retain legacy singles and cc1. Engine application and new acknowledgements belong outside this round.

## Likely files
src/editor/livelink.cpp, src/editor/ac123/sender.h and sender.cpp, tests/ac123/test_sender.cpp and tests/test_livelink.cpp.

## Acceptance criteria
1. Mixed readers receive compatible snapshots. A late offer refreshes generated owners and reconnect starts a new stream.
2. Suppress identical updates. Remove before delete, preserve ordering across reuse, and detect stale, duplicate and conflicting replay evidence.
3. Retire stale or unsupported compounds without fallback geometry. Compare matching receiver evidence when present. Label queued sends unconfirmed.

## Tests and checks to run
Sender and Live Link tests plus editor on Windows and Linux through Hub, full CI per ADR 0134. No new geometry operator or stress section.

## Risks and edge cases
Queue ordering during comparison, partial negotiation, Undo, stale evaluation, switching to a single and ID reuse.

## Documentation to update
changelog.d/0961-sender.md.

## Outcome
Implemented per-connection sender state and integrated installed_compound from 0952. A nonempty dependency record is unavailable until there is a shared resolver. The current editor generates empty records. Legacy cc1 uses the validated source field. Receiver comparisons require an exact captured v2 record. The TCP server exposes only the initial offer.

The independent test engineer identified two transition issues. The sender now clears a single before a generated set and preserves retirement evidence across single replacement. Static checks covered the 0935 example streams for owners 868 and 42, producer declarations, test registration, source ordering and changelog edits. Hub still needs to build and run ac123_sender, livelink and editor on Windows and Linux and collect engine replay and CI evidence.

Review fixes preserve accepted cc1 whitespace and report diagnostic changes independently of payload deduplication. Moving sets retire with reason motion because Live Link lacks validated mass, inertia and remote body binding. Tests include invalid mass with a moving-capable offer.

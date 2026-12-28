# 1064: Persistent identity and ownership

- **Status:** in review
- **Authorization:** Owner-approved 1.2.5 contracts pass, dispatch 1064 at 439a18a37aaf1b1869e652c4be4fb89f9c56d363.
- **Requirements:** R-06 persistent links, R-05/R-10/R-11 renderer, camera and bake identity, Q-03 to Q-06 tests, bounded updates and reversible state
- **Decisions:** ADR 0055, 0178, 0183, 0212
- **Implementation:** planning task for cross-cutting architecture
- **PR:** Hub pending

## Goal
Keep both rooms linked to their own native overrides through duplication, rename, reparent, reopen and relink.

## Scope
- In: versioned keys, receiver ownership and revision checks, per-binding native override references, deletion and restore, persistent records.
- Out: issuing durable IDs in scene IO, peer negotiation, native file writes, Undo commands and sender integration.

## Likely files
- src/scene/ll125/ll125_identity.h and .cpp
- tests/ll125/test_1064.cpp

## Acceptance criteria
1. Two identically named rooms may share an asset. Duplicate with a fresh instance, rename, reparent and relink without crossing independent overrides.
2. Scope keys by scene and kind. Reject malformed tokens, foreign scene or owner, stale updates and conflicting replay without mutation. Exact repeats are harmless.
3. Reopen records including overrides and tombstones. Refuse corrupt or duplicate records atomically. Require explicit newer restoration after deletion.

## Tests and checks to run
- Unit: blendity_tests --group ll125_1064 and editor on Windows and Linux through Hub, full CI per ADR 0134.
- Stress: no geometry or per-frame change. Hub checks mixed peers, reconnect and native reopen.

## Risks and edge cases
Names, paths, transient indices and pointers cannot prove identity. Keep legacy peers on existing behavior. Undo requires a newer revision.

## Documentation to update
- changelog.d/1064-persistent-identity-and-ownership.md with architecture section and docs/decisions/0212-ll125-identity.md.

## Outcome
Implemented IdentityStore and v1 keys. A Python CPU check independently derived the two-room snapshot checksum 3818972842361552954 and checked the advertised binding and asset keys against C:/blab/p125/samples/1064.md and scene limits against samples/1063.md. The fragment passed py tools/dev/changelog.py check. See C:/blab/p125/returns/1064.md for independent evidence and candidate revision. Native checks require Hub scheduling and the joined 1123 test registration. No editor or receiver behavior claimed.

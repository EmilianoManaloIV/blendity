# 1289: Pair Unity Live Link with a saved project

- **Status:** integration
- **Authorization:** Hub wiring 1289, approved 005, 020–040, 049–056
- **Requirements:** R-06, R-11, Q-03 through Q-06
- **Implementation:** syncunity
- **PR:** Pending joined verification

## Goal

Pair one Unity scene to an explicit source project, branch and scene per ADR 0212.

## Scope

Unity package editor, ownership metadata and dedicated tests. Keep unpaired exact delivery. Verify ll125 and sync126 before edits. Gate previews and inventory separately.

## Acceptance criteria

Reject unsolicited, wrong-session, stale and wrong-owner revisions. Keep previews transient and preserve committed UV, materials and physics until exact replacement. Match maps by token, channel and native slot. Record complete inventories and protect omitted owners. Accept only explicit revisioned removal and restore, with local reversible archive opt-in. No purge or reverse deletion.

## Tests and checks to run

Exercise pairing, ordering, inventory, deletion and preview/final routing. Compile against Unity references, run offline replay and check metadata. Hub owns editor and rendered acceptance.

## Risks and edge cases

Do not infer authority from traffic, names or numeric aliases. Fail closed on ambiguous material routes, wrong scene, missing ownership or malformed revisions. Preserve legacy users.

## Documentation to update

changelog.d/1289-unity-sync.md and Hub handoff.

## Outcome

Independent testing and review completed. SyncCheck passed 78 offline checks, legacy replay read 70 frames and the native offer parser accepted the 494-byte hello. Roslyn compiled the package and focused test sources with the 1281 overlay using 2022.3.22f1 and 6000.6.7f1 references. The Hub owns runtime checks.

Pair an empty saved scene. The paired profile retains AC2, skins and volume groups and uses ordinary material records, PNG and static mesh frames. Optional ll125 modules with unscoped edits stay off. One transient Scene view overlay can be active. Local preferences record membership and revision barriers separately from scene saves. Automatic destination repair requires replay. Two-way falls back to a protected restore or whole-scene disconnect. No reverse deletion, permanent purge or atomic recovery receipt.

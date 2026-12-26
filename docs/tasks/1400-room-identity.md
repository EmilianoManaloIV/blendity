# 1400: Preserve Unity room observation IDs across editor APIs

- **Status:** in review
- **Authorization:** Hub 1400 follow-up to 1395
- **Decisions:** none
- **Implementation:** room1400
- **PR:** Hub integration pending

## Goal
Fix CS0619 in the separately staged room probe and the partial four-editor
probe. Keep the existing four-editor runtime pin. No product changes.

## Acceptance criteria
1. Record signed Int32 instance IDs on 2022 and unsigned EntityId values
   from 6000.5 onward in linked items, scene inventory and stair history.
   Do not change process, source or mesh ownership identity.
2. Reject malformed numeric evidence including floats and booleans. Keep
   full-width distinctions during deletion and fresh process comparisons.
3. Compile both staged probe layouts against installed Unity 2022.3.22f1
   and 6000.6.7f1 managed references. Run offline controls, document limits
   and obtain independent tests and review. No editor or GPU runs.

## Verification
Reproduced five obsolete API sites on 6000.6.7f1. Both staged probe
layouts now compile on both versions. Separate temporary compile checks
confirmed item, inventory and history widths. All 18 room, 11 four-lane
and 16 paired controls passed. Independent review approved. Compare
JsonUtility output with native IDs in the next authorized editor run.

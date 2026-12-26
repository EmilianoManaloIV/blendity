# 1398: Distinguish Unity default scripts during mesh recovery

- **Status:** in review
- **Authorization:** 1.2.6 Hub round 1398, Unity recovery
- **Decisions:** none
- **Implementation:** unity1398
- **PR:** Hub integration pending

## Evidence and scope
The first.log files under D:/blab/rooms126/pairunity5-normal:5383 and
pairunity5-comparison:5378 report owner 75 Unused rejection. Both replays
found ParticleSystemForceFieldInspector, a persistent dirty MonoScript at
Library/unity default resources with HideAndDontSave. The observation does
not prove absence of further blockers.

Limit edits to the Unity package Editor/LiveLinkRecovery.cs, paired Unity
PairProbe.cs and its README, tests/artist126/pairunity, spec and fragment.

## Acceptance
1. Continue scanning only for a dirty persistent object positively identified
   by exact UnityEditor.MonoScript type, exact HideAndDontSave flags and exact
   ordinal Unity default resource path. Names and instance IDs confer no trust.
   Reject other types, unknown paths, near matches, Assets and Packages.
2. Keep the probe replay and production decision aligned. Continue to block
   later dirty objects and references. Never clear dirty flags or change assets,
   inventory, dependency checks, retirement, restore or expiry authorization.
3. Exercise the actual scan offline with matching and hostile lookalikes,
   mixed order, unavailable metadata and later dependencies. Run paired and
   bundle tests, compile package and paired probe against 2022.3.22f1 and
   6000.6.7f1 references, check fragments and diff.

## Limits
No engine, broad builds or publication. A fresh Hub slot must verify real
Unity object state and full recovery. No geometry changes.

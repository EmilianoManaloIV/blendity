# 1395: Preserve Unity destruction identities across editor versions

- **Status:** in review
- **Authorization:** 1.2.6 Hub round 1395 on 14f72a932, paired destination removal
- **Decisions:** none
- **Implementation:** unity1395
- **PR:** Hub integration pending

## Scope
Apply only the unstaged EntityId hunks recorded in C:/blab/p126/returns/join1393.md
for LiveLinkCatalog.cs and LiveLinkClient.cs in the Unity package Editor folder,
and tools/artist126/hub/paired/unity/PairProbe.cs. Include a focused regression
in tests/artist126/pairunity and the round fragment. Exclude all Mansion and
other stack changes. Keep the receiver guards and evidence contract intact.

## Acceptance
1. Register owners, route hierarchy destruction and look up the original native
   identity using EntityId on UNITY_6000_5_OR_NEWER and signed int on older editors.
2. Preserve full numeric observed and expected IDs in the probe. Validate distinct
   values with identical low bits above the exact double range, a truncated
   observation, invalid numeric types and legacy negative IDs through paired tests.
3. Compile standalone package Runtime and Editor with and without PairProbe against
   2022.3.22f1 and 6000.6.7f1 references with matching defines. Separately check the
   staged RoomProbe for unrelated compatibility gaps. Run paired offline tests,
   fragment and whitespace checks. Report any remaining limitations.

## Boundaries
No native editor launches, heavy builds, deployment or publication. Native JSON
serialization and callback delivery require later Hub verification. No geometry changes.

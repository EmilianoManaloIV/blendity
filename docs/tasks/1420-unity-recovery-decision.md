# 1420: Capture Unity mesh recovery decisions and verify built-in resources

- **Status:** in review
- **Authorization:** Hub 1.2.6 assignment 1420
- **Decisions:** none
- **Implementation:** mesh1420
- **PR:** Hub integration pending

## Evidence and scope
C:/blab/p126/returns/pairunity7.md and both pairunity7 first.log records
prove an Unused rejection, followed by the same six replay findings. The
first object at the original decision was not logged. Both scratch package
locks identify built-in uGUI 1.0.0. EventSystem.cs and its metadata in both
caches match the installed Unity 2022.3.22f1 built-in package.

Scope covers Unity Editor/LiveLinkRecovery.cs, paired Unity PairProbe.cs and
README, tests/artist126/pairunity, this spec and fragment. No launches,
projects, broad builds, installation or publication. Hub runs native checks.

## Acceptance
1. Capture the exact Unused rejection branch in the original invocation,
   with offending object or path where applicable, before any later replay.
   Keep the bounded replay distinct. Reject even if later observations change.
2. Recognize verified built-in shader and editor texture resources, preserving
   earlier exact default checks. Treat EventSystem separately. Require exact
   built-in package provenance, identity, matching shipped bytes and metadata,
   clean importer and no other loaded dependencies. No broad package bypass.
3. Preserve dirty unknowns, project edits, loaded links, scene dependencies,
   importer/package and serialized references, import/retirement and expiry
   safeguards. Never clear dirty flags or accept on inspection failure.
4. Exercise the actual scans with the six records, near misses, changed or
   uncertain package state, concurrent blockers and original vs replay drift.
   Run paired and storage tests, both Unity reference compiles and diff and
   fragment checks. Geometry stress unrelated.

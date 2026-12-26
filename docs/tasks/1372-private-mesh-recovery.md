# 1372: Private mesh recovery checks

- **Status:** in review
- **Authorization:** Hub 1.2.6 assignment 1372, paired Unity 033-040 and 097
- **Decisions:** none
- **Implementation:** unity1372
- **PR:** Hub integration pending

## Scope
Investigate both pairunity4 failures at PairProbe.cs:427 on 80e27e631.
Only edit tools/artist126/hub/paired/unity, tests/artist126/pairunity,
this spec and the matching fragment. No production bridge edits or native runs.

## Acceptance
1. Call actual Retired, Imported and Unused for 75 in order and stop on first
   rejection or exception before packing or maintenance, both phases.
   Distinguish the authoritative result from any subsequent read-only diagnostic
   replay. Identify individual guards including catalog, transport, digests,
   loaded references, dirty persistent objects, dependency and file checks.
2. Check fixture assumptions against saved trials and receiver source. Report
   read-only/default asset context without ignoring blocked data or changing
   editor state to pass. Correct demonstrated probe defects only.
3. Preserve deletion evidence, protected choices, interrupted recovery, native
   restore, edited/shared protection, reverse and cancel checks. No retry to pass.
4. Add offline regression controls for ordering, failure behavior and diagnostic
   coverage. Document fresh Hub runs, evidence and limitations.

## Verification
Focused Python tests, offline Unity 2022 reference compilation, fragment and
diff checks. Geometry stress unrelated. Hub alone can verify loaded editor state.

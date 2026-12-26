# 1332: Unity paired room verification

- **Status:** in review
- **Authorization:** Hub assignment for approved Blendity 1.2.6 plan
- **Requirements:** 033–040, 097
- **Decisions:** none needed
- **Implementation:** pairunity
- **PR:** Hub integration pending

## Goal
Give Hub reproducible evidence from a saved Unity room using the production receiver and paired sender.

## Scope
Disposable native test tooling only. No product changes, editor execution, live project access or publication in this round.

## Likely files
tools/artist126/hub/paired/unity and tests/artist126/pairunity.

## Acceptance criteria
1. Stage only new scratch projects. Require local authorization for fixture mutations and isolate discovery. Reject stale runs and missing evidence.
2. Check complete inventory and native mesh identity, edited and shared assets, interrupted transfer and recovery, protected Restore and Unlink, confirmed reverse request and cancellation.
3. Verify persistence after editor restart. Document exact Hub procedure and limitations, including independent source authority.

## Tests and checks to run
Focused offline Windows staging and negative evidence tests, bridge API checks, changelog and diff checks. Hub owns native runs. No geometry stress applies.

## Risks and edge cases
No destructive action selected by network input. Reject wrong scopes, lost references and incomplete reloads. Do not enable expiry.

## Documentation to update
Tool README and changelog.d/1332-pairunity.md.

## Outcome
Nine offline tests passed, including staging, authority and proof rejection. Roslyn compiled the bridge and probes against Unity 2022.3.22f1 reference assemblies. Unity 6000.6.7f1 rejects existing instance ID APIs in LiveLinkClient, LiveLinkCatalog and LiveLinkWorld. See tools/artist126/hub/paired/unity/README.md. Hub owns the joined 1331 sender, licensed native runs, CI and publication. The reverse and recovery cases use local replay only.

# 1394: Check paired Unreal events at the correct recovery phase

- **Status:** in review
- **Authorization:** Hub assignment 1394 under 1.2.6 tasks 033â€“040 and 097
- **Requirements:** R-01, R-06, Q-03 through Q-06 (1335)
- **Decisions:** Existing ADR 0055 and 0086 protections apply. No new product decision.
- **Implementation:** ue1394 integration with independent test and review
- **PR:** pending Hub integration

## Goal
Diagnose the pairue3 failure at tick 406 and verify the event transition independently of
inventory revision. Identify the failed phase in a future disposable trial.

## Scope
Only the staged 1335 probe, offline controls and trial documentation. Preserve product code,
authorization, isolated launch, ready, actor, evidence and replay gates. No build or native run here
except focused, dependency-free CPU checks.

## Likely files
- tools/artist126/hub/paired/unreal/Pair1335.inl and README.md
- tests/artist126/pairunreal/test_pairunreal.py

## Acceptance criteria
1. Require event zero on both ready checkpoints, including the observed revision 5 to 10
   replay. Reject premature increments. Protected refusal and first confirmation must not
   change the checkpoint. Require event one after confirmed request, cancellation and cold load.
2. Name the failed phase, distinguish first and replay checks, and expose observed catalog
   epoch and event without exposing the approval token. Never convert failure to success.
3. Retain strict sender, owner, reverse/cancel, Unlink, reload and evidence assertions.
   Document the observed failure limits and a fresh gated retry.

## Tests and checks to run
Run paired Unreal offline controls, focused event regression, fragment and diff checks.
No geometry or stress workload changes. Native UE compilation and paired replay require Hub.

## Risks and edge cases
The old combined guard obscured the first failing predicate. A saved checkpoint alone does
not establish successful replay, matching session, retained actor identity or cancellation.

## Documentation to update
Paired Unreal procedure and changelog.d/1394-paired-events.md. No user-facing change.

## Outcome
The pairue3 Lobby.log at lines 1942–1947 shows first ready revision 5 and local Restore.
The retained catalog seal matched. A focused Clang C++17 check using LinkCatalogWire.h
loaded epoch 10, event 0, ten users and three copies. The previous predicate rejected it.
The corrected check accepted zero and rejected premature one. A temporary harness exercised
the probe with the receiver Request and Revalidate bodies and synthetic actor, session and
storage adapters. It confirmed event one and cancellation. Event two was refused.
See Hub returns/ue1394.md for independent checks, review and final revision. The first
failed predicate in the old run remains unknown. Fresh UE compilation, live and cold
verification remain pending under a new Hub grant.

# 1303: Reject nonfinite Light Volume rotations in Windows release builds

- **Status:** in review
- **Authorization:** 1.2.6 Hub integration, win4 probes regression
- **Requirements:** R-05, R-11, Q-03 through Q-06
- **Decisions:** ADR 0097. Preserve native bake format and transfer policy.
- **Implementation:** fixprobes
- **PR:** Hub integration pending

## Goal

Prevent a malformed rotation from authorizing a completed VRChat Light Volume bake or replacing a valid remote copy. Win4 accepted matching NaN inputs at a126_probes_test_1201.cpp line 161.

## Acceptance

- In src/editor/artist126/probes/a126_probes_1201.cpp reject any nonfinite component in either quaternion before proof issuance or transfer, including matching invalid inputs under MSVC fast floating point.
- Preserve finite unit rotations, equivalent opposite signs, the existing length tolerance, placement and payload checks and legacy loading.
- Extend tests/artist126/probes/a126_probes_test_1201.cpp without removing any checks. Exercise the production proof path with a focused CPU release harness where feasible. Hub reruns the full native group.

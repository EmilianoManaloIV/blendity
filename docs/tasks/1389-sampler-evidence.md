# 1389: Preserve sampler seed semantics in Mansion visual evidence

- **Status:** approved by Hub for #555, base 83b11b1ad
- **Requirements:** R-05, R-10, R-11
- **Decisions:** ADR 0216
- **Implementation:** 1132, diagnostic visual tooling
- **PR:** #555 via Hub

## Goal
Express the different applied samplers observed in visual50df without fabricating a shared seed or treating a valid policy as parity.

## Scope and likely files
Python visual schema, frozen audit and offline measurement in tools/ll125/visual, tests, usage and fragment. Preserve Look v1, transaction wire, editor, native acceptance rules, previous evidence and sealed stages. No engine or build runs.

## Acceptance criteria
1. Add a versioned sampler comparison for the observed Mansion Mono center1-ev0-v1 path and Unity URP raster. Record explicit algorithm, one sample, seed applicability and value per side. Only the pinned raster permits explicit null. Unknown, missing, coerced, contradictory or out-of-policy controls must fail closed.
2. Bind this evidence to validated transactions in each new audit and measured diagnostic. Preserve v1 replay and strict shared-seed comparisons. Never turn diagnostic data into a locked pair, review, calibration or pass. Keep measured failures and outstanding review visible.
3. Exercise both ticks, fresh runs and malformed controls, document how to verify the result and remaining limitations.

## Checks and risks
Run focused visual, pilot and qualification CPU tests and replay private 50df evidence read-only. Independent test then review. No stress changes. Unknown is distinct from inapplicable. Future native policy and human review require separate evidence.

## Outcome and evidence
- In review. Frozen control audit v2 and the measured diagnostic carry distinct per-side sampler evidence. Use version=1 for legacy audit replay. Look v1 remains strict. No native API or capture producer changes.
- CPU discovery passed 54 visual checks, 8 pilot, 12 qualification, one 1370 observation check and four independent 1389 tests. Read-only replay of the three completed 50df runs at both ticks reproduced each archived v1 report and every unchanged v2 field. All six sampler records passed, all reports stayed blocked.
- Independent review found a contradictory seed_state could enter a v1 pair at the pair or side level. Added guards and regressions. All 11 visual.py and four independent tests passed again. Reviewer verified both sides and outputs, restored valid v1 review, checked 218 fragments and approved.
- Native Look lock, shader consumption, scene observations, human review and fresh joined checks remain open.

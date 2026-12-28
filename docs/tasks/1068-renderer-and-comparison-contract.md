# 1068: Renderer and comparison contract

- **Status:** in review
- **Authorization:** owner-approved 1.2.5 plan, Hub brief 1068 at 439a18a3
- **Requirements:** R-05 camera and colour, R-10 ordered filters, R-11 lighting, Q-03 tests. No file import (R-06), edits (Q-05) or rendering jobs (Q-04, Q-06).
- **Decisions:** ADR 0216, alongside ADR 0055
- **Implementation:** contract planning task
- **PR:** Hub integration pending

## Goal
Distinguish matched capture settings from differences that invalidate a cross-renderer comparison.

## Scope
- In scope are versioned, bounded CPU metadata checks and conservative profile policies.
- Capture, pixels, transport, persistence and editor changes belong to consumers. Leave old peers and local overrides untouched.

## Likely files
- src/scene/ll125/ll125_look.h and .cpp
- tests/ll125/test_1068.cpp

## Acceptance criteria
1. Permit matching metadata across renderer profiles. Reject missing, invalid or unknown inputs, changed scene/revision, clock/frame, crop, camera projection or pose, planes, eye, output, exposure, view, ordered filters or sampling settings.
2. Identify all eleven destination profiles and give explicit routing and fallback for each of thirteen features. Unknown capabilities confer no support.
3. A corrected copy matches again. No persistent state. Existing affected groups remain green on the joined candidate.

## Tests and checks to run
Independent CPU fixtures covering each mismatch, malformed inputs, recovery and profile matrix. Hub runs registered group and affected Live Link and editor suites on Windows and Linux, editor stress and CI per ADR 0134.

## Risks and edge cases
Exact comparisons may reject rounded inputs. Require canonical settings and captured evidence. Compatibility alone says nothing about pixel error.

## Documentation to update
ADR 0216 and changelog.d/1068-renderer-and-comparison-contract.md with architecture row.

## Outcome
Implemented after dispatch approval. Independent test engineering added five cases in tests/ll125/test_1068.cpp and checked 156 route entries against the source. Source checks covered 27 comparison fields. The changelog check passed. Independent review and commit evidence go to the Hub return. Native execution, joined regressions and CI remain pending Hub slots.

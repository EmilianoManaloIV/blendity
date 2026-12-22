# 0957: Batch editing

- **Status:** approved
- **Authorization:** Owner approved 0932–0970 on 2026-12-21, Hub dispatch 0957.
- **Requirements:** Q-05, R-01, R-02
- **Decisions:** ADRs 0196 and 0202
- **Implementation:** assigned task worker
- **PR:** Hub stack pending

## Goal
Inspect many detached collider previews, isolate failures and apply a chosen subset together.

## Scope
- In scope are batch state, fit cost totals, failure filter, opt-in refit and transaction boundary.
- Controller wiring and editor history belong to 0959, rendering to 0956 and job execution to 0950.

## Likely files
- src/editor/ac123/batch.h and batch.cpp
- tests/ac123/test_batch.cpp

## Acceptance criteria
1. Mixed results retain diagnostics and report ready and selected cost without counting failed fits.
2. Auto-refit starts off. Only explicitly selected ready owners enter one undoable transaction.
3. Cancellation, duplicate owners, empty selection and stale chosen inputs cannot cause partial writes.
4. Existing editor checks remain green.

## Tests and checks to run
Hub runs ac123_batch and editor on Windows and Linux, editor stress and CI. Check a 100-owner preview, cancellation, partial selection and Undo.

## Risks and edge cases
Owner reuse, source changes, overflowing totals and retries after refused publication.

## Documentation to update
changelog.d/0957-batch.md

## Outcome
Batch model implemented with full-token revalidation and a single commit callback. Stale inputs clear the selection for an explicit retry. Native test execution, controller publication and joined checks await Hub verification.

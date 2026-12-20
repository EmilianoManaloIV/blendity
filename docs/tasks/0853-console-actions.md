# 0853: Console actions and job outcomes

- **Status:** in review
- **Authorization:** Owner-approved editor usability plan via Hub
- **Requirements:** R-01, R-07, U-03
- **Decisions:** ADR 0192 and ADR 0193
- **Implementation:** Assigned editor worker with independent Hub verification
- **PR:** Pending Hub integration

## Goal
Find an earlier remedy after the notification expires. Recognize a cancelled, failed or displaced operation without accidentally acting on another object or job.

## Scope
- In scope are Console, refusal notifications and job tray history. Mesh operations report their exact outcome from their owner. Other workers contribute observed endings without a claim of success.
- Exclude persistent logs of actions, arbitrary command replay, bypasses of confirmations and a separate notification window.

## Likely files
- src/editor/editor.h, editor.cpp, toasts.cpp, job_tray.cpp and panels.cpp
- tests/test_editor.cpp and changelog.d/0853-console-actions.md

## Acceptance criteria
1. The existing Console retains a bounded per-editor session history. Use only safe display categories and action references. Exclude paths, secrets, user names, object names, raw messages, job payloads and free-form commands.
2. Check the originating project, scene, selection, target revision, access and applicable job instance before presenting and again on deferred use. Replaced, deleted or stale targets cannot dispatch. Preserve command owners and their confirmations.
3. Exercise success, cancellation, error and supersession. A missing worker alone does not imply successful application.
4. Retain normal Console filters, log messages, command entry, transient toast dismissal and tray cancellation.

## Tests and checks to run
- Hub runs 0853, editor, hci and job regressions on Windows and Linux, editor stress and CI per ADR 0134. Static checks in this assignment.
- Exercise project change, revoked access, stale deferred clicks, replacement and deletion, job cancellation and duplicate notices.

## Risks and edge cases
Identical text on different targets, partial tray observations, replacement with reused IDs and keyboard or pointer input while rows move.

## Documentation to update
- ADR 0193 and the README and usability entries in the task fragment. Hub owns decision index.

## Outcome
Implemented in the assigned checkout. Whitespace checks and the changelog check passed (13 applicable fragments).

## Using Console actions
Open Window > Console > Actions or click a running job's progress bar. The newest item is first. Run uses the existing command and any normal confirmation. Closed means that the action has expired or was already used. Check your selection and access, then try the original control. Log returns to the ordinary Console. Clear in Actions discards the session list. Closing a notification does not clear the list.

The list holds at most 64 entries. It stores fixed descriptions, never private arguments. A Unity re-open involving a file path requires reopening from the original controls. Mesh operations show the actual result. Ended means only that the tray stopped tracking a job. Check the normal log for its details.

## Source evidence
- src/editor/toasts.cpp implements remember_action, notice_ready and notice_request. The literal catalogue excludes path commands. The deferred callback looks up its session ID and repeats validation before dispatch. Selection identity includes secondary mesh versions. A pinned Inspector cannot offer a Blockout bake for another selected object (panels.cpp, refuse_apply_on_blockout).
- src/editor/editor.cpp records the source in mesh_job_start and the terminal result in mesh_job_poll. src/editor/job_tray.cpp records other observed endings in jobs_end.
- src/editor/panels.cpp draws the session list in draw_console and draw_notices. tests/test_editor.cpp NoticeTests covers the UI, reference invalidation and terminal owner branch. Job completion fixtures supply deterministic worker output at the production poll boundary.

### Joined verification

Console action tests covered rejection after target changes, bounded history, mesh job outcomes and switching from Actions back to Log on a notification click. Reopening a Unity file remains manual.

Independent source review approved the corrected changes. See [0849](0849-personal-guidance.md#joined-verification) for the platform totals, test order and stress results.

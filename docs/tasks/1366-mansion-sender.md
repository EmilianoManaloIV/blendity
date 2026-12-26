# 1366: Frozen Mansion sender

- **Status:** in review (approved for dispatch by Hub)
- **Authorization:** Hub dispatch for Blendity 1.2.5 on 214db0f36.
- **Requirements:** R-05, C-04
- **Decisions:** ADR 0055, 0134. Local diagnostics only.
- **Implementation:** sender1366
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Bind the existing native reference save to a live Unity peer at static mono Mansion
ticks 0 and 66. Archived 1132 shots had zero clocks and disconnected replay.

## Scope
Headless explicit scratch opt-in, one editor and one connection. Use the 1365
transaction and 1368 sampling controls. No wire changes, remote commands or parity credit.

## Likely files

| Owner | Files | Overlap |
| --- | --- | --- |
| sender1366 | src/app/main.cpp, src/app/mansion_capture.h, src/editor/editor.h, src/editor/livelink.h and .cpp, src/editor/render_view.cpp, src/editor/ll125/mansion_sender.h, tests/test_livelink.cpp, task and fragment | 1368 owns sampling. 1366 selects the run and checks save success. 1371 drives headless. |

## Acceptance criteria
1. Verify static owners and retained bake, change west wall between shots, evaluate
   both clocks and bind the real camera, session, scene revision and sequence.
2. Freeze through readiness, save and completion. Verify measured settings, hashes
   and peer receipts. Reject stale, changed, disconnected or timed out transactions.
3. Limit files to fresh trusted scratch. Thaw on every exit. Leave ordinary runs unchanged.

## Tests and checks to run
Focused CPU case checks and translation unit syntax here. Hub runs joined Windows
and Linux livelink and editor groups, full suites, CI and authorized live runs.

## Risks and edge cases
A drained send queue alone cannot establish Unity application. Require matching ready
and completion. Unsupported scenes, temporal inputs and missing renderer evidence fail closed.

## Documentation to update
The changelog fragment includes an architecture row. See the 1365 transaction contract.

## Outcome
The pilot supplies an absolute BLENDITY_MANSION_RUN directly under BLENDITY_PROJECT,
empty 0 and 66 directories, distinct BLENDITY_REFERENCE_ID and BLENDITY_REFERENCE_ID_66,
and BLENDITY_REFERENCE_SAMPLING=center-v1. The opt-in headless process runs the pilot
commands through Live Link start, then owns both saves and exits. No extra UI frames
or screenshot. The trusted local filesystem must support atomic hard link publication.
The static fixture has no animated components or filters. The completed job supplies
the clock for shader_time_us. This does not exercise animated shader execution.

Independent tests passed 36 extracted CPU checks. Removing state, clock and freshness
checks caused three expected failures. Independent review found two gaps, corrected by
checking the native save digest and revalidating images and receipts through ACK and
run completion. Joined 1365 and 1368 dependencies, live readiness, retained bake,
wall edit, abort and recovery, native suites and release verification remain with Hub.

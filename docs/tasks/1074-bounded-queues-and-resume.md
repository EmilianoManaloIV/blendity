# 1074: Bounded queues and resume

- **Status:** approved for dispatch
- **Authorization:** Owner approved 1.2.5 plan, Hub brief 1074 on 439a18a3.
- **Requirements:** R-05, R-11 rendering and GI payloads, Q-03 unit coverage, Q-04 and Q-06 responsive transfers. No file format, camera filter or scene edits (R-06, R-10, Q-05).
- **Decisions:** ADR 0001, 0123, 0134 and planned 0211 session negotiation
- **Implementation:** planning task, cross-cutting sender transport
- **PR:** Hub integration pending

## Goal
Keep interactive traffic moving during large transfers and expose only complete updates.

## Scope
- In: per-peer bounded staging, chunk compression, retry, cancellation and socket queue accounting.
- Out: sender dispatch, native receiver adapters, scene ownership and durable storage.

## Likely files
- src/editor/ll125/ll125_transport.{cpp,h}, src/core/net_server.{cpp,h}
- tests/ll125/test_1074.cpp

## Acceptance criteria
1. Interrupt after 10, 50 and 99 percent, resume matching staged bytes and deliver exactly the complete revision. Reject mismatched identities, sessions, offsets and invalid encodings.
2. Prioritize interactive updates between chunks, replace pending older revisions and compress only when smaller. Legacy peers retain existing framing.
3. Bound payload bytes and job counts including replacements. Backpressure retains unsent work. Cancellation frees all jobs.

## Tests and checks to run
- Unit group ll125_1074 and existing network groups on joined Windows and Linux builds, full CI and macOS via Hub.
- Hub editor and responsiveness stress, mixed peer reconnect and 50 ms frame measurement per checks.md.

## Risks and edge cases
A queued socket frame is not proof of delivery. Resume requires receiver evidence and a fresh binding on reconnect. Revalidate owner and revision before application.

## Documentation to update
- changelog.d/1074-bounded-queues-and-resume.md with architecture section.

## Outcome
Independent test engineer /root/tests supplied four cases in tests/ll125/test_1074.cpp.
Independent /root/review confirmed corrected relative includes and no remaining blockers
in tree 84a73ce86030bd16db34501164f33b8eddd92ad2. CPU reference vectors
(100 alternating 1000-byte chunks, CRC32 3325402350) passed three interruption
points and corruption rejection. The changelog check passed 87 fragments.
Hub native group, mixed peers, editor stress and CI remain pending. Resume requires
retained receiver evidence. Restart session-bound inner messages on reconnect.

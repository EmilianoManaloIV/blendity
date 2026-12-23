# 1115 Blender receiver integration

- **Status** approved for dispatch
- **Authorization** owner 1.2.5 plan, Hub dispatch on 439a18a3
- **Requirements** R-05, R-06, R-10, R-11 preserve receiver routes for rendering, assets, camera effects and GI. Q-03 through Q-06 cover tests, bounded work and undo safety.
- **Decisions** ADR 0134, 0123 and 1063 protocol contract
- **Implementation** implementer
- **PR** Hub owns integration

## Goal
Resume a live mirror safely after Edit Mode and isolate Blender scenes across reconnects.

## Scope
Negotiate installed handlers, validate session and chunk delivery, protect local collections and defer application. Feature conversion and packaging belong to adjacent tasks.

## Likely files
Blender add-on __init__.py, discovery.py, stream.py, apply.py and tools/ll125/tests/1115.

## Acceptance criteria
1. Old senders work. Reject wrong sessions and corrupt transfers.
2. Queue in wire order during editing and resume in Object Mode without changing unrelated selection.
3. Reconnect and reopen reuse owned content only. Undo and file change invalidate stale handles.

## Tests and checks to run
Python protocol and simulated scene checks. Hub runs two files with reconnect mid-edit, undo, reload, live senders, stress and CI.

## Risks and edge cases
Shared datablocks, linked scenes, duplicate names, stale undo pointers, missing optional modules and partial records.

## Documentation to update
changelog.d/1115-blender-receiver-integration.md

## Outcome
Thirteen Python CPU checks passed on Windows, including independent test-engineer replay, mock Edit Mode and undo, shared data and handler isolation. Run py -B -m unittest discover -s tools/ll125/tests/1115 -v. The legacy fixture decoded 70 messages with no remainder. Hub runs blender_probe.py in an isolated background editor and verifies real undo, live traffic, joined modules, performance and CI. No outbound proposals over the one-way connection.

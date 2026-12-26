# 1261: Connect the mesh, transport and lighting senders

- **Status:** in progress
- **Authorization:** Wiring approved 017–024 and 041–048
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Preserve legacy senders and receivers until both peers negotiate features.
- **Implementation:** Hub
- **PR:** Pending verification

## Goal

Combine the Live Link editor tick and sender changes for geometry, transport and lighting.

## Scope

Merge the mesh, transport and lighting integration requests. Include deletion cancellation if compatible. Leave unnegotiated previews disabled. Keep receiver code separate.

## Likely files

src/editor/livelink.cpp, livelink.h, livelink_window.cpp and focused tests. Hub coordinates editor.h and editor.cpp separately.

## Acceptance criteria

Preserve accurate final geometry on edit completion. Never send proxies to legacy receivers. Honor protected lighting. A removed object must not be resurrected by pending work.

## Tests and checks to run

Check joined translation units, Live Link suite, edit cancellation, delayed work and reconnect in isolated projects.

## Risks and edge cases

Test session changes, missing capabilities, stale texture completions, out of order revisions and undo.

## Documentation to update

changelog.d/1261-link-senders.md

## Outcome

The sender and window passed isolated Clang C++17 syntax checks using the producer headers and combined editor declarations in D:/blab/p126/scratch1261. Runtime and four-editor acceptance remain pending. Test tests/test_livelink.cpp with the worker paused, deletion and a late client. Check release after a position-only edit, cancellation, Undo, Redo and an Engine override while a previous atlas is queued. A production revision allocator and receiver negotiation must both be connected before enabling display previews.

Shared wiring includes editor.cpp undo and redo events, editor.h state, ll125/ll125_session.cpp preflight and probe dispatch and ll125_bake_adapter.cpp/.h page transfer. The probes team owns the cancellation check in lighting.cpp.
Independent testing identified bypasses for rig release, stale deformation, manual bake timing and protected clears. Updated guards, suspended revoked pending transfers, and revalidated lighting after policy commits. Review confirmed Engine overrides now suppress cached probe samples. Six joined translation units passed Windows Clang syntax with header overlays. Receiver behavior and interaction remain unverified.

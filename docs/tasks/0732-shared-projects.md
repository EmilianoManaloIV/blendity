# 0732: Integrate shared projects into the editor

- **Status:** in review
- **Authorization:** owner approved the shared-project plan and requested implementation with the available weekly allowance.
- **Requirements:** R-01, Q-05, Q-06
- **Decisions:** ADR 0167
- **Implementation:** Hub integration with independent store, transport and scene-codec workstreams.
- **PR:** [#536](https://github.com/EmilianoManaloIV/blendity/pull/536).

## Goal

Host or join a peer-shared project, edit the same or different scenes, and keep local changes recoverable when peers disconnect.

## Scope

- LAN and internet joins, invite approval, same-scene and cross-scene editing, replica history, in-app conflict resolution, shared notes, labels and pins.
- No public service deployment, owner asset access, or changes to the existing Live Link protocol.

## Likely files

- Collaboration session state, integration and panel in the editor, and focused session and editor tests.
- Tasks 0733–0735 own the revision store, transport and scene codec, respectively.

## Acceptance criteria

1. Three peers join from Windows, macOS and Linux. Changes to different objects and scenes converge. Competing live edits respect resource leases. Recovery preserves local edits after a host leaves.
2. Reconnection from a shared base merges disjoint edits and displays conflicts with recoverable originals. Test edits, deletion, hierarchies, assets, labels, notes and pins.
3. LAN joining and an internet relay connection authenticate invited peers, bound transfers and reject malformed input. Scratch applications and the dependency-free build remain usable.
4. Record mixed-platform functional evidence and the wired-LAN small-edit test under the approved two-core and 8 GiB profile. The target is p95 below 150 ms after initial sync.

## Tests and checks to run

- Focused store, transport, scene and editor collaboration tests. Run affected groups and editor on Windows and Linux, then the full CI suite per ADR 0134.
- Use separate scratch projects for every peer. Measure idle, edited and asset transfer workloads in an exclusive timing window.

## Risks and edge cases

Dropped and replayed messages, expired leases, renamed and deleted resources, interrupted storage writes, divergent hosts, unreadable dependencies and shared resources that cannot safely be edited in isolation.

## Documentation to update

ADR 0167, this spec, the collaboration guide and the 0732 changelog fragment.

## Outcome

The initial integration base is [PR 535](https://github.com/EmilianoManaloIV/blendity/pull/535). The joined Windows and Linux editors each passed all 738 collaboration checks, including repeated edits, two peers changing separate objects, stale note refusal, a byte-exact attachment, and autosave isolation. Both quick operations stress runs passed. The Windows executable rendered the Collaboration panel after publishing a fresh scene. Focused Linux peer and store checks passed 247 assertions, including late join, three-peer conflict handling, and interrupted draft recovery.

Production Windows and WSL Linux transports exchanged binary data directly in separate processes through a selected host-to-host ICE pair. A Linux relay-only test passed through TURN on loopback. Independent integration review approved the candidate for draft publication. Actual routed Internet paths, a physical mixed-platform LAN, and the constrained wired LAN latency target still need measurements. Current shared scene admission covers basic native objects with bounded meshes, embedded materials, cameras, lights, and explicitly verified image files.

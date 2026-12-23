# 1130: Four-application live acceptance

- **Status:** in review
- **Authorization:** owner 1.2.5 plan, Hub 1130 on 439a18a3
- **Requirements:** R-01, R-06, R-07, Q-03 through Q-06
- **Decisions:** ADR 0055, 0178, 0183, 0123
- **Implementation:** assigned acceptance worker
- **PR:** Hub integration

## Goal
Check independent receiver observations across ten gallery scenes with one live sender.

## Scope
Inspect editor-applied object state, asset identity and local overrides after ordinary authoring actions in scratch copies. No changes to menus, undo, network, old peers, rendering or package code. Separate tasks cover replay, performance, offline and reverse tests.

## Likely files
tools/ll125/live/verify.py, test_live.py and README.md.

## Acceptance criteria
1. Require 40 distinct live cells pinned to joined revision, sender, gallery inputs and receiver builds. Block replay and incomplete evidence.
2. Compare receiver sequence logs and applied snapshots to independently recorded edits at initial sync, change, isolated edit, rejoin and owner deletion.
3. Confirm three peers advance during one outage without reconnecting. Require fresh session and current state on recovery. Preserve unrelated local state.

## Tests and checks to run
Python CPU synthetic positive, stale state, bad provenance, interrupted and recovery cases. Hub schedules simultaneous real applications and full platform regression.

## Risks and edge cases
A normalized log depends on honest capture and independent review of raw evidence. No sender counters or synthetic results qualify as live.

## Documentation to update
Collection guide and changelog.d/1130-four-application-live-acceptance.md.

## Outcome
On 439a18a3 plus the scoped diff, py -3 -B tools/ll125/live/test_live.py -v
passed five synthetic cases. Independent testing caught acceptance of an older
bridge and unrelated trace. Both now block the scene on retest. Review found
early automatic reconnection could evade detection. The receiver trace now
requires connection times and rejects early or extra reconnects. See the Hub
1130 return for final review. All 40 real observations remain pending a Hub slot.

## Joined extension on 48a814e1
Hub approved an isolated four-editor live harness and fixture preparation in
tools/ll125/live. Audit actual joined offers, bindings, feature dispatch and
transport framing. Relay discrepancies to sender and receiver owners. Exercise
the production socket path with CPU loopback clients, including isolation,
fresh reconnect, bounded capture and failure handling. Stage only scratch
fixtures under D:/blab/p125/s1130. No editor starts until Hub allocation.
Receiver state still requires independent editor inspection.

## Hub driver extension on 9e4078e1
Implement an executable controller for a joined sender, four isolated editor
probes, live edit barriers, selective reconnect and observation export. Verify
ten Hub copies and preflight without launching until a Hub slot. Document
unsupported actions and block missing receiver evidence. Exercise controller
logic without claiming synthetic passes.

## Hub-granted execution on db998174b
Verify the j1137 linking handoff before building isolated LobbyEditor with
four parallel actions. Require matching successful Hub sender link, DLLs
and no active test editors before Mansion. Preserve each attempt. Check
actual observations and raw stream for every subsequent fresh gallery run.
Fix scoped driver failures and report product blockers and manual gaps.

## Execution outcome on db998174b890cb658e995b09197ec089a0d61b68
All ten isolated Windows runs yielded 190 native snapshots covering four
simultaneous applications, Blender outage and recovery, controlled transform
and deletion. All 50 processes exited zero on the completed runs. Initial
Unity import failed without NUnit. The disposable project now declares the
test framework and the driver closes the listener before stopping clients.
The audit replays captured frame boundaries and compares inspection files.
It counted 760 material and 105 emitter applied receipts. Unreal accepted
10 environment updates. Unity, Godot and Blender rejected 40 including
rejoins. Northlight, Freight and Festival had no group to toggle. Manual
world, material, group, override, UV2, axis and gallery-specific checks remain
open. These captures are partial evidence only. See the Hub j1130 return.

## Coordinated native rerun 0a5b077c5
Hub approved fresh isolated CPU headless projects and UE5.8 LobbyEditor
with four parallel actions. Use the staged sender and preserve its source
and stamp. Extend native inspections to report environment values, camera,
light, mesh and volume-group state independently of acknowledgments.
Compare baseline, edits and recovery. Expose missing or unsupported checks.

All3 outcome on 0a5b077c5. All 190 snapshots and 50 connections verified.
All 40 receiver-scene cells matched the measured native gradient, camera,
light and retained vertex counts. Seven group-equipped scenes matched on
all four apps. Three source scenes lacked groups. native.py exits 2 for
those 12 gaps. No image or material fidelity claims.

## All4 integration on Hub 8bd59b613 or later
Before new build authorization integrate the five joined readbacks and
verified camera staging. Require actual source and receiver state, native
local controls, timestamps, bridge provenance and relay checks. Keep mismatches
visible. CPU-only staging and checks until Hub assigns further slots.
Mansion on ea3b5263e exposed uninitialized padding in Unreal render UV slots. Bound reads by the kept native mesh description, retain raw slot count and reject missing descriptions or channels. Rebuild the disposable probe and repeat in a fresh project.
The actual LL1130 point color is (1, .957, .839) with unit peak. Require that observed tint and an applied photometry ID before inverting watts for that fixture. Rerun from fresh projects.

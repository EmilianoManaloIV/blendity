# 1295 Defer incomplete Live Link snapshots

Status: in review
Follow-up to 1288 under the approved 1.2.6 sender work. ADRs 0055, 0211 and 0212.

## Problem
A snapshot advertises every scene object but can omit an owner with an invalid material identity or incomplete Blockout UVs or slots. Unity and Godot reject the resulting count. An incomplete replacement must never remove prior owners.

## Scope
Change src/editor/livelink.cpp and sender helpers in src/editor/artist126/syncsender. Extend tests/artist126/syncsender and add changelog.d/1295-snapshot-preflight.md. No receiver or protocol change.

## Acceptance
- Before any fresh, late-paired or explicit restore snapshot, check the ordered source count, owner identity, materials and geometry including generated surface corner UVs, slots and rig sources. Keep intentional empty objects. Never reduce the advertised count or skip an owner during emission.
- While invalid, report a diagnostic identifying the owner and cause, preserve the last committed receiver state and sender comparison baseline, and send no partial replacement, inventory, root operation or deletion comparison. Retry connected clients including silent legacy sockets on repair, limiting repeated failed scans to four per second. Retire disconnected requests and clear on stop. Preserve pairing and the active-edit gate.
- A missing or partially loaded texture does not block valid ownership. Keep the working image and retry missing pixels for the affected recipients even when an older client saw the same hash. Respect role, format, generation and pairing constraints.
- Focused CPU cases cover a valid mesh followed by a Blockout missing one UV, bad slots, nontransferable identities, count mismatch, repair and disconnect, transient maps and unchanged pixels. Independent review before one local commit. No broad build or engine launch. Hub validates actual editor and Unity/Godot receiver flows.

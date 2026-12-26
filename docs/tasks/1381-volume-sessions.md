# 1381: Coordinate disposable volume control sessions

- **Status:** in review (approved for dispatch by Hub)
- **Authorization:** 1.2.5 Hub vol1381 assignment at c1fbed510
- **Requirements:** R-05, R-06, R-11, Q-03, Q-05
- **Decisions:** ADR 0123, 0196
- **Implementation:** vol1381, independent test then review
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555) via Hub

## Goal
Drive real supplemental source edits and fresh Live Link connections for the four volume observers.

## Scope
Disposable probes only. Preserve the original five scenes and checks, private captures and product code.

## Likely files
tools/ll125/volumes/{sandbox.py,probes/sender.cpp,supplement.py,test_supplement.py,SUPPLEMENT.md} and round fragment.

## Acceptance criteria
1. Opt in explicitly, bind staged fixtures to a revision and sender, and retain real session boundaries.
2. Coordinate four acknowledgements per stage, disconnect before reconnect, change the wall after reconnect and start independent offline processes after exit.
3. Drive native profile and collider edits. Keep unmeasured capabilities and qualification open.

## Tests and checks to run
CPU fixture, isolation, order and failure controls. Independent testing then review. Hub owns native and joined runs.

## Risks and edge cases
Stale receipts, early exit, mismatched builds and receiver-local state can invalidate observations.

## Documentation to update
Probe launch instructions and changelog fragment.

## Outcome
The opt-in sandbox schedules controls, wall, offline reopen, legacy and effects after baseline checks. See tools/ll125/volumes/SUPPLEMENT.md. Sender barriers use Link::net_stats and Link::stats. Counts persist across Server::stop/start (src/core/net_server.cpp).

From tools/ll125/volumes, py -3 -B test_supplement.py passed seven controls. A fresh baseline stage passed test_sandbox.py (five, archived 470b run) and test_check.py (one). Clang C++17 syntax-only passed for probes/sender.cpp. Independent testing exposed duplicate ports and unchanged snapshots, now rejected. Independent review caught the brick height and verified the correction against both archived wall66.py geometry_source fingerprints (13908540345111435887 and 7881721945798892143).

Joined supplemental staging, native launch, persistence, receiver journals and qualification remain with Hub. Member labels are omitted by src/scene/vg124/wire.cpp member_json. No installed scope ledger is available in this harness.

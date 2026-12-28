# 1384: Godot volume observations in disposable projects

- **Status:** in review
- **Authorization:** Hub assignment for owner-approved 1.2.5 #555 on c1fbed510
- **Requirements:** Q-03
- **Decisions:** ADR 0055 unchanged
- **Implementation:** godot1384
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal
Capture Godot-side raw evidence for the supplemental volume trial. The
470b inventory did not demonstrate reconnect, edit or offline persistence.

## Scope
Own the disposable glive.gd entry point, Godot-only probe companions,
focused offline checks and round documentation. Keep bridge, baseline
observations, fixtures, shared gates and archived runs unchanged.

## Likely files
- tools/ll125/volumes/probes/glive.gd and godot_volume.gd
- tools/ll125/volumes/test_godot_volume.py
- No production geometry changes or stress rows.

## Acceptance criteria
1. Opt in explicitly in a staged project. Separate TCP generations and wire
   files, consume framed sync barriers and log observed transport and signals.
2. Inspect received groups and native shapes, retain local transforms and
   distinguish area and body queries. Record unsupported evidence as gaps.
3. Add an unmanaged box once beside the received wall. Preserve its identity
   through reconnect and refresh. Save a PackedScene and inspect it in a
   separate offline invocation without a sender or rebuilding missing nodes.
4. Document staging, controls, raw outputs and remaining native checks.
   Never derive qualification fields from expectations.

## Tests and checks to run
Focused CPU regression tests with negative controls, independent test and
review, fragment and diff checks. Hub owns joined builds and native trials.

## Risks and edge cases
A stale capture, partial sync, missing owner, dropped shape, changed manual
identity or failed save cannot establish persistence. Callbacks alone cannot
prove binding or gameplay. Retain raw evidence for independent comparison.

## Documentation to update
changelog.d/1384-godot-volume.md and the Hub evidence handoff.

## Outcome
Six focused CPU checks and four existing stair controls passed after
independent testing identified a manual ID type gap and unchecked raw
generation. Review added a partial attachment guard on both opt-in paths.
No native verdict. See the Hub handoff for final review evidence.

Run py -3 -B tools/ll125/volumes/test_godot_volume.py for offline controls.
The Hub must stage both probes/glive.gd and probes/godot_volume.gd at the
root of the disposable Godot project alongside the matching bridge. Use
1381 sandbox supplement mode, isolated app data and fresh absolute case
directories. Run Godot 4 headless with --path STAGED --script res://glive.gd
only under the Hub grant with the other peers and a matching sender.
VG_SUPPLEMENT=1, VG_RUN=F and VG_CASE=case select the trial. Unset VG_OFFLINE.
After wall exit launch again in a new process with VG_CASE=offline,
VG_OFFLINE=1 and the same wall F. No sender runs during reopen.

Retain F/godot/*.jsonl, numbered raw JSON, hellos and wire files, wall.tscn,
original baseline files and logs. Run test_godot_volume.py --wall F after
reopen and the joined journal audit. The wall audit checks native X (mirrored
from source), all centers, local manual identity, ownership, PID and digest.
The manual box uses native X +125 mm. First-column journal X uses source mm.

Signals include Stay and Cancel. Missing runtimes leave unobserved windows.
The Freight control crosses gate 11 and an untagged trigger part separately
from the baseline actor visits. Group profiles cannot establish member labels.
Legacy action binding, cell references and water sound remain gaps. Require
native confirmation of all bindings, navigation map updates and physics.
No supplemental qualification file or gameplay result is produced here.

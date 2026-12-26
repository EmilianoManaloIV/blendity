# Offline volume journal join

Run at the unmodified capture location, after every writer has stopped.
Use a disposable joined checkout and three pinned scene originals in SOURCES.
No editor, build, network or GPU is needed for the following commands.

~~~powershell
py -3 -B tests/test_volume_journals.py
py -3 -B tools/ll125/volumes/test_journal.py --sources SOURCES
py -3 -B tools/ll125/volumes/test_check.py --sources SOURCES
py -3 -B tools/ll125/volumes/journal.py RUN --sources SOURCES --revision FULL_SHA
~~~

Default audit leaves RUN untouched. Exit 1 blocks export. After a clean audit
on a fresh Hub run, repeat the last command with --export to create the four
ENGINE.volumes.json files and volume-evidence.json. Never use --export on a
private archive. Repeat the read-only audit and run check.py with the same
arguments. Audit checks candidate values against existing supplements and the
recorded input hashes when present. The index links fields to topics, peer,
case, tick and raw sidecar. Walk summaries and traces are keyed by filename.
Hashes establish file consistency from indexing onward. Review original logs
and native files separately for provenance and simultaneous overlap.

## Launch requirements for Hub

Use a matching pinned sender and four staged disposable projects, a Hub
compile allocation and an exclusive four-editor window with idle confirmation.
Keep the original five-case run and all twenty exports. Use the 1381 driver
with VG_SUPPLEMENT=1 and VG_FOLDER and VG_RUN pointing to the same absolute
case folder. Preserve Mixed and Freight journals in the baseline folders.
Run controls, wall, legacy and effects under RUN/supplement. Close and
reconnect after controls 6 and wall 1 with distinct ports and session IDs.
Keep plan.json, port.txt, port2.txt, E.closed, every E-N.ok, raw handshakes,
wire, native logs, and save copies. After wall 3 shut down sender and peers.
Reopen each saved project in a fresh isolated process with VG_OFFLINE=1,
VG_CASE=offline and both paths still pointing at wall. Disable discovery and
networking. No offline handshake or acknowledgement. Never mix runs.

Use the [capture procedure](README.md) for physical evidence. Independently
run test_unreal_walk.py --capture RUN/northlight --stairs STAIRS_TXT and
the 1351 controller-pair controls. This join checks ordered ticks, signed
rise and Unreal flat travel. Grounding, collisions, actual endpoints and
live timing require their own review.

## Journal contract

For lowercase E, each F/E/TOPIC.jsonl line contains engine, case, phase,
tick (1-based), session, generation, pid, raw and data. See journal_inputs.py
PHASES for exact order. Keep raw nonempty under E/ relative to F. UTF-8,
unique keys, one ordered row per topic and tick. Offline is wall tick 4,
phase and session offline, generation 0. Mixed and Freight use the absolute
POSIX case path as session. Supplement plans bind case, revision, binary,
phases, session and reconnectedSession to receipts. Use generation 1 before
and 2 after reconnect. Each gaps.jsonl blocks export. Preserve missing
observations as gaps with a reason.

- sessions carries port, capabilities (offered names including vg124 for
  VG1), syncEnd at every connection. Legacy needs other positive traffic
  and no volume capability. legacy carries traffic and observed actions.
- mixed carries independentSolid six times. mansion carries ordered labels
  and profiles. toggles carries effective trigger, primitive and mesh
  booleans at controls 2 through 8.
- events carries syncObserved and syncEvents at initial sync and reconnect.
  Use observed and events for disabled and restored crossings and Freight 2.
  Retain raw periodic Stay separately. Never infer empty arrays.
- wall carries parts, manualId, manualManaged, manualCenterMm and firstXmm
  in source axes. Save and reopen carry savedPath under E/ and savedSha256.
  Reopen must report networkConnected false.
- effects carries camera lists of four and one samples. Physics peers also
  supply water, weather and navigation on tick 1 in the frozen checker format.
- Reserved cells topic at effects 1 requires six native installations,
  each with sensor ID "31", installed scopes (room1 and cell2 in load order),
  resident sensor count and, for physics, inside, observed and events.
  The current sender lacks scope transport and member labels. These remain
  blockers even if all other measurements pass. Blender supplies metadata
  and preview only. Never substitute gameplay data or fabricated silence.

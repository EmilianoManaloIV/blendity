# 1386: Join native volume journals for the four receivers

- **Status:** in review
- **Authorization:** Hub delegation for owner-approved 1.2.5 qualification
- **Requirements:** Q-03
- **Decisions:** none needed
- **Implementation:** journal1386 on c1fbed510
- **PR:** [#555](https://github.com/EmilianoManaloIV/blendity/pull/555)

## Goal and scope

Add a disposable Python exporter under tools/ll125/volumes and focused CPU tests.
Keep sender, probes, production, frozen check.py and all baseline inputs unchanged.
Use 1381 v1 and samples/journal1386.md. Only Hub may launch matched editors.
No observations inferred from fixtures, case names, expected tables or missing callbacks.

## Acceptance

1. Read RUN with --sources and --revision. Default read only. Report all four
   peers and explicit gaps, including absent journals on an otherwise valid old run.
   Reject malformed or duplicate rows, missing, empty or escaping raw artifacts,
   stale Mixed ticks, wrong engine, phase, session, generation, revision or binary.
2. Require peer closure and new session and port, native sync and capability
   receipts, positive controls and observed windows. Check all six independent
   solids, labels and profile links, individual toggles, disabled reconnect,
   restored crossings, untagged and legacy controls. Unsupported evidence blocks.
3. Require 66 distinct parts throughout, stable manual identity and center,
   measured 250 mm refresh displacement and fresh offline PID with matching save.
   Require installed sensor handoff and measured effect controls before emission.
   Exclude gameplay for Blender. Compare ordered walk summaries with native
   traces and Unreal flat control. Keep pair and live checks separate.
4. Only --export on fully valid input creates four new E.volumes.json and a
   hashed evidence index. Never overwrite. Cross-check via check.supplement and
   check.validate on a staged set before emitting. Reject conflicting existing
   supplements on audit. Preserve original baseline checks.
5. Document offline commands, launch prerequisites and gaps. Focused CPU
   regressions cover valid parsing and rejection paths. Test doubles stay in
   temporary tests only. No live qualification claim.

## Verification

Eleven independent CPU tests and both temporary integration suites pass. The read-only 470b replay found 8/8/8/0 walks and all four supplements absent. See tools/ll125/volumes/JOURNAL.md for commands and outstanding native checks. Review fixes require Mixed and Freight handshakes, per-window cell edges and exclusion of Blender gameplay.

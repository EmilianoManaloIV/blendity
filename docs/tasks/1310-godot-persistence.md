# 1310: Godot room persistence

- **Status:** in review
- **Authorization:** Owner approved 1.2.6 plan 097 and Hub wiring.json assignment persistgodot
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Existing Live Link conventions, no new ADR
- **Implementation:** persistgodot with sequential test and review workers
- **PR:** Hub integration pending

## Goal

Prove the transferred Godot room survives saving the edited scene and reopening it after both senders exit.

## Scope

Extend the disposable trial only. Preserve the existing default and all live gates. No receiver fixes, shared sender changes, editor launches or GPU work here.

## Likely files

tools/artist126/hub/room_godot runner, plugin, verifier, tests and README plus changelog.d/1310-godot-persistence.md.

## Acceptance criteria

1. An explicit persistence run saves trial.tscn after deletion and records a separate offline editor observation without connecting or replaying.
2. Pin the saved file, observation and process to this run. Reject missing, stale or changed evidence and persistence requests on ordinary trials.
3. Compare the full saved hierarchy and owner IDs, triangle data, both native UV channels, active slot assignments and pixels against the verified final state. Require deleted stair and helper absence while retaining baked stairs.

## Tests and checks to run

Run offline Python controls, negative mutations, default and opt-in orchestration checks, changelog and whitespace checks. No native stress workload changes. Hub reserves editor time for real acceptance.

## Risks and edge cases

Process-local IDs can change. Compare stable hierarchy and metadata. Keep missing UV2 visible. Report serialization losses without repairing the scene.

## Documentation to update

Document isolated Hub commands, evidence and limits in the probe README and fragment.

## Outcome

Windows offline controls passed for Godot (15) and the shared room runner (14). Trial C reports passed the live data checks. Removing a surface from each owner in synthetic reopen data failed as expected. The [Hub instructions](../../tools/artist126/hub/room_godot/README.md) cover real editor verification. GDScript parsing, native serialization and offline recovery remain unverified until that run. Independent review evidence travels with the Hub handoff.

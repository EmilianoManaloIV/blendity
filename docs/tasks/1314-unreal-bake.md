# 1314: Exercise the production Unreal room bake

- **Status:** in review
- **Authorization:** Hub follow-up to 1312 under approved 1.2.6 task 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0055 and 0086. Disposable instrumentation only.
- **Implementation:** persistunreal with sequential independent testing and review
- **PR:** Hub integration pending

## Goal

Verify the supported production operation that turns live previews into durable room actors. The ordinary save in UE P1 lost all nine owners.

## Scope

Change only the isolated Unreal trial and its round documents. Preserve default live behavior and previous evidence. No bridge or shared sender changes, editor builds or launches.

## Likely files

- tools/artist126/hub/room_unreal/{Room126.inl,room126.py,test_persistence.py,README.md}
- changelog.d/1314-unreal-bake.md

## Acceptance criteria

1. Opt-in persistence invokes the production 1313 action after the original three snapshots. Fail closed on missing action, refusal, save failure or incomplete asset evidence.
2. Capture durable owners, parent relationships, GUIDs, mesh UVs, sections, actual material identities and texture pixels before and after a separate offline reopen. Match the source and live result. Reject leaked helpers, previews, stale staircase data and ambiguous matches.
3. Preserve receipts and all live gates. Document isolated Hub commands and gaps.

## Tests and checks to run

Run Unreal and shared room controls, scratch staging, negative controls, changelog and whitespace checks. Hub retains native verification. No product stress workload.

## Risks and edge cases

Preview GUIDs and transient paths cannot establish durable identity. Compare the persistent objects across save. Avoid stale map and package evidence, disconnected replay and accidental changes to default trials.

## Documentation to update

Local Hub instructions and changelog fragment.

## Outcome

Independent testing and local reruns passed 30 Unreal and 14 shared offline controls. UE P1 still passes live checks with nine owners and reports zero offline. A scratch stage using the 1313 worker's source included the client declaration, definition and observer call. Independent read-only review approved. The minor background identity finding led to checking persistent actor GUIDs where available. Fragment and whitespace checks passed.

Use the [joined trial commands](../../tools/artist126/hub/room_unreal/README.md) after integrating 1313. This branch alone lacks the production bake implementation. No native compilation or live acceptance. Hub verification pending.

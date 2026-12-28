# 1312: Unreal room save and offline reopen

- **Status:** in review
- **Authorization:** Hub wiring.json round 1312 under approved 1.2.6 task 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0055 and 0086. Disposable instrumentation only.
- **Implementation:** persistunreal with sequential independent testing and review
- **PR:** Hub integration pending

## Goal

Determine whether the final Office Ceiling room survives an Unreal level save and cold reopen without a sender.

## Scope

Only the isolated Unreal trial and round documents. Keep existing default gates and evidence. No bridge fixes, asset substitution, builds or editor launches by this worker.

## Likely files

- tools/artist126/hub/room_unreal/{room126.py,Room126.inl,README.md} and local persistence controls
- changelog.d/1312-unreal-persistence.md

## Acceptance criteria

1. Opt in to saving a fresh scratch map after the third capture. Launch a distinct offline editor on that exact map after sender and editor exit. Disable connection attempts and reject stale evidence.
2. Retain all three live checks. Read native owners, GUIDs, hierarchy, mesh sections, UVs, materials and recovered pixels from the reopened world. Reject lost survivors or retained editable stairs.
3. Preserve live results on offline failure. Document commands, expected failure evidence and isolation.

## Tests and checks to run

Run offline Unreal and shared room controls, scratch staging, fragment and whitespace checks. Hub owns witnessed UE verification. No product stress workload.

## Risks and edge cases

Transient preview data may disappear on save. An empty loaded map must yield diagnostic evidence and fail verification. Reject wrong map, stale process, altered captures and ambiguous bindings.

## Documentation to update

Local trial README and round fragment.

## Outcome

Independent testing added eight offline controls. All 23 Unreal and 14 shared room controls passed on Windows. A mocked launch checked the separate processes and preserved evidence. Independent review approved with a minor finding. The offline probe now requires the same Live Link marker as the live capture. Fragment and whitespace checks passed.

The [Hub commands](../../tools/artist126/hub/room_unreal/README.md) require a fresh disposable build. The current receiver creates transient previews. Ordinary level save may lose them. No native build or editor run was performed for this round. Hub verification and publication remain pending.

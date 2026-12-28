# 1313: Explicit Unreal Live Link scene bake

- **Status:** in review
- **Authorization:** Hub wiring.json 1313 under approved 1.2.6 task 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0055 and 0086, existing native asset workflow
- **Implementation:** fixuepersist with sequential independent testing and review
- **PR:** Hub integration pending

## Goal
Keep ordinary previews transient. Let an explicit editor operation retain the final linked room across level save and offline reopen. UE-P1 lost all nine owners.

## Scope
Only the Unreal receiver and round documents. No automatic save, harness edits, launch, installation or deployment.

## Likely files
bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private client, applier, material and scene bake code, bridge tests and README.

## Acceptance criteria
1. Only a deliberate local call on a valid owned editor preview may create assets. Leave user actors and unrelated assets alone. Refuse unsupported or stale state.
2. Preserve owner GUIDs and hierarchy, surviving geometry, native slots, UVs, colors and recovered texture pixels. Never resurrect deleted owners.
3. Keep preview-only use transient. Leave map saving to the caller. Report bake failures.

## Tests and checks to run
Focused CPU controls, changelog and diff checks. Hub owns native build and fresh 1312 live and offline trial. No modeling stress changes.

## Risks and edge cases
Transient material parents, texture source loss, session cleanup, stale bindings and partial asset writes.

## Documentation to update
Bridge README and changelog.d/1313-unreal-scene-bake.md.

## Outcome
FBlendityLinkClient::BakeScene retains the current actors and hands saved instances to BlendityStaticAssets::Save. Ordinary previews stay transient. Six CPU source checks and 23 Unreal room harness controls passed. Native compilation and the 1314 live bake and cold reopen are reserved for Hub. Independent review found a stale material risk during slot changes. The bake now verifies the current direct or bulk key and rejects pending bulk jobs. Integration pending.

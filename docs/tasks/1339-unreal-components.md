# 1339: Retain native Unreal room components on scene bake

- **Status:** in review
- **Authorization:** Hub fixp3 assignment under approved 1.2.6 task 097
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** ADR 0055 and 0086, existing explicit bake
- **Implementation:** fixp3 with independent testing and review
- **PR:** Hub integration pending

## Goal
Retain all nine owners, their meshes and camera attachments after an explicit scene bake and cold level reopen. P3 reported six valid owners and five extras.

## Scope
Correct serialization in the existing bake and diagnose invalid components in the isolated observer. Preserve all ownership, package, geometry, identity and extras gates. No automatic saves, engine runs or previous trial changes.

## Likely files
Unreal private LinkSceneBake.cpp, bridges/unreal/tests, tools/artist126/hub/room_unreal/Room126.inl and changelog.d/1339-unreal-components.md.

## Acceptance criteria
1. Check exact actor roots and native mesh and camera subobjects, ownership, attachment and preview state before saving assets and again before commit. Reject missing or replaced components. Leave unrelated components and ordinary previews alone.
2. Commit only after successful mesh assignment. Remove transient flags on the required components, preserve native creation and register only plain actor roots as instances.
3. Diagnose invalid baked components before save. Keep strict P3 rejection. Hub must verify a fresh live, bake and offline trial with identical GUIDs, hierarchy, mesh attributes, materials, textures and cameras, no extras and no deleted stair.

## Tests and checks to run
Focused CPU regression and room controls, read-only P3 comparison, fragment and whitespace checks. Hub owns UBT and fresh persistence verification. No modeling stress change.

## Risks and edge cases
Native default subobjects inherit transient flags. Guard against promoting helpers, changed attachments or user replacements during package callbacks.

## Documentation to update
Round fragment and outcome.

## Outcome
P3 lost references to native default subobjects because they inherited RF_Transient. The explicit bake validates and promotes owned components. Testing identified attachment and callback risks. Review identified slot overlays and owner conflicts. The bake now rechecks these before promotion and refuses local slot overlays on engines exposing them.

Eight receiver source controls, 38 Unreal harness controls and 18 shared room controls passed. The original P3 evidence still fails offline validation. Hub retains native build and fresh cold reopen verification using the [trial instructions](../../tools/artist126/hub/room_unreal/README.md).

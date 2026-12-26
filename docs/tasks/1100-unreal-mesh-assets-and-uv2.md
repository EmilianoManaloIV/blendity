# 1100: Unreal mesh assets and UV2

- **Status:** in review
- **Authorization:** owner 1.2.5 plan, Hub 1100 on 439a18a37
- **Requirements:** R-05 materials, R-06 geometry interchange, R-11 lightmap coordinates. R-10 camera filters unchanged. Q-03 tests, Q-04 and Q-06 explicit editor operation off the live update path, Q-05 transactional component change.
- **Decisions:** ADR 0055, 0123 and joined ADR 0212
- **Implementation:** assigned Unreal worker
- **PR:** Hub

## Goal
Persist a static preview for baking and offline use from a chosen Content folder.

## Scope
- In scope are immutable revision packages shared by stable asset key, LOD descriptions, material slots, UV2, existing collision, Nanite eligibility and static component binding.
- Receiver scheduling, wire decoding, trigger hierarchy, level save and actual bake belong to integration.

## Likely files
Unreal BlendityLiveLink Private/LinkStaticAssets.h and .cpp, tools/ll125/tests/1100.

## Acceptance criteria
1. Two instances share one saved revision with channel 1 for lightmaps, source LODs and persistent materials.
2. Reject invalid destinations and missing UV2 in preserve mode without replacing local content. Preserve manual components and overrides.
3. Reopen and cook offline with static mobility, clear doorway and independent triggers.

## Tests and checks to run
CPU contract checks here. Hub Unreal sandbox builds, editor exercise, reopen and cook on joined sources.

## Risks and edge cases
Transient dependencies, stale packages, asynchronous mesh compilation, unsafe collision approximation and incompatible materials.

## Documentation to update
changelog.d/1100-unreal-mesh-assets-and-uv2.md

## Outcome
A selected transient actor is copied only through the 1099 guarded action. The console stages user-supplied 1064 asset identity, revision, payload token, destination and material references. No asset transport or producer identity is inferred from legacy messages. Use generate only for native baking of UV0-only previews. Supplied charts still require upstream overlap and padding validation. Bindings use native actor references and one placement per explicit action. Level Undo leaves reusable packages on disk.

Independent test engineer supplied tools/ll125/tests/1100. On 439a18a37 plus the task files, py -3 -B tools/ll125/tests/1100/test_contract.py passed nine source checks. Both scripts parsed with ast.parse and py -3 tools/dev/changelog.py check passed. Initial review found invalid native UV generation and material compatibility gaps. Added built triangle checks and material domain, shading model and dirty package rejection.

Hub must join 1099 before compilation. Run Blendity.LiveLink.StaticAsset and the README door procedure in the isolated Unreal slot. Editor copy, Nanite, UV packing, reopen, cook, trigger callbacks, performance and CI remain unverified. See the Hub return for review and commit references.

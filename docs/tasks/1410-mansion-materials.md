# 1410: Independent Mansion material observations

- **Status:** Approved for dispatch by Hub for 1.2.5 #555 at 5195e8156
- **Requirements:** Q-03, ADR 0215, tasks 1366, 1367 and 1397

## Scope
Instrument only the frozen diagnostic. Observe evaluated sender slots and actual sent keys separately from Unity renderer slots and translated material ownership. Add dedicated probes, minimal call sites and read-only offline validation. No ordinary transport, acceptance, landmark or timing changes.

## Acceptance
1. Require exactly owners 10 and 11 at both ticks. Check the actual authored/default distinction, evaluated face assignment, exported identity and Unity submesh, key, shader, assignment and overrides. Reject missing, changed or unsupported assignments.
2. Bind independent sidecars to the existing frozen state hashes and nonce, recheck during capture and verify both complete transactions, provenance and observed Unity material hash offline. Never infer observations from historical keys or fabricate overrides.
3. Keep a blocked diagnostic result even after successful collection. Reject stale, swapped, mutated, missing or incomplete inputs.

## Checks
Focused synthetic CPU fixtures and historical read-only negatives. Independent tester then reviewer. Hub owns live collection, joined builds and all visual judgments.

## Files
Dedicated sender and Unity probes with diagnostic call sites and a read-only Link accessor. tools/ll125/visual/material_proof.py and tests. changelog.d/1410-mansion-materials.md.

## Implementation and verification
- src/app/mansion_materials.h checks evaluated faces, tessellation, visibility and the implicit default. Link::capture_default_slot reads the exporter's existing key and verifies the reflected stamp against the sent material. No key allocation or wire changes.
- MansionMaterials.cs independently checks renderer and GLB slot mapping, linked material, shader, property blocks, dirty stamp, Lit properties and render state. It samples before capture, during the camera callback and after. The per-role state digest covers the original state, nonce and both assignment rows.
- Run py -3 -B tools/ll125/visual/material_proof.py PILOT_ROOT GALLERY --revision JOINED_SHA --editor EDITOR_SHA256 --unity UNITY_SHA256 on a fresh pilot. It replays 1397 and verifies both sender-materials.txt and receiver-materials.txt at ticks 0 and 66. The first line holds observer, nonce and original state. Rows hold owner, slot, exported key, triangle count, assignment class and engine-local stamp. ASCII with LF. Stamps compare within each engine only. Preserve the four originals and the 1397 challenge. Never add inferred sidecars to an older run.
- Independent test fixtures plus stale underlying state regression passed 8/8. Frozen tests passed 5/5 and pilot tests 8/8. Both ticks of first, repeat and reconnect at 50df lack sender-materials.txt and were rejected by observations. Archived 1132 v20cd pin0 GLB index counts 360 and 324 support the two expected triangle counts. These are read-only historical checks.
- Clang C++17 syntax checks on main.cpp and livelink.cpp and separate Roslyn runtime/editor compilations against Unity 2022.3.22f1 and 6000.6.7f1 passed. Review prompted checks for changes to each underlying hash and additional render-state overrides. No visual acceptance, native execution or runtime evidence. Hub must verify fresh joined shots, repeated/reconnected pilots and deliberate overrides. Existing Look, temporal, landmark and human review gates remain.

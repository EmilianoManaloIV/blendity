# 1506: Qualify Blender

- **Status:** in review
- **Authorization:** Owner approved Blendity 1.2.7 task A8 for local implementation
- **Requirements:** Q-03
- **Decisions:** ADR 0221 and ADR 0123
- **Implementation:** project implementer
- **PR:** deferred by owner

## Goal
Qualify Blender as part of the approved 1.2.7 artist workflow.

## Scope
- In scope for A8 is the behavior below. Dependencies include A4, L2, L3, L6, L7, R5, R7, I8.
- Exclude publication, deployment and unrelated changes.

## Likely files
- bridges/blender/blendity_livelink/{snapshot,texture_files,overlay126,apply,sync126}.py, bridges/blender/qualification_test.py and tests/test_blender_qualification.py. A4 owns managed geometry and shared dispatch. Hub joins the paired hello and shared editor transport. Hub follow-up authorizes paired reference dispatch in sync126.py, snapshot.py and the Blender __init__.py connection wiring.

## Acceptance criteria
1. Run the suite including reload, shared data, evaluated geometry and float image previews. Confirm no return loop.
2. Preserve existing project data and unaffected behavior.
3. Emit partial evaluated native placements only, with persistent identities, affine world transforms, local triangles and filter metadata. Skip ambiguous and generated data.
4. Accept paired JPEG and linear FLOAT EXR through existing preview and final staging. Keep previous data on invalid decode. Exercise archive, restore and stale replay against joined managed geometry.

5. R4 paired referencePoll127 grants send up to sixteen 2048-byte chunks of a bounded partial native inventory over the active return queue. Reject stale, malformed, unsaved and unmatched requests without disturbing recovery. Reuse immutable bytes for continuations.

## Tests and checks to run
Run Python qualification and existing Blender adapter suites offline. Run qualification_test.py with factory startup in a disposable Blender process in a Hub slot. No C++ mesh operator changes requiring stress.

## Risks and edge cases
Cover stale or missing inputs and repeated use without destructive changes.

## Documentation to update
changelog.d/1506-a8-qualify-blender.md

## Outcome
Local A8 on 5e67f8624. The paired Mirror.reference_rows entry requires a current catalog, a saved scene and Object Mode. Only call after opt-in. The first capture stores private UUID metadata on native objects and meshes. Ambiguous copied IDs, linked libraries and invalid evaluated data are skipped. The partial result cannot establish deletion. Existing snapshot export uses the same generated ancestry and mesh exclusion.

Paired texture staging accepts JPEG and EXR through 2048 pixels per edge. The existing PNG offer remains when the full hello would exceed 511 bytes. The optional importMode controls color-space selection on new copies. Automatic preserves a manual choice during a continuous binding. Reconnect history, platform policy and L6/L7 backup decisions require the host. A4 supplies managed archive detachment. Mirror.revision now validates the native operation before changing catalog membership.

Blender 5.2 standalone Python with -B passed 114 offline tests. A temporary A4 and A8 join using git merge-file against the common base passed tests/test_blender_qualification.py (7), bridges/blender/test_managed_geometry.py (6), unittest discover under tests/artist126/blender (39), syncblender (18), catalogblender (21) and tools/ll125/tests/1116/test_mesh_assets.py (4). A8 also passed pairblender (6) and tests/test_blender1385.py (13). AST parsing and git diff --check passed. An initial joined run exposed invalid image provenance handling during repeated replacement. The bridge now requires a string marker and matching key before inheriting a color-space override.

Both joined native suites passed on Blender 5.2.2 LTS d13f752e3b9c in the Hub CPU slot. D:/blab/p127/BlenderProof/{managed_geometry_native-0,qualification_test-0}/result.log and manifest.txt record the verified copy. Shared geometry, reload, archive/restore, evaluated references, ZIP FLOAT EXR previews and local loop exclusion passed. Editor reference transport, confirmed deletion recovery, history gates and end-to-end loop exclusion remain unverified. Hub coordinates independent testing and review. No publication.

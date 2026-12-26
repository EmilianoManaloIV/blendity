# 1211: Blender lighting and files

- **Status:** in review
- **Authorization:** Owner approved all 104 Blendity 1.2.6 tasks. Plan 056 belongs to blender.
- **Requirements:** R-04, R-06, R-11, Q-03 through Q-06
- **Decisions:** Apply existing ADRs. Record any new architectural decision before implementation.
- **Implementation:** blender worktree. Use independent testing and review.
- **PR:** Hub integration pending

## Goal

Implement supported native probes or label metadata explicitly. Compare Cycles and EEVEE and verify packed versus external textures.

## Scope

Plan 056 covers blender lighting and files. Coordinate with 055 Blender scene bridge, 041 Lighting policies. Keep unrelated behavior and existing projects intact. Live deployment and release require separate approval.

## Likely files

`bridges/blender`, `tests/artist126/blender`, `stress/artist126/blender`, `tools/artist126/blender_checks`. Use only the relevant subset.

## Acceptance criteria

1. Implement supported native probes or label metadata explicitly. Compare Cycles and EEVEE and verify packed versus external textures.
2. Demonstrate the expected result against a repeatable fixture and a failure or cancellation case. Verify existing data remains usable.
3. Verify all applicable combinations from the approved matrix and supply evidence to the dependent rounds.

## Tests and checks to run

Add focused tests and run applicable checks on isolated data. Verify the relevant group and editor on the joined Windows and Linux builds and run affected stress checks. Reserve cross-application and GPU tests with the hub.

## Risks and edge cases

Check stale inputs, re-entry, missing resources, persistence, Undo and compatibility where applicable. Never substitute simulated output for a real transfer.

## Documentation to update

Use changelog.d/1211-blender-lighting-and-files.md with the relevant guide changes under ADR 0123.

## Outcome

Record the revision, checks, reviewer and outstanding limitations before handoff.

### Receiver checks (ADR 0055)
Use the add-on apply.py and texture loading paths. Label reflection/group and unsupported volume data with renderer limitations and local bake needs per 041. Preserve overrides. Test malformed input, packed-file survival, external availability and missing-file fallback, plus Cycles versus EEVEE status in bridges/blender tests. Supply real editor checks for Hub.

### Integration detail
Extend photometry.py on negotiated ll125_lights probe bodies. Retain supplied placement and reflection settings from src/editor/ll125/ll125_emitters.cpp. Preserve existing sender and 1118 fixture compatibility. Use samples/lighting.md for policy and group fields if supplied. Explicit metadata-only status is acceptable. No VRChat consumer or native bake claims. Compare renderer guidance using the same probe and test retirement and overrides.
For legacy texture bytes stage a fresh packed copy rather than reloading a shared temp path in place. Keep external file references external, avoid changing another material's color space, and retain a usable prior material on missing resources. Keep existing packed bulk and atlas routes working. Verify isolation using disposable data, including saved files with source unavailable. Run standalone CPython with -B and NumPy, including tools/ll125/tests/1115 through 1118. Hub runs native checks separately.

### 044–045 producer update
Read C:/blab/p126/samples/probes.md and capabilities.md. Implement negotiated probe_group metadata and retire in photometry.py using existing ll125_lights owner, session, revision and ack. Preserve authored order, enabled and dering settings, convert world positions, validate optional SH, explain skipped samples. Advertise lighting126=1 alongside lights/probes only for active handler with group and reflection metadata support. Verify hello length, no new geometry/texture/volume claims. Clear unprotected stale group metadata on sync. Do not expect a nested revision126 here.

### Implementation evidence

- Bound `ll125_lights` group metadata uses the outer owner and revision under the existing lighting receipt.
  `photometry.py` validates authored world positions, enabled and deringing fields, and the shape and finiteness
  of optional SH. It stores placement with EEVEE or Cycles guidance and applies retirement and sync to
  unprotected owned objects. The v1 reflection body retains emitted settings. Renderer-specific native probes
  and VRChat Light Volumes bakes are outside the Blender claim.
- Legacy PNG bytes stage in a unique temporary directory, decode and pack before replacing a cached image.
  Materials preflight external images, retain a prior graph on an unavailable file, and isolate data/color roles.
  Persistent provenance on newly loaded images guards cleanup after reconnect and reopen. The receiver
  checks the datablock name, path, color and alpha settings, source type and packed bytes. Local edits
  and shared data are preserved. Existing bulk and atlas handlers are unchanged.
- Standalone Blender 5.2 CPython with NumPy passed 24 tests in `tests/artist126/blender` and 23, 4, 9 and 10
  tests under `tools/ll125/tests/1115` through `1118` with `-B -m unittest discover`. The 1118 dispatch
  replay also passed. The Hub passed the initial background Blender fixture before the reconnect fix.
  The updated `tests/artist126/blender/lighting_native.py` adds repeated native reconnects after reopening.
  Its rerun and joined sender, editor and render checks are pending Hub execution.
Independent test-engineer light_test, code-reviewer light_review approved after reconnect cleanup. Final CPU rerun 24 focused plus 46 historical and 1118 dispatch passed. Hub reports native Blender 5.2.2 staging pass before final reconnect change in D:/blab/p126/blender-test-f67ae51. Updated native fixture and renderer checks pending. Commit recorded in returns/blender.md.

# 0896: materials and textures

- **Status:** approved
- **Authorization:** owner-approved [1.2.2 plan](https://chatgpt.com/space/page_27e06990b5b48191aa5a8fca51abd6e2) and explicit instruction to implement all 32 tasks
- **Requirements:** R-04, Q-03, Q-04, Q-06
- **Decisions:** ADR 0123 and ADR 0134
- **Implementation:** Shading owner with independent verification
- **PR:** pending Hub integration

## Goal
Separate live Bricks sample cost, texture generation and upload. Profile axis and Toon shading. Compare 256² and 1024² stacks and all four outputs at fixed thread counts.

## Scope
Use the [integration index](../perf/0880-index.md) for single-writer ownership. Integration inputs are 0881. Preserve existing file formats and user settings. Exclude paused reviews and unrelated feature changes.

## Likely files
- `src/render/shading.cpp`
- `src/texture/procedural_texture.cpp`

## Acceptance criteria
1. Aim for live/image below 2× and axis/plain below 1.6× with lower absolute cost. Keep the eight-thread texture budget of 150 ms. Check all maps, live samples and reference frame hashes.
2. Retain reproducible evidence and report skipped paths separately. Verify equivalent results before claiming any speedup.

## Tests and checks to run
Run the focused 0896 cases, then render and editor checks on both Windows configurations and Linux. Repeat affected stress workloads on the comparison and joined builds. Verify Undo, invalidation and cancellation where applicable.

## Risks and edge cases
A delayed result can outlive its scene. Exercise rapid changes, removal and reopen. Check that reduced configurations expose missing capabilities.

## Documentation to update
- `changelog.d/0896-materials.md` and this task outcome.

## Outcome
Pending implementation and independent verification.

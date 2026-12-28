# 1111: Godot baking and atlas import

- **Status:** in review
- **Authorization:** owner 1.2.5 plan, Hub 1111 on 439a18a3
- **Requirements:** R-05, R-11 linear GI, R-06 durable scene resources, R-10 leave camera unchanged, Q-03 through Q-06
- **Decisions:** ADR 0213 (1065), 0123
- **Implementation:** assigned Godot worker
- **PR:** Hub

## Goal
Inspect imported light independently and guide an explicit editor bake on a staged copy.

## Scope
- In: static eligibility, native editor handoff and result validation, linear atlas material.
- Out: transport, automatic scene edits, changing project renderer, unattended baking.

## Likely files
- bridges/godot/addons/blendity_livelink/{bake.gd,atlas_preview.gdshader} and UIDs
- tools/ll125/tests/1111/

## Acceptance criteria
1. Reject missing or invalid UV2, moving meshes, unavailable baking and native conflicts with actionable fallback.
2. Explicitly stage a LightmapGI job on a copy. Cancel or reject stale or missing results without replacing authored state.
3. Accept a matching 1065 color page and binding, preserve HDR and orientation and suppress live direct light. Reject unsupported channels, malformed pages and stale assignments.
4. Persist preview on a copy and check offline reopen and export without editor dependencies.

## Tests and checks to run
CPU contract fixtures and Godot scene tests. Hub schedules Godot renderer matrix, export, joined CI and responsiveness checks. No native geometry changes.

## Risks and edge cases
Keep decoding off the frame path. Caller owns trusted revisions and staging. Use Godot editor Bake Lightmaps for native progress and cancellation.

## Documentation to update
changelog.d/1111-godot-baking-and-atlas-import.md

## Outcome
Independent test engineer added two CPU fixture and shader checks, both passing via
`py -B tools/ll125/tests/1111/test_atlas.py -v`. Copied the decoded binding to prevent
in-place revision changes. Independent reviewer approved after fresh destination, exact
contributor and motion checks. Caller verifies stationary transforms and chart padding.
Fragment and staged whitespace checks passed. Hub still needs Godot execution, export,
joined dependencies and CI. See tools/ll125/tests/1111/README.md.

# Blendity 1.2.7 local file ownership

Use [the 80-row board](ownership127.csv) with the approved plan at
`C:/blab/p127/plan.json` and base `5e67f86246f737d9fb708239167724bc68fdae2d`.
The Hub copy is `C:/blab/p127/ownership.csv`. Filter by owner or overlap before dispatch.

- Each ID owns its task in `D:/blab/p127/<id>`. The plan's `scope` is provisional.
  `proposed_file` gives a specific filename inside that prefix. `focused_test`, `spec`
  and `fragment` reserve separate files. A test or implementation path is a proposal
  until confirmed by the task brief. The spec and fragment names follow `prep.ps1`.
  `baseline_anchor` is an existing read-only reference for every row.
- `deps` lists direct prerequisites separated by spaces. Blank means none.
  Use producer receipts in `C:/blab/p127/returns/<id>-api.md` then `<id>.md`.
  Pin the consumed revision and exercise the first connected path before qualification.
- `hub_refinement` replaces the example path once the Hub confirms it. B1/B2/B4/B7, G1/G5, H1–H6/H8, I1–I3,
  L1–L4/L6, Q1, R1/R8 and U1 reflect their API receipts at the initial survey.
  Prefer those names and their reported tests. C4 and C6 supply headers only.
  Recheck later receipts before registration. No row grants edits outside its assignment.
- The Hub owns shared writes, build slots, joined tests and native reservations.
  After implementation, the Hub dispatches a test engineer and then an independent
  code reviewer for each row. Q5 checks the combined revision. Role names indicate
  responsibility, not completed review. Follow [the handoff method](../handoff/METHOD.md#file-ownership-for-parallel-work).

## Shared writes reserved before implementation

The flags identify consumers as well as writers. Route conflicting edits to the Hub
for serial integration. The order below applies to shared wiring only.

| Flag | Existing files and integration order | First connected check |
| --- | --- | --- |
| startup | `src/app/main.cpp` main → H1 routes U1 or H8 → `src/editor/editor.cpp` Editor::init and open_startup_scene after selection. Join H2–H7 through H8. | Cancel leaves project files untouched and sync off. Headless commands bypass Projects. |
| serialization | `src/scene/scene.h` and `src/scene/scene_io.cpp` load_scene_text and save_scene. Pin C2 identity first, then B/L/R fields, then G5/G7 staged reload. C3 settings use `src/core/project_files.cpp` separately. | Reopen a legacy scene and reload a collider-only selection without lighting changes. |
| livelink | `src/editor/livelink.h` and `src/editor/livelink.cpp` mix_structure and Link::Impl::queue_texture. Join C6 negotiation, L updates, R outbound exclusion and I transfers once per sender. | A1 and L8 exercise C5 wall IDs 10–15. Freeze 14, unlink 15 and reconnect twice. |
| panels | `src/editor/editor.h`, `src/editor/panels.cpp` Editor::draw_inspector, `src/editor/project_window.cpp`, `src/editor/livelink_window.cpp` and `src/editor/version_control.cpp`. Join C7/U1 layout before individual controls. | Narrow keyboard navigation, cancel and focus return. |

Keep `build.bat`, `build.sh`, `tests/test_main.cpp`, `src/editor/editor_commands.cpp`
and `src/editor/lessons.cpp` with the Hub. Combine registrations once and run the
affected groups plus editor on the joined revision. B tasks also need geometry stress.
G1–G4 and G8 share `src/core/project_git.cpp` and `src/core/project_github.cpp`.
B4–B6 share `src/editor/blockout_join.cpp`. Serialize those changes through the same Hub.

## Additional receipt conflicts

- B2-api.md requests a peer ID in scene.h and scene_io.cpp plus src/editor/blockout_conversion.cpp. The Hub joins that field before B3 replay and G5 comparison.
- L3-api.md asks C3 to preserve instance_mode in src/core/project_settings.cpp. Only the Hub wires src/editor/artist126/settings/a126_settings_store.cpp and Link::instance_scope in the sender.

## Proposed scope refinements

- Place A1–A4 helpers beside the packaged receiver in each row's anchor directory.
  Keep one receiver writer per engine. Apply the R8 receipt before A1 edits LiveLinkApplier.cs or ReplayTests.cs. Preserve R8 opt-in at
  `bridges/unity/com.blendity.livelink/Editor/LiveLinkVRChat.cs`. Sequence A5–A8
  after their respective adapters. Use the proposed L8 and A5–A8 harness paths
  outside production packages, copied only into disposable native fixtures.
- Keep B1 scene snapping independent of C7 UI. Bind B8 presets through
  `src/editor/blockout_editor.cpp`. Keep G5–G7 scene parsing at the scene boundary
  and pass validated contents to core Git operations. U8 consumes G7 through
  the Hub during Q3. Verify G7 and Q2 evidence alongside Q3 before Q5.
- Q1 and Q4 require reserved measurements. Q6 needs clean Full and Lite builds.
  Q7 prepares backup and swap checks, Q8 verifies rollback and launches.
  Only the Hub operates on the final distribution. No worker deploys or publishes.

## Audit

From the candidate root run
`py -B tests/test_ownership127.py C:/blab/p127/plan.json C:/blab/p127/ownership.csv`.
Without arguments the audit checks the repository table alone. The plan comparison
detects stale scope or dependency edits. The mirror comparison requires identical bytes.

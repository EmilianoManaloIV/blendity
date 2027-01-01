# tools/

What is here, and what is local-only.

| Tool | What it does | Run |
|---|---|---|
| `ll125/offline/run.py` | Compare two offline launches against saved expectations (round 1136) | See `tools/ll125/offline/README.md` |
| `ac123/replay.py` | Compare Auto Colliders building captures (round 967) | See `tests/ac123/routes/README.md` |
| `ll125/stress/world.py` | [Check world measurements](ll125/stress/README.md) | `py -3 -B tools/ll125/stress/test_world.py` |
| `ll125/geometry/accept.py` | Compare normalized receiver objects (round 1138) | See [capture instructions](ll125/geometry/README.md) |
| `artist126/visualgit_checks/connected.py` | Verify staged content and divergent push recovery using a local bare remote and two disposable clones (round 1227) | `py -3 -B tools/artist126/visualgit_checks/connected.py` |
| [Mesh and material capture checker](artist126/fidelity/mesh.md) | Compare patterned-room geometry and pixels across four recipients and verify editable room faces against the checked-in source | `python -B tools/artist126/fidelity/mesh.py capture.json` |
| `artist126/lightcheck/check.py` | Audit light transfer, local rebuilds and protected bakes against the 1.2.6 matrix (round 1247) | See [lighting acceptance](artist126/lightcheck/README.md) |
| `artist126/hub/catalog/run.py` | Check paired catalog messages offline (round 1328) | See [dependencies and native follow-up](artist126/hub/catalog/README.md) |
| `artist126/hub/paired/sender/pairbase.py` | Start a disposable paired sender (round 1331) | See [verification build and receipts](artist126/hub/paired/sender/README.md) |
| `artist126/hub/paired/unity/paired.py` | Stage and verify disposable paired Unity projects (round 1332) | See [Hub instructions](artist126/hub/paired/unity/README.md) |
| `artist126/hub/paired/godot/paired_godot.py` | Verify Godot paired room recovery (round 1333) | See [disposable trial instructions](artist126/hub/paired/godot/README.md) |
| [Asset safety capture checker](artist126/fidelity/assets.md) | Verify scoped inventories, shared references, branch pauses and Recovery across four receivers | `python -B tools/artist126/fidelity/assets.py capture.json` |
| `perf_suite.py` | The performance suite in one command (round 411, ADR 0105): the stress sections (`responsiveness`, `operations`, `world_like` and the older rows), `bench_ui.py`, `bench_world.py` for the real projects given; every row compared with `stress/results/baseline.md` (a cell grown over 20 %, an OVER row); `--save-baseline` (with `--sections` only those sections are replaced, round 468), `--write docs/PERFORMANCE.md` (the pass16-table block), `--check` (fails on a regression or a row newly OVER; a row the baseline already has OVER is listed as "still over", round 468); `posing` is in the default sections since round 468 | `py tools/perf_suite.py [--quick] [--ui] [--world "<project>|<scene.unity>"] [--write docs/PERFORMANCE.md]` on a quiet machine |
| `studio_pairs.py` | [Compare Studio CPU probes](../docs/tasks/0864-studio-pairs.md) with repeated baseline controls | `py tools/studio_pairs.py DIRECTORY audit` |
| `bench_studio.py` | [Studio CPU workloads](../docs/tasks/0866-studio-baseline.md) with isolated scratch fixtures and machine-readable results | `py tools/bench_studio.py PROBE NEW_OUTPUT --source ENGINE_COMMIT` in a quiet window |
| `studio_stress.py` | [Full registered stress coverage](../docs/tasks/0872-final-stress.md) and offline report checks | `py tools/studio_stress.py DIRECTORY list` |
| `studio_pairs.py` | Audit a retained CPU comparison including first and warm opens. Feedback and usable frame share the synchronous headless return boundary. Keep all scratch inputs and logs. | `py -B tools/studio_pairs.py <root> audit` |
| `perf_suite.py --explain` | Inspect a local recording beginning with perf mark start. Frame phases overlap. | `py -B tools/perf_suite.py --explain <pipeline.log>` |
| `artist126/metrics/a126_baseline_pin.py` | Verify the immutable 1.2.5 Live Link source pins and inventory the scratch baseline executable and four bridge packages. | `py -B tools/artist126/metrics/a126_baseline_pin.py source` |
| `artist126/metrics/a126_baseline_trace.py` | Merge matching Live Link edit, transfer, apply and verified-frame observations across local processes. | `py -B tools/artist126/metrics/a126_baseline_trace.py sender.jsonl receiver.jsonl` |
| `artist126/perf/a126_perf_report.py` | Plan and report Live Link load trials across profiles and four receivers. | `python -B tools/artist126/perf/a126_perf_report.py --plan` or give it the run manifest and captured JSONL files. |
| `check_rollback_122.py` | Compare independent installation trees and decoded RGB screenshots. See the [verification record](../docs/perf/0910-results.md). | `py -B tools/check_rollback_122.py before restored prior.png after.png` |
| `ac123/fixtures.py` | Generate deterministic Auto Colliders inputs and independent answers (round 0933). See [fixture conventions](../tests/fixtures/ac123/README.md). | `py -3 -B tools/ac123/fixtures.py --generate OUT`, then `--check OUT` or `--self-test` |
| `artist126/room/a126_room_fixture.py` | Prepare or verify the public [Artist 1.2.6 room](../examples/artist126/README.md). | `py -3 -B tools/artist126/room/a126_room_fixture.py prepare NEW_DIRECTORY`, then `verify DIRECTORY` |
| `artist126/quality/a126_quality_reference.py` | Generate and check the 1.2.6 CPU calibration mesh, corner UVs, face slots, fixture PNGs and probe positions (round 1244). | `py -3 -B tools/artist126/quality/a126_quality_reference.py generate NEW_DIR`; repeat with `check NEW_DIR/reference.json` or `selftest`. After an interrupted write, retry in a fresh directory. |
| `bench_world.py` | A real Unity project's pipeline step by step (import, open, `unity modelids`, `unity lightmaps`, a bake, F12, the exports) through `perf wait` and `perf mark`, and its Scene / Game view frames on the CPU and the card through `--windowed-check`; report.md / report.json; nothing of the project is committed. Round 468: `--posing` plays real drags on the avatar (`perf drag`: its root, FK bones, Puppet handles, IK targets and poles, G, a scrub), plays a clip and enters Play, headless and in a real window, with each row's press / first-move / mean / longest / release frames and the frame's parts; `--avatar-package` / `--avatar-prefab` put an avatar into the opened scene; `--settings` adds the settings matrix, `--avatar-at` / `--camera` / `--prop` stand the avatar, set the Scene view and name a prop to move; these run on a copy of the project under `--out` (the project given is never written; the report says so); `--frames N`, `--no-pipeline`, `--self-test` | `py tools/bench_world.py --exe dist/windows/Blendity.exe --project <dir> --scene <scene.unity>` (or `--prefab`, or `--package` into a scratch project); `... --prefab <avatar.prefab> --posing --no-pipeline`; `... --scene <world.unity> --avatar-package <avatar.unitypackage> --avatar-prefab <avatar.prefab> --posing --settings --no-pipeline` |
| `artist126/installer/rehearse.py` | Checks extracted full Windows payloads and rehearses completed and interrupted upgrades on scratch copies. See the [VM runbook](artist126/installer/README.md) for Windows behavior checks. | `py -3 -B tools/artist126/installer/rehearse.py PRIOR CANDIDATE` |
| `unity_materials.py` | Unity's materials beside Blendity's (round 484): every Unity `.mat` of a project's unpacked packages read on its own, the metallic and roughness Unity's shader reads from it (means over its maps), and what Blendity made of the same file (`unity materials`, `unity mapstats`), with a fault class per material and the images a library reads another way than Blendity's own decoder (`unity mapstats decoders`); `state nomaps` / `byhand` / `png8` put a scratch project's files into a test state; `table` and `state` only run on a project marked with an empty `BLENDITY_SCRATCH` file beside its Assets folder; `--self-test` on `tests/fixtures/unity_gloss` | `py tools/unity_materials.py table <Blendity.exe> <scratch project> <scene> <out dir>` |
| `unity_compare.py` | Unity's pictures against Blendity's at a world's camera stations (round 404 on: `world`, `avatar`; `--blendity-bake`, `--components`, `--pages`, `--noise`); since round 484 `--bake-cmd "<console line>"`, `--lights-as-imported`, `--reuse-unity-lightmaps`, and `noise`: a scene baked at seeds 0 and 1 without Unity, in a scratch project (the `BLENDITY_SCRATCH` marker), with the bake's grain and blotch and each station's own grain, blotch and specks | `py tools/unity_compare.py noise <Blendity.exe> <scratch project> <scene> tools/dev/siderail_stations.json <out dir> [--bake-cmd "<line>"]...`; `--self-test` |
| `perf_drag_0639.py`, `perf_drag_0639.cpp` | Large-scene pointer drags with Scene and Game open, CPU and Vulkan frame timings, and per-move pixel, depth and picking checks. | See [the build and run instructions](../docs/perf/0639-rendering.md). |
| `sweep_commands.py` | The inventory sweep's table (`stress/sweep_commands.inc`): add an invocation to `EXAMPLES` or a headless skip reason to `SKIP` for each registered verb, then run the generator; `--check` fails when the committed table is out of date | `py tools/sweep_commands.py [--check]` |
| `make_books.py` | The two books (task 0386, ADR 0104): `--bib` writes `docs/book/refs.bib` and `docs/book/generated/*.tex` from the lessons' `> ` and `@ ` lines, `research/FEATURES.md` and `licenses/README.md` (merged with `refs_extra.bib`); `--check` regenerates to a temp folder and fails on drift, an uncited entry or a `\cite` without an entry; `--screenshots <exe>` takes the figures headless from a scratch project; `--pdf [--wsl]` runs latexmk (lualatex + biber) and copies the PDFs to `docs/` | `python tools/make_books.py --bib`, `--check` (CI), `--screenshots dist/windows/Blendity.exe`, `--pdf --wsl` (TeX Live in WSL: `texlive-luatex texlive-latex-extra texlive-pictures texlive-bibtex-extra texlive-fonts-extra fonts-dejavu biber latexmk`) |
| `run_suites.py` | Every test group of every build given as its own process, each with its own `BLENDITY_TEST_DIR` and share of the cores (`BLENDITY_THREADS`), longest first; prints each build's checks, failures and wall time, exits 1 on a failure or crash (task 0371) | `python tools/run_suites.py <blendity_tests> [<another build's>] [--jobs N] [--out DIR] [--filter TEXT] [--timeout S]` from anywhere (each build runs in its own tree) - keep `--out` short; `BLENDITY_TEST_BRIDGE` for one build only |
| `test_coverage_map.py` | Every console command, keymap action and window against the tests that exercise it (task 0177, ADR 0056); `--check` fails on an empty entry; `--widgets` adds the `u.button` labels and Inspector fields with the tests that drive each by label and counts them toward `--check` (task 0251) | `python tools/test_coverage_map.py [--widgets]` from `blendity/` |
| `studio_inventory.py` | Static editor routes with source owners, state, candidate tests and missing evidence. See task 0846 for baseline scope. | `py tools/studio_inventory.py` prints TSV. Use `--check` on the baseline checkout. |
| `hci_fitts_audit.py` | Reads the Fitts dump `tests_round271` writes (`fitts-1.0.json`, `fitts-1.5.json`: every window's and tool mode's widget rectangles) and reports the targets under 7 mm at 96 DPI and the index of difficulty from the Scene view's centre, per context and distinct (ADR 0085, task 0251) | `BLENDITY_HCI_DUMP_DIR=<dir> BLENDITY_TEST_FILTER=hci blendity_tests --group editor`, then `python tools/hci_fitts_audit.py <dir>` |
| `ll125/usability/journeys.py` | [Live Link keyboard and pointer audit](ll125/usability/README.md) | `python tools/ll125/usability/journeys.py plan` |
| `artist126/journey/journey.py` | [Artist workflow acceptance](artist126/journey/README.md) | `python tools/artist126/journey/journey.py template` |
| `hci_klm.py` | Recounts every row of the keystroke-level model table (`docs/hci/klm.md`) from its operators (K 0.2, P 1.1, B 0.1, H 0.4, M 1.35 s) and prints the before and after totals; `--check` fails on a row whose seconds disagree with its operators (ADR 0085, task 0262) | `python tools/hci_klm.py [--check]` from `blendity/` |
| `hci_label_audit.py` | Lists the string literals under `src/editor` that carry a shortcut the keymap does not produce (other tools' keys and mouse gestures skipped); `--check` fails when any remain, for the chain once round 274 moves them to `shortcut_text` (ADR 0085, task 0251) | `python tools/hci_label_audit.py [--check]` from `blendity/` |
| `hci_sweep.py` | The live sweep's report (task 0293) from the JSON `hci: the live sweep` writes (`BLENDITY_SWEEP_OUT`): counts by kind, by configuration and by screen, each finding once; `--check` against `tools/hci_sweep_baseline.json`, `--write-baseline`. Kinds since round 505: `no-key`, `small`, `covered`, `tab-order`; since round 509 `small` is a row at scale 1 and 26 px at 1.5, and the baseline is `{"elided": 2}`. |
| `bench.bat`, `bench_blender.py`, `bench_table.py` | Pass 13's table (task 0178): Blendity's stress rows beside Blender 5.2's, run headless on the same scenes, written into `docs/PERFORMANCE.md`; `BLENDER=path` overrides where Blender is, `BENCH_GPU=name part` which card | `tools\bench.bat [--quick]` on a quiet machine |
| `clean.bat` | Removes `build\`, the stress reports a run wrote (restoring `latest.md`), the inbetweening model's `.venv`; `--all` removes `dist\` and the model's training runs too | `tools\clean.bat` |
| `ptx_compile.cpp` | NVRTC driver that compiles the OptiX kernel to PTX (task 0097); with `--header=` it writes the committed `src/render/optix/optix_kernel_ptx.h` with the sources' hash and the OptiX version (task 0169) | by `optix_ptx_embed.bat` (or `build.bat` with CUDA and no committed header) |
| `optix_ptx_embed.bat` | Writes the committed OptiX PTX header after the kernel changes; needs the CUDA Toolkit (`CUDA_PATH`) and the OptiX SDK (task 0169, ADR 0054) | `tools\optix_ptx_embed.bat` |
| `inbetween/` | The AI inbetweening model's training and export (task 0128): `train.py`, `export_onnx.py`; `.venv/` and `runs/` are local-only (in `.gitignore`) | see `inbetween/README.md` |
| `moonray/` | `clone.sh` and `linux_build.sh`: fetch and build MoonRay on Linux for the bridge (tasks 0112-0114) | by hand, see docs/tasks/0112 |

Local-only, never committed: `inbetween/.venv/`, `inbetween/runs/`, `__pycache__/`, `build/`, `dist/`, the stress
reports beside `stress/results/latest.md`. `tools\clean.bat` removes them.

## Round 504: the survey's stress sections

`tools/perf_suite.py` runs `image_edit`, `sculpt_paint`, `sequencer`, `importers`, `unity_export`, `asset_windows` and
`cold_first_use` with the rest of `DEFAULT_SECTIONS` (`stress/stress_survey.inc`; round 511 saves the baseline that holds them).

## Round 555: a slice of a test group

- `BLENDITY_TEST_RANGE=lo-hi` and `BLENDITY_TEST_ALSO=text` (round 555): a run of `blendity_tests` takes only the tests numbered lo to hi, in their order, plus those whose name contains text - to find which earlier test leaves state behind for a later one (bisect lo-hi).

## Complex mesh editing
Use `python tools/bench_mesh_editing.py --baseline PATH --out SCRATCH` to run the dense-face and
many-object editing workloads. Add `--candidate PATH` for paired trials. See
[the fixtures and verification](../docs/perf/0624-mesh-editing.md).

- `python tools/bench_animation_rigs.py --exe <editor> --out <fresh scratch directory>` measures the editor's animation and rigging actions on generated control, humanoid and creature fixtures. See [task 0628's measurements](../docs/perf/0628-animation.md).

## Round 669: Texture and Editing pointer controls

Use the [round 669 replay instructions](../docs/perf/0651-texture-paint-controls.md) to verify Editing stack, mask, Textures, procedural-layer and Paint controls against saved outputs. The report includes a separate exact-key overlay and commands for both stock-editor drivers.

## Auto Colliders baseline (0934)

Use `py -3 -B tools/ac123/bench.py --help` for the freeze, run and summarize commands. See `docs/tasks/0934-baseline.md` for the separate console driver, configuration fields, Hub timing procedure and evidence format. Run `py -3 -B tests/ac123/benchmarks/test_bench.py` for synthetic checks.

## Blender Volume Group preview (round 1122)

In Blender Python, import `volume_preview` from the installed Live Link package. Use one scene and bindings approved locally for that project. After a fresh complete sync, inspect a group by its decimal ID. Never take the approval list from incoming data.

~~~python
effect = dict(id="42", label="Hall", purpose="post_processing", version=1,
              key="hall", fields={"exposure": {"type": "number", "value": 1.0}})
bindings = [("12", effect, True)]
with volume_preview.preview(scene, "12", bindings) as report:
    print(report.warnings, report.boundaries, scene.view_settings.exposure)
    # Make a synchronous camera preview here. Leave the scope before saving.
~~~

Use volume_preview.inspect_group(scene, "12", bindings) for a read-only report. Boundaries map member and part IDs to eight world-space corners. For a Blender POST_VIEW overlay, call report.draw() in the target viewport and refresh the report after edits. Curved shapes and hulls show oriented enclosing boxes. The preview samples a selected group at its configured weight, with no automatic camera tracking, fades or layer selection. Only exposure contributes. A separate calibrated capture sets its own exposure, so explicitly add report.exposure_ev to its requested base EV if desired.

See [the 1.2.4 baseline verifier](ll125/baseline/README.md) for the archived Live Link cases and isolated timing format (round 1124).

## Live Link replay

- Run python -B tools/ll125/replay/test_lab.py for offline compatibility and recovery probes.

### Live Link measurements

[Paired performance harness](ll125/metrics/README.md) runs a scripted driver under an exclusive lock and reports per-application samples and budget violations (round 1128).

### Visual capture diagnostics (round 1132)

Run `py -B tools/ll125/visual/visual.py CAPTURES` to list blockers and measured differences. See [capture preparation](ll125/visual/README.md) before comparing frames.

For a joined Live Link release, run Python 3 on a clean export with
`tools/unity_meta.py --check`, `tools/test_package_bridges.py` and
`tools/package_bridges.py --joined --out dist/bridges`. The last command requires matching
receiver discovery versions and Godot script and shader UID files. Without
`--joined`, the packager allows partial development trees with older discovery reports
and missing UID companions. Test installation separately in disposable projects.

### Live Link release evidence

- [Joined qualification](ll125/qualification/README.md) checks the 1.2.5 evidence inventory and review digest.

## Unity room smoke

Use [the room smoke instructions](artist126/hub/room/README.md) to check missing-texture recovery, mesh ownership, rendered ceiling pixels and stair deletion in a disposable Unity project (round 1163).

## Live physics and placement acceptance

Use `py -3 -B tools/artist126/walk/check.py --plan` to prepare the
[1248 capture](artist126/walk/README.md). Check a filled capture using the
joined `--revision` and `--run` ID.

## Godot room check

Follow the [Godot room instructions](artist126/hub/room_godot/README.md) for a disposable editor trial and standalone verification.

## Blender room transfer

Use the [Blender room trial](artist126/hub/room_blender/README.md) for Office Ceiling recovery and stair deletion in a factory-empty session (round 1284).

## Unreal room trial

Follow the [Unreal room instructions](artist126/hub/room_unreal/README.md) to stage a disposable editor and inspect the three transfer snapshots (round 1285).

The [Unreal room trial](artist126/hub/room_unreal/README.md) also supports an opt-in saved-level check in a separate offline editor (round 1312).

Use the [Unreal scene bake trial](artist126/hub/room_unreal/README.md) with the 1313 receiver to check saved packages and offline owner identities (round 1314).

## Blender paired recovery

Use the [paired Blender trial](artist126/hub/paired/blender/README.md) for disposable catalog and reload checks (round 1334).

- [Mansion capture pilot](ll125/visual/pilot/README.md) stages a disposable Unity URP project and coordinates the frozen two-shot diagnostic under a Hub grant.

- `artist126/hub/four/four1374/room.py` coordinates four native room probes in a disposable Hub trial. See its README for staging and watchdog requirements.

## Concurrent Godot room observations

See the [Godot lane instructions](artist126/hub/four/godot1376/README.md) for staged capture and verification.

- [Disposable volume sessions](ll125/volumes/SUPPLEMENT.md) documents four-peer supplemental launch and evidence requirements.

- [Mansion sampler diagnostics](ll125/visual/frozen.md#reading-sampler-controls) distinguish the Path seed from explicit raster null.

- [Native Mansion sampling replay](ll125/visual/frozen.md#native-sampling-replay-for-mansion) checks the frozen controls without a visual verdict.

- [Temporal shader probe](ll125/visual/temporal/README.md) checks a clock-only control separately from the scene.

## Godot texture shutdown diagnostics

See the [room log check and trial design](artist126/hub/textures1418/README.md).

## Godot sky isolation

See the [diagnostic arms and evidence requirements](artist126/hub/sky1443/README.md).

### Room performance comparison (round 1531)

Run `py -B tools/verification/budgets127.py PLAN.json RUNS.json` on the captures described in
[task 1531](../docs/tasks/1531-q1-capture-baseline-and-limits.md). Use `--baseline-only` to check the initial five launches separately.

## Connected Unity room trial (round 1532)

Run the connected room trial from a joined verification checkout with `py -B tools/verification/connected_room127.py NEW_DIRECTORY TESTS_EXE SENDER_EXE UNITY_EXE`. Use an absolute scratch path without spaces outside projects, a Hub slot with `ROOM126_SLOT_END` and the verification-only sender hook in `tools/artist126/hub/paired/sender/README.md`. Keep both captures, input stages, logs and receipt.

## UI coverage inventory (round 1652)

Run `python tools/test_coverage_map.py --check --widget-baseline` to compare exact widget keys with the tracked gaps. Use `--check --widgets` for strict coverage. The map reads literal registrations from the compiled source lists and recognizes selected interaction helpers. Named callbacks, generated registrations, dynamic labels and delegated routes need separate review. Repeated labels share one key. A rectangle lookup can count as a witness. The Libraries preference `Download...` requires the enabled click and request assertion.

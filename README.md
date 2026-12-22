# Blendity

**Blender's modeling, UVs, materials, rendering, rigging and animation, driven like Unity.** Blendity is a free 3D
editor written in C++17. Its windows, navigation, shortcuts, Inspector and Play mode follow the Unity editor;
underneath, its meshes, Edit Mode tools, UV unwrapping, Principled materials, renderers, skins and IK follow Blender's
design and source code. A built-in **Learn** tab teaches each part with short interactive lessons.

![The Blendity editor: a Blockout room with a double door, a grid window and an arched window](docs/images/editor.png)

| Gaussian splats in the Scene view | Sculpt Mode |
|---|---|
| ![A cloud of 100,000 Gaussian splats, imported from a PLY file, in the Scene view](docs/images/splats.png) | ![A sphere sculpted with brushes in Sculpt Mode](docs/images/sculpt.png) |

![A path-traced render: a metal teapot, a glass sphere and a glowing ring](docs/images/rendered.png)

*The pictures are from the current build; the scenes are made by console commands.*

## Download

See [what changed in Blendity 1.2.3](CHANGELOG.md#blendity-123).

Blendity is free. You don't need Blender or anything else: the installer brings everything it uses.

| Your computer | Download |
|---|---|
| Windows 10 or 11 | **[Download for Windows](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-Setup-Windows.exe)** |
| Mac with an Apple chip (M1 or newer) | **[Download for Mac](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-macos.dmg)** |
| Linux (Ubuntu 22.04 or newer, Fedora, Mint...) | **[Download for Linux](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-linux-x86_64.AppImage)** |

Step-by-step install help for each system (including the "Windows protected your PC" and macOS first-run messages) is
in **[docs/INSTALL.md](docs/INSTALL.md)**. Every version is on the
[Releases](https://github.com/EmilianoManaloIV/blendity/releases) page. Macs with an Intel processor aren't supported.

## What you can do

- **Block out** rooms and buildings: Blockout pieces that add to or cut one mesh, rooms, styled doors and windows,
  stairs, arches and columns; SketchUp-style drawing and Push/Pull.
  - **[Draw](docs/guides/drawing.md)** with brushes, guides, an eraser and layers on paper or over a scene or game camera in Window > Draw.
  Narrow docks adapt to the actions in the current tab. Local material search stays available beside the [online catalog](docs/guides/online-materials.md).
  [Adjust stair returns, columns, frames and room shells](docs/guides/blockout-architecture.md) directly in the Scene.
  - [Check the drawing target](docs/tasks/0857-drawing-context.md#reading-the-drawing-context) and active layer before drawing.
  Offset Face moves a flat cap along its normal while keeping tapered walls on their planes.
  Isolated referenced mesh boxes can keep authored side UVs and corner paint on the Field path.
  Bend individual Blockout pieces along a path with the Curve modifier.
  Preview Auto Colliders across objects, filter failed fits and compare the selected cost with the full ready set.
  [Fit L stairs, porticos and pergolas](docs/guides/blockout-architecture.md) with Scene handles and numeric controls.
- **Model** with Blender's Edit Mode tools (extrude, inset, bevel, loop cut, knife), a modifier stack, and
  **sculpt** with brushes, DynaMesh and Dyntopo.
  In Face mode, pick a triangle and choose **Select Surface** to include the entire connected flat patch. Material slots, UV seams and internal edges stay intact.
  Select the flat top of a boss or the floor of a pocket and use **Delete and Heal** to restore the surrounding plane. Choose one convex face with a single ring of perpendicular quad walls on a closed mesh.
  In **N-gon Mode**, click a flat face or box its dot. Use **Mesh > UV > Mark Sharp + Seam** to harden and cut the visible edges together, or **Clear Sharp + Seam** to remove both marks.
  On two-core systems, heavy automatic overlap checks after large edits wait briefly for the geometry to settle (round 669).
  [Find Inspector properties](docs/tasks/0851-inspector-fields.md#using-the-inspector), reset fields and enter local lengths or angles.
  [Review recent actions and jobs](docs/tasks/0853-console-actions.md#using-console-actions) in Console.
  [Read Blockout dimensions](docs/tasks/0855-modeling-handles.md#using-the-handles) before dragging and choose between overlapping handles.
  [Check render and bake status](docs/tasks/0859-render-status.md#reading-results) and compare CPU and GPU bake work.
  [Review scene destinations and model files](docs/guides/projects.md#check-a-destination) before replacing them.
  [Switch panels in My Tools](docs/tasks/0862-customization.md#using-my-tools) even in a narrow window.
  [Choose a model export](docs/guides/projects.md#choosing-a-model-export) and check its scale, material files and animation limits.
  [Preview automatic colliders](docs/tasks/0871-compound-colliders.md#using-auto-colliders) on a static mesh before using them in Jolt Play.
  Choose Advanced Preview to inspect pending collision parts and set per-part materials, layers and triggers (round 956).
  [Check a glowing panel](docs/guides/lighting.md#checking-a-glowing-panel) against a neutral floor in Preview Lighting.
  [Set up room probes and mirrors](docs/guides/lighting.md#reflections) and check the cost in each view.
  Compare [Auto Collider profiles](docs/tasks/0947-profiles.md#choosing-a-profile) by part count and maximum error.
  Select Overlaps in Face Mode switches to Vertex Mode and selects the reported endpoints (round 675).
  Undo after Duplicate or Delete restores the previous object selection and active object (round 884).
- **Unwrap and texture**: a UV Editor, Principled and toon materials, layered procedural textures, painting on the
  model, face-corner paint that survives mesh editing, and texture baking.
  Textures cards follow paint Undo and Redo (round 639).
  [Six procedural finishes](docs/guides/procedural-finishes.md) add editable brick, tile, fabric and stone patterns under Textures > New.
  [Quick and Compact UV packing](docs/guides/uv-packing.md) preserve orientation or try several row widths.
  Recreated materials can be assigned at the original path immediately after they are saved (round 671).
  [Online materials](docs/guides/online-materials.md) in Window > Materials lets you preview and download CC0 textures from ambientCG into your project.
  Materials and Textures identify [Slot 0 before assignment](docs/guides/online-materials.md).
  [Choose a material provider](docs/guides/online-materials.md) for credited Poly Haven materials or source-checked Wikimedia PNGs through Openverse.
- **Light and render**: a realtime rasterizer and a path tracer on the CPU or a Vulkan graphics card, baked
  lightmaps and probes, Gaussian splats (PLY, SPZ, glTF).
  The console reports unavailable camera view transforms and keeps the current view (round 657).
  Vulkan device creation supports the advertised portability subset (round 616).
  On Vulkan, mesh storage can be reused without disrupting baked lighting on other objects.
  The built-in CPU ray tracer uses less memory when preparing large splat clouds (round 629).
  The Lighting window shows the active update mode first and reveals the full bake counts on hover.
  Selecting Low releases oversized shadow planes in CPU viewports (round 631).
  CPU viewport shadows reuse stationary depth while a moving caster stays within the same fitted bucket (round 672).
  Find and apply Low, Medium or High Viewport Quality from the command palette.
  Scroll through every matching command and check what Unwrap needs before running it.
  The World HDRI picker can use a generated UV Grid or Color Grid to light the scene.
  A procedural texture selected for the World updates its sky and lighting when the texture changes.
  The physical Sky world's Sun Elevation and Sun Rotation position its sun when there is no enabled Directional Light.
- **Rig and animate**: bones, IK, automatic weights, a dopesheet and curves, a Sequencer, walk cycles, spring bones.
- **Inspect Auto Colliders** in the Scene view with collision wires and labeled observations (round 954).
- **Edit Auto Colliders** by part, lock a shape, split a box or join matching neighbors. Mark protected openings and excluded faces (round 955).
- **Work with other tools**: import and export OBJ, FBX, glTF, STL, PLY and USD; Unity packages and scenes, VRM and
  MikuMikuDance characters; **Live Link** to Blender, Unity, Godot and Unreal.
  Godot Live Link can replace static compound collision with native shapes and overlap areas. Configure matching layers and physics materials in the Godot project.
  Unreal Live Link accepts static Auto Collider sets with per-owner channel and trigger settings (round 964).
  Blender keeps compound collider data as metadata only (round 0965).
  Unity saves linked meshes under `Assets/Blendity Live Link/Meshes/`.
  Unity Live Link receives static Auto Collider parts with triggers, physics materials and layer masks.
  Unity Live Link applies completed Blendity lightmaps from `Assets/Blendity Live Link/Lightmaps/`.
  Invited peers can edit shared scenes and notes with recoverable local revisions.
  Participant-specific replicas can withhold hidden objects and shared geometry.
  A shared Scrum board tracks assignments, sprints and linked scenes.
  Project Git tracks staged and working files and exposes whole-file conflict versions.
  Review staged paths before committing. A separate push sends committed history to the displayed remote.
  [Project folders and recovery](docs/guides/projects.md) keep the active scene with its assets and offer ten-minute recovery copies.
  [Blendity Hub](docs/guides/projects.md) lists pinned projects, recent folders, available updates and release notes.
  GitHub project operations support HTTPS cloning, private repository creation and draft pull requests.
  Shared projects support private join links, nearby passcode rooms, optional HTTPS rendezvous and a host-set participant limit.
  Open Window > Network to host, discover and join sessions on the same LAN and see connected peers.
  - **Steam Workshop**: [import installed characters and maps](docs/guides/workshop.md) from loose files or VPKs.
  Pose classic SFM characters with their bones and materials.
  Import classic BSP maps with terrain, brush models and placed props.
  Half-Life: Alyx and CS2 characters retain supported skins, materials and textures.
  Immediate Unity reimport reuses metadata checks after verifying the current asset index (round 673).
  Their compiled maps bring in world geometry and placed props.

The full list, stage by stage, is in **[docs/FEATURES.md](docs/FEATURES.md)**.

## Your first minute

1. Install and open Blendity. It starts in a sample scene; your work is saved in **BlendityProject** in your home folder.
2. Press **F1** for the **Learn** tab, or pick a stage from the **Layout** dropdown (top right).
   The shortcut shown beside **Help > Learn Blendity** opens help for the focused control or current task. During a Blockout resize, release the handle or cancel to see the full lesson.
   Try [Auto Colliders](docs/guides/auto-colliders.md) on a crate, two rooms and stairs.
3. **Alt+drag** orbits, the **wheel** zooms, **W / E / R** move, rotate and scale, **Tab** enters Edit Mode,
   **Ctrl+P** plays, and **Ctrl+K** finds any command by name.
   Use **Window > History** to check where Undo applies. Image edits and scene changes have separate histories.
   Switch rotation and scale shortcuts under **Edit > Blender Transform Keys**, or revisit the keyboard presets under **Help > Welcome**.
   Press and release **Alt** by itself to focus the menu bar. Alt chords preserve the current keyboard focus.
   4. In Preferences, press **Tab** or **Shift+Tab** to move between controls. The field you are editing stays in view when settings change the layout.
   5. Under **Guidance and spacing**, try **Brief tooltips**, **Status hints**, **Viewport labels** and **Roomier rows**. **Reset Guidance** restores just these four defaults.

## Learn more

- **[The manual](docs/MANUAL.md)** - the work stage by stage, with examples.
- **The Learn tab** (F1) - interactive lessons with Try-it buttons.
- **Animation and Sequencer** show the frame above the tracks. Hover there to check the clip or sequence before editing.
- [Motion Library](docs/guides/motion-library.md) — Find an original walk or a wave, review local motion packets and open Mixamo in your browser.
- [Motion Library](docs/guides/motion-library.md) — Preview on a neutral or selected skeleton, check mapping and save to a separate clip.
- [Motion Library](docs/guides/motion-library.md) — Use Motion Layer in Sequencer to add an upper-body gesture to a walk, fade it and bake a separate clip before IK.
- **Version Control** — inspect and commit project changes, resolve scene conflicts, and review GitHub pull requests in a dockable panel. [Guide](docs/guides/version-control.md)
Repository setup previews the project's `.gitignore`, and History shows branch and merge edges with selectable commit details.
- **The books** (PDF, attached to every release): [User Guide](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-User-Guide.pdf) and
  [Architecture and Engineering](https://github.com/EmilianoManaloIV/blendity/releases/latest/download/Blendity-Architecture.pdf), each ending with the full reference list.
- **For developers:** [ARCHITECTURE.md](docs/ARCHITECTURE.md), [decisions/](docs/decisions/) (ADRs),
  [PERFORMANCE.md](docs/PERFORMANCE.md), [USABILITY.md](docs/USABILITY.md), [requirements.md](docs/requirements.md)
  and [AGENTS.md](AGENTS.md) (engineering standards and handoff).
- **Known limits and what changed** in each version: [CHANGELOG.md](CHANGELOG.md).

## Build from source

You only need a compiler; the small libraries Blendity copies from Blender are in `extern/`.

```bash
build.bat release all            # Windows: finds Visual Studio / Build Tools automatically
```
```bash
./build.sh release all           # Linux (g++ + libx11-dev) and macOS (Xcode command line tools)
```

Blender's prebuilt libraries (faster rendering, denoising, video export), CMake and the other options are in
**[docs/BUILDING.md](docs/BUILDING.md)**.

<!-- The unit-check count: the pass write-up updates this one line (tools/dev/changelog.py fold --checks). -->
Each build is tested: `blendity_tests` (197702 unit checks in 4654 tests with Blender's libraries), on Windows, Linux and
macOS by GitHub Actions.

## License

Source: **GPL-2.0-or-later**, the same as Blender (`LICENSE`). **Binaries are distributed under GPL-3.0-or-later**,
because they include libraries under other compatible licences; the details are in
[licenses/README.md](licenses/README.md) and the people and projects Blendity follows are named in
[CREDITS.md](CREDITS.md). Your scenes, meshes, textures and renders are yours.

Anthropic's Claude Code helped build Blendity through 1.0.0. Development continues with OpenAI Codex under the owner's direction and review. The program
itself runs no AI except an optional, local download. See [docs/AI_DISCLOSURE.md](docs/AI_DISCLOSURE.md).
[Privacy and network access](docs/PRIVACY.md) explains update checks, peer connections and GitHub transfers.

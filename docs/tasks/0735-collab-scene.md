# 0735: Shared scene records and local object identities

- **Status:** independently approved for Hub integration
- **Authorization:** owner-approved shared-project plan, Hub assignment 0735 on #535 at 8202e426. Owner lifted the feature cap.
- **Requirements:** R-01, R-04, Q-03, Q-04, C-01, C-02
- **Decisions:** ADR 0167 (Hub), ADR 0111 (binary scene resources)
- **Implementation:** assigned scene adapter worker
- **PR:** Hub integration

## Goal
Share edits to distinct scene objects, transforms and materials while retaining the native scene representation.

## Scope
Adapt native scene snapshots to ordered Store keys and back. Hub owns editor, storage, transport, registration and joined builds.

## Likely files
- src/scene/collab_scene.h and .cpp
- tests/test_collab_scene.cpp and the round changelog fragment

## Acceptance criteria
1. Reconstruct the original native bytes, including binary meshes and material settings.
2. Carry stable object UUIDs over edits and map hierarchy and camera references to local IDs on application.
3. Distinct existing object, transform and material edits change independent keys. All edits to one mesh share a key.
4. Retain unsupported graphs as one scene-wide value. Reject inconsistent mixed records atomically.
5. Encode an owned snapshot without reading the live editor scene.

## Tests and checks to run
Focused adapter tests against real native serialization and loading. Hub runs the joined scene and editor groups on Windows and Linux and the publication chain. No geometry operations change.

## Risks and edge cases
Resource indices depend on traversal order. Preserve aliasing, object order, arbitrary legacy fields and binary spans. Opaque references must keep their native IDs.

## Documentation to update
Round 735 changelog fragment. Hub owns the shared ADR and guides.

## Outcome
The scene adapter uses the existing native writer, binary span finder and native loader in src/scene/scene_io.cpp. The public entry points are in src/scene/collab_scene.h.

### Record layout and conflict scope

- Keep one UUID-to-local-ID map per shared scene. The first capture assigns UUIDs to objects, including legacy objects. Apply an accepted revision before editing on a new peer. Keep its returned mapping with that scene, discard bindings on unrelated project/scene replacement, and publish the updated map only after successful capture/installation. A revision includes canonical numeric hints for exact local-native reconstruction. Parent and active-camera references follow UUIDs across local renumbering.
- The settings key keeps the native scene prefix. A layout records native resource and hierarchy order, object identity and parents. Each object has separate metadata/component and local-transform keys. Materials and meshes use the UUID, component ordinal and (for materials) slot of their first referring object. Repeated slots and null slots retain their native indices. A complete binary mesh chunk and its attributes share one resource key.
- The semantic graph admits empty objects, MeshFilter, MeshRenderer, Light and Camera. Sketch canvas references, sequences, Unity links, point clouds, rig/animation/modifier references, custom components and unknown resource topology use a single opaque record with the native bytes and identity table. Applying an opaque scene installs source-local IDs and returns fresh UUID bindings. A changed layout takes a whole-scene commit. Once accepted, a supported graph can publish semantic keys again.
- If either the base or proposed revision includes scene/opaque, hold a scene-wide lock and resolve representation changes as a single group. The decoder rejects mixed representations. Within a supported layout, diff exact keys for leases and merges. Referencing aliases point at one material or mesh record. The enclosing project owns scene identity, annotations and pins.

### Peer display

- Use apply for trusted native data and apply_remote for peer revisions. Initialize built-in components on the editor thread before dispatching workers. Capture using Scene::clone() on the owning thread and transfer the detached scene to encode. The native clone copies editable materials while retaining copy-on-write meshes and point clouds.
- Preflight peer-native bytes before the loader, including block grammar, parent order/depth, active camera, mesh/material references, binary spans and section sizes, vertex and face counts, and aggregate allocation estimates. Limits include 64 MiB of encoded/native data, a 128 MiB accounting budget for admitted geometry and graph elements, 8,192 each of objects, materials and meshes, hierarchy depth 128, and one million vertices or faces per mesh. These are peer-admission limits, not a process-memory bound.
- Detached display validation checks the supported component set, finite reflected numbers, relevant integer ranges, render size, and the external renderer choice. It accepts built-in grids and local image/material paths admitted by the caller. The AssetAdmission callback must verify the resolved project-root containment, resource identity and dependencies of each file, including referenced material assets. Without it, file-backed resources are refused. Unsupported types, executable inputs, path traversal, absolute paths and device names are refused for peer display. Declined revisions remain available in storage. Normal project save/load is unchanged.

### Verification

The independent test engineer wrote the original five native scene tests. The complete focused MSVC suite in tests/test_collab_scene.cpp passed 88 checks, including the review regressions for metadata count limits, recovery of semantic keys after an object addition, and an ordinary project folder named components. It links the dependency-free #535 source-equivalent object bank from the completed C:/b697dep build (git diff against the base for src, extern, build.bat and tests was empty). The runner, per-run project/cache/trash, compile log and focused.log live under the worker's temporary bl0735-check directory. Independent read-only review approved the corrected candidate. GCC C++17 syntax checks passed on the production and test sources (two existing warnings in shared test headers). The changelog checker accepted all 29 fragments. Shared editor/Store/transport checks and platform suites belong to Hub.

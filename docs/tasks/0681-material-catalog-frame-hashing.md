# 0681: Avoid rehashing unchanged material catalog entries

- **Status:** in review
- **Authorization:** The owner granted standing approval for task specs and ADRs within the active performance goal on 2026-12-04 Pacific, while more than 10% of the weekly Codex allowance remains.
- **Requirements:** R-04, Q-07.
- **Decisions:** Preserve asset identity, sorted listing, material names, and exact-path redirects. ADR 0164 defines the catalog invalidation contract.
- **Implementation:** Asset implementer with independent testing and review. The Hub owns build slots and publication and checks overlaps with tasks 0671 and 0673.
- **PR:** Pending. Targets main.

## Goal

Reduce stable editor frame work in a project with many loaded material assets. Keep material renames and catalog updates visible at the same time as today.

## Scope

- In: Measure the asset library signature, sorted catalog rebuild, and the material name synchronization loop separately. Prototype reusing the sorted list when a precise catalog change marker proves that its keys and shared material pointers are current.
- Out: Skipping synchronization for mutable material names, delaying renames, changing file watching or search rules, changing material contents, and weakening the deletion or recreation contract.

## Likely files

- `src/scene/scene_io.cpp`, including `loaded_material_assets` and each insertion, removal, replacement, clear, and retarget route.
- `src/editor/project_window.cpp` for observation of existing frame behavior.
- `tests/test_assets.cpp`, `tests/test_editor.cpp`, and `changelog.d/0681-material-catalog-frame-hashing.md` if retained.

## Acceptance criteria

1. Reproduce the full stable signature traversal with the editor idle. Measure signature, rebuild and name synchronization separately at one, 1,000 and 10,000 loaded entries. Use generated scratch assets and confirm those entries are loaded rather than merely present on disk.
2. Verify identical sorted keys and pointer identity when adding, deleting, moving, replacing, restoring or reopening assets. Include a material name change without a catalog membership change, file name collision handling, two projects, Undo and Redo, and deletion followed by exact-path recreation. Preserve foreign material refresh and Unity reimport.
3. Verify zero repeat signature walks on the unchanged path with a conservative catalog marker, no later frame for a visible change, and repeatable benefit on the two-core 8 GiB no-swap profile. Compare both run orders and retain stock if the stable cost or gain is too small or the mutation contract cannot be proved.

## Tests and checks to run

- Run the same-path recreation and Unity material regression cases alongside the focused catalog and rename tests. Run affected assets and editor groups on both Windows variants and Linux.
- Pair idle work and one changed-catalog frame in the quiet window. Compare sorted list and saved scenes. Record cold rebuild and small-project controls.

## Risks and edge cases

- The asset library and the sorted vector can retain pointers to the same mutable material. A change to a name can leave all pointers unchanged.
- Renames can update whole directory prefixes. A move that fails must not publish membership from a failed file operation.
- A generation at the wrong abstraction level can miss a write. Inventory all structural mutation sites and centralize updates where the existing access paths permit it.

## Documentation to update

- Record counts, timing and mutation evidence. Add an ADR for a changed invalidation contract and a performance changelog fragment for retained work.

## Outcome

The published Unity stack calls material name synchronization before drawing each ordinary frame. The synchronization reads the sorted material vector and checks names. Before returning that vector, the asset library hashes every path and material pointer even when the membership has held still. This source path establishes the recurring work. The share of frame time and the cost of an exact alternative remain to be measured. [Frame call](../../src/editor/editor.cpp) · [Name synchronization](../../src/editor/project_window.cpp) · [Catalog signature and mutations](../../src/scene/scene_io.cpp) · [Exact recreation and older snapshots](0671-material-path-recreation.md)

The exact #525 baseline ran both executable orders in a quiet two-core, 8 GiB, no-swap window. At 10,000 loaded entries the stable signature visited all 10,000 entries on every measured frame and rebuilt zero entries. Its two probe medians were 0.281–0.282 ms. Name synchronization took 0.081–0.087 ms, and ordinary frame medians were 0.719–0.724 ms. At 1,000 entries the signature medians were 0.019–0.020 ms. At one entry both signature medians rounded to 0.0001 ms. Each phase contributes 60 steady frames. The probe also recorded cold load, add, rename and the frame after rename in scratch. This supports an exact candidate trial at the dense size with smaller catalog controls. Candidate gain and the complete mutation contract remain unverified.

Raw receipts are in scratch `0681/receipts/baseline-a`. The separate quiet-window receipt counted zero interfering builds or tests.

The dependency-free Linux relink reproduced the #525 stock app and test binaries byte-for-byte. The candidate app and tests built from the frozen patch with matching headers and flags. The two test executables each passed 210 focused checks across the catalog and rename fixtures, same-path material recreation and Undo/Redo, Unity material reimport and GUID index maintenance. The direct occupied-destination retarget case passed in both executables. The exact unchanged and changed-catalog timing and the Windows suites are still needed. [Catalog mutations](../../src/scene/scene_io.cpp) · [Asset regression group](../../tests/test_assets.cpp)

The raw checks and bin provenance are in scratch `0681/candidate-trial/hub-build-and-check.log` and its separate regression receipt directory.

The uninstrumented ABBA trial on two cores and 8 GiB used 60 steady frames per arm. At 10,000 loaded materials, the two stock→candidate medians were 0.8808→0.4395 ms and 0.8230→0.4410 ms. Ordinary p95 moved from 1.0258→0.4778 ms and 0.8702→0.4678 ms. The 1,000-entry controls improved by 0.0153 and 0.0199 ms in median. Single-entry medians went from 0.3319 to 0.3375 ms and 0.3302 to 0.3331 ms. The traces recorded zero repeated candidate signature walks, kept per-frame name synchronization, and rebuilt on actual seed, add, and rename only. Both lanes matched the exact sorted-key file and serialized scene for all three sizes. Changed-catalog time was more variable than steady time, including trace add regressions of 0.35 and 0.70 ms in the dense control. Preserve that result when reporting the improvement.

The local adoption gate now has paired performance and exact output evidence. Full Linux and Windows mutation suites remain required before publication. The raw paired receipts are in scratch `0681/candidate-trial/receipts/trial-a-{ordinary,trace}`. Zero interfering builds or tests in the timing window. [ADR 0164](../decisions/0164-material-catalog-invalidation.md)

The official optional-library Windows app and test builds passed on MSVC 14.51.36231. The exact #525 candidate passed 210 focused checks, 3,787 assets checks and 4,466 editor checks. Source and executable hashes were verified again after the tests. The receipts are in scratch `win-builds/0681-opt/20261204-121846-41324`. Dependency-free Windows and the combined Linux checks remain pending.

The dependency-free Windows app and tests passed on the exact #526 baseline plus the two reviewed material-catalog files, using MSVC 14.51.36231. The test executable passed 210 focused checks, 3,744 assets checks and 4,440 editor checks. Its result includes the overlap-marker stack that precedes this round. Both changed source blobs and the two executable hashes were rechecked after testing. The receipts are in scratch `win-builds/0681-526-dep/20261204-125151-49848`. The combined Linux checks remain pending.

The combined dependency-free Linux app and tests passed the complete assets and editor groups. The exact #526 reference passed 3,668 assets and 4,440 editor checks. The candidate passed 3,749 assets and 4,440 editor checks, including all four task-specific asset cases. The first scratch run omitted tracked fixtures. The retry archived the exact `tests/fixtures` inputs and used the same verified executables in fresh scratch roots. Joined paired editor stress remains pending. The complete retry receipt is in scratch `0681/joined-526/receipts/units-b`.

The combined quick editor stress control passed in stock and candidate. Each executable completed 1,500 frames and 2,674 events with no crash, stale pictures, or missed changes. These were untimed correctness runs. The archived reports and exact executable receipts are in scratch `0681/joined-526/receipts/stress-correctness-a`.

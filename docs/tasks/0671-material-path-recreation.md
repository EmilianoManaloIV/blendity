# 0671: Make a recreated material available at its original path

- **Status:** in review
- **Authorization:** The owner approved the performance and correctness batch in the Blendity Hub on 2026-12-03.
- **Requirements:** R-04
- **Decisions:** None needed. Preserve the existing asset deletion, redirect and file-write contracts.
- **Implementation:** Asset-library implementer with independent testing and review. Independent of tasks 0669 and 0670.
- **PR:** Pending. Targets main.

## Goal

After deleting a native material and creating a new material at the same path, assign the new material immediately in the same session.

## Scope

- In: Make a successfully recreated native material available through exact-path lookup. Add a regression through the normal create, delete and assign commands.
- Out: Filesystem polling, texture changes, Unity import behavior, ancestor redirects and changing undo semantics for the deleted asset.

## Likely files

- `src/scene/scene_io.cpp`, in the successful creation branch of `create_material_asset`.
- `src/scene/material.h` and `src/editor/unity_gloss_ui.cpp` to preserve the recreated asset boundary across history and explicit Unity refresh.
- `tests/test_assets.cpp` and `changelog.d/0671-material-path-recreation.md`.

## Acceptance criteria

1. In one scratch editor session, assign a named material, delete it, recreate a new material with the exact filename and assign it again. Verify that the second assignment uses the new material pointer and contents.
2. Deletion continues to hide the material before successful recreation. A failed write leaves its redirect intact. Preserve unrelated material and ancestor redirects and existing package reimport behavior. Undoing an old deletion must restore its previous inline instance without mutating the new asset at the same filename.
3. Confirm that the saved object's material reference points to the recreated file and resolves after a fresh open.

## Tests and checks to run

- Re-run the headless console journey and exercise exact lookup after failed writes and for unrelated redirects.
- Run local Windows and Linux assets and editor groups, and the full hosted suite. For the failed-write case, temporarily occupy the exact new file path with an empty directory in scratch, attempt creation, then remove that fixture directory and verify the original tombstone still hides manually restored bytes.

## Risks and edge cases

- Reviving a directory or clearing redirects before a successful write could expose other deleted assets.
- A rename redirect can point to a different material. Preserve that behavior for paths outside the exact recreated file.

## Documentation to update

- Add the round changelog fragment. Record the failing and corrected commands and test results here.

## Outcome

On the published stack at `de24c897`, a single headless process ran `newmat TombstoneReuse`, `assignmat Assets/Materials/TombstoneReuse.mat 0`, `deletemat Assets/Materials/TombstoneReuse.mat`, `newmat TombstoneReuse` and the same assignment again. The first assignment succeeded. The second creation wrote the exact original path. The second assignment warned `no material asset`. Asset lookup checks the deletion redirect before the library, while the successful creation path inserts the new object without removing that exact redirect.

Raw reproduction: `0666/material-recreate/current.log` in the scratch evidence directory. [Asset creation and lookup](../../src/scene/scene_io.cpp) · [Console entry points](../../src/editor/editor_commands.cpp)

A second native run establishes the undo invariant on the current editor. It assigned the old material to Cube, edited roughness three times to 0.3, stepped a frame, deleted it, stepped a frame, created a new material at the same path, and undid the delete. The saved restored scene contains the 0.3 inline material while the recreated file retains its default 0.5 roughness. Undo normally relinks scenes with permission to apply values from snapshots. Simply clearing the exact deletion tombstone could let the old snapshot write over the newly created asset. Keep this fixture red against that regression. Evidence is in `0666/material-recreate/undo-before-code-change.scene`, `undo-recreated.mat` and `undo.log`.

The same dependency-free Windows release source reproduced the failed post-recreation assignment and passed the existing Undo control in two isolated headless processes. The logged original slot assignment precedes the warning, and the material file exists at the original name. The restored Windows scene retains 0.3 roughness while the new file retains 0.5. Evidence is under 0666/material-recreate/verified-windows-1twdbjl3.

The candidate preserves the recreated asset's redirect cutoff when rereading a foreign material. The editor also checks that cutoff when applying an explicit Unity refresh or measured gloss update to an Undo or Redo copy. This preserves ordinary reload while protecting older same-path states. Windows with optional libraries passed all 62 focused assertions, 3,690 asset checks and 4,481 editor checks. Dependency-free Windows passed 62 focused assertions, 3,647 asset checks and 4,469 editor checks. The focused coverage includes direct foreign reload and `unity rematerials` after two deleted-path entries are revived. Both fixtures verify that the previous material returns inline and the current Unity file and shared asset retain the new values. The standalone Linux release built the app, tests and stress executable and passed all 62 focused assertions, 3,652 asset checks and 4,447 editor checks. The staged product input manifest on top of PR #523 matches the combined Windows build tree. Both Windows variants passed 62 material and 346 shadow checks. The optional-library package passed 3,690 assets, 6,724 animation and 4,486 editor checks. The dependency-free package passed 3,647 assets, 6,720 animation and 4,463 editor checks. Both editor variants ran the same 361 named tests as the shadow parent. The combined Linux release built the editor, tests and stress executable. It passed 62 material, 346 CPU shadow, 3,652 asset, 6,724 animation and 4,447 editor checks. Stock and candidate editor stress both completed 1,500 frames and 2,674 events with zero crashes, stale pictures or missed changes. The shared-machine stress is correctness evidence.

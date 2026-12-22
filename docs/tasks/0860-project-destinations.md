# 0860: Project destinations, recovery and file exchange

- **Status:** in review
- **Authorization:** Hub assignment for the approved studio pass, base bf1ec7ae
- **Requirements:** [R-06](../requirements.md) and the [project workflow](../guides/projects.md)
- **Decisions:** ADR 0123 and 0134. No format or persistence redesign.
- **Implementation:** project implementer
- **PR:** [#548](https://github.com/EmilianoManaloIV/blendity/pull/548)

## Goal
See where a project, scene or model will go and when existing data may change. Cancel safely, recover a working copy and reopen the intended project.

## Scope
- Include Hub, Project, dirty scenes, incremental saves and recovery, missing resources and model exchange.
- Exclude new file formats, automatic dependency rewriting, version control and launching another editor in tests.

## Likely files
- [Project Hub](../../src/editor/project_home.cpp), [Project window](../../src/editor/project_window.cpp), [model exchange](../../src/editor/editor.cpp)
- [Editor tests](../../tests/test_editor.cpp)

## Acceptance criteria
1. Project actions and model exchange identify their destination and replacement consequences.
2. Cancelling a pending action preserves existing file bytes and dirty work.
3. Independent project roots reopen their own saved scenes. Recovery and missing resources leave originals intact.
4. A representative export can be imported into a scratch project without side effects on the source.

## Tests and checks to run
- Exercise Write Files by its recorded label in the export confirmation. Use the actual pointer click and verify both OBJ and MTL bytes change. Preserve the Cancel checks. Keep the test registration visible to the coverage map (ADR 0166).
- Hub runs BLENDITY_TEST_FILTER=0860, affected editor and asset groups on Windows and Linux, full CI per ADR 0134.
- Editor stress and the existing file exchange checks. No mesh algorithm changes.

## Risks and edge cases
- Similar folder names, relocated projects, untitled scenes, stale paths, sidecar files, unsupported extensions and dependency-free builds.

## Documentation to update
- changelog.d/0860-project-destinations.md with README and usability entries, project guide as needed.

## Outcome
The [manifest resolver](../../src/core/project_files.cpp) reports a recorded but unavailable entry separately. Startup leaves it intact and opens an unsaved starter scene. An explicit scene argument retains precedence. Save Project still reserves a fresh name for external, recovered and untitled scenes. The [Hub](../../src/editor/project_home.cpp) names the project and save effect. Project distinguishes unavailable folders and empty searches.

In the built-in Save As prompt, [text field blur](../../src/editor/ui.cpp) commits text on mouse down. Treating every commit as submission previously saved even when pressing Cancel. Only Save or Enter now submits a name. An existing scene requires a separate Replace click. Save preparation follows the choice. A pending New/Open action still needs to be repeated after using the fallback name prompt, which already drops the waiting action.

The [Import Preview](../../src/editor/assets.cpp) names the receiving scene and project assets. Model export warns about [companion files](../../src/scene/export.cpp) and requires explicit confirmation for the built-in fallback or an existing model destination. Direct console export remains an explicit command. Confirmation does not lock the destination or enumerate every possible generated texture.

Four editor fixtures exercise distinct projects sharing names, missing entry restoration, Save As blur and replacement, two checkpoints and a recovered copy, and OBJ plus MTL through file review and import preview. They run in headless scratch roots and exercise the startup scene selection code directly. Platform pickers and launching another process require manual verification.

Independent source review approved staged tree 2adb6250. Changelog applicability, whitespace and both HCI audits passed. The coverage map reported 400 entries with none empty. Hub owns execution, combined checks and publication.

### Immediate retry after Cancel
The Windows run at 4a426bf3 reported 12 failures across the recovery and export fixtures. Both retried a cancelled dialog before an intervening frame. Check that explicit close allows an immediate fresh request, while clicking outside still dismisses a popup. Verify the original scene bytes, exported model and sidecar, and preview cancellation before the successful import. Repeat the 0860 filter on the joined build.

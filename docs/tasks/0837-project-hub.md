# 0837: Blendity Hub

- **Status:** in review
- **Authorization:** Owner assignment to organize projects at different locations and show available updates and a changelog.
- **Requirements:** R-01, R-07
- **Decisions:** ADR 0184
- **Implementation:** Assigned editor worker, Hub verification and independent review
- **PR:** [#544](https://github.com/EmilianoManaloIV/blendity/pull/544)

## Goal
Reopen projects by path and see release information from one startup surface.

## Scope
Extend Projects and Recovery with local project bookmarks, pinning, removal and release history. Keep separate editor launches and the current updater. No file migration or installation policy changes.

## Likely files
- src/editor/project_home.cpp, editor.cpp, editor.h, updater.cpp and src/core/project_files.cpp and header
- tests/test_editor.cpp

## Acceptance criteria
1. Interactive startup and File expose the Hub. Explicit scene launches keep their existing flow.
2. Distinct folders persist and can be pinned or forgotten without touching project data. A missing folder cannot be launched.
3. Show installed and available builds, check status and access version notes. Preserve recovery and GitHub actions.

## Tests and checks to run
Run 0837 and 0835 filters and editor group on Windows and Linux through Hub, then full CI. No geometry changes.

## Risks and edge cases
Concurrent editors, unavailable disks, duplicate folder names, scratch preferences and offline checks.

## Documentation to update
Project guide, changelog fragment and ADR 0184. Hub owns Learn.

## Outcome
Editor::init and Editor::draw_project_home provide startup and menu access. Editor::load_bookmarks reads local paths and pins. Editor::update_command opens Version History. tests_project_hub_0837 covers two roots, missing paths, persistence, removal and the release dialog. Review follow-up covers Editor::project_startup with scale, layout, library, project, explicit scene and automated check arguments. project_files::remember_bookmark updates only the timestamp for verified records and uses the existing publish helper for new or damaged files. Tests check timestamps, pin preservation and file identity where hard links are supported. Independent review approved both fixes. The editor suite passed on Windows with RTC (5,153 checks), without optional libraries (5,139) and Linux (5,159). The mouse tests include Next and Previous across four projects. The update dialog test uses an injected release. Actual GitHub installation and external editor launches were outside this fixture.

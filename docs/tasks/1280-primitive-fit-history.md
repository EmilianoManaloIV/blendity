# 1280: Keep explicit collider regeneration available after reopen

- **Status:** integration
- **Authorization:** Complete 077–080 integration
- **Requirements:** R-01, R-06, Q-03 through Q-06
- **Decisions:** Legacy dimensions stay authoritative unless an explicit fit is recorded.
- **Implementation:** Hub
- **PR:** Pending verification

## Goal

Preserve the previous fitted shape, center and dimensions. Show Regenerate for stale manual fits.

## Scope

Apply the final physics owner integration hooks to scene.h, scene.cpp and world_kit.cpp.

## Acceptance criteria

Restore recorded values on reopen. Never overwrite a manually edited shape during automatic fitting. Defer fitting on pending or outdated source data.

## Tests and checks to run

Compile affected scene, world kit and controller units. Exercise physics and placement tests on the joined binary.

## Risks and edge cases

Legacy files lack fitted shape data. Avoid duplicate controls in the Inspector.

## Documentation to update

changelog.d/1280-primitive-fit-history.md

## Outcome

Second clean build found missing fit history declarations in the controller.
Windows Clang C++17 syntax passed scene.cpp, world_kit.cpp and controller.cpp without header overlays. Joined MSVC rerun pending.

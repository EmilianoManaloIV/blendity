# 0841: Draw tab and responsive strokes

- **Status:** in review
- **Authorization:** Owner assignment via Hub to consolidate sketching into a dedicated tab and improve drawing features and performance.
- **Requirements:** R-07, R-15
- **Decisions:** ADR 0187
- **Implementation:** planning task
- **PR:** Hub integration pending

## Goal
Open Draw and work with the brush, eraser, source and layers without starting a modeling operation or taking input from other tabs.

## Scope
- In: drawing workspace, menus, stroke redraw, shortcuts, compatibility with explicit console sketching.
- Out: 3D mesh construction tools, texture painting, scene formats and new dependencies.

## Likely files
- src/editor/editor.cpp, editor.h, keymap.cpp, sketch_pad.cpp, sketch_tool.cpp, sketch_layers.cpp
- tests/test_sketch.cpp

## Acceptance criteria
1. Opening Draw leaves Scene and Game pointer tools alone. Mesh > Draw keeps mesh shapes.
2. Switch brush and eraser, choose the canvas and access layers within Draw. Preserve narrow layout and existing shortcuts.
3. Reduce repeated redraw work without changing document state or brush rendering.

## Tests and checks to run
- Unit: filter 0841 then sketch, hci, keymap and editor groups on Windows and Linux via Hub, full CI.
- Stress: editor via Hub. Compare identical stroke output and scratch reuse independently of wall time.

## Risks and edge cases
Narrow docks, hidden tools, Play mode, Paper history, palette and view ownership, selection and Pen paths.

## Documentation to update
Guide, ADR, changelog fragment and Hub Learn.

## Outcome
Candidate based on ce0c72f9. Editor::draw_draw_window starts pad-only input. Editor::sketch_in_world gates Scene and Game in scene_view.cpp. The Scene mode menu in scene_overlays.cpp and Mesh menu in editor.cpp no longer offer the sketch tool. Editor::window_action and draw_pad_pick share Ink and Erase behavior. Explicit sketch on and off retain overlay compatibility. Editor::sketch_draw_stroke reuses serial scratch for screen and projected paths. Editor::sketch_draw_layer evaluates the camera fade once when needed. No timing claim.

Added tests_draw_tab_0841 in tests/test_sketch.cpp for toolbar input, layer targeting, cut erasing, redraw capacity, Scene input and legacy scripting. Static checks passed locally with tools/dev/changelog.py check (17 fragments), tools/test_coverage_map.py --check (400 entries, zero empty) and both HCI label and consistency checks (zero findings). Hub owns independent review, joined native builds and runtime checks, Learn and decision index. Tablet hardware and end-to-end frame time were outside this fixture.

Joined verification. The two Windows builds each passed 542 sketch checks. The revised editor fixtures exercise the real Draw menu paths and explicitly disable Place in 3D before lifting picture-plane lines. Both variants passed 23 interaction checks plus the console-reach table. The Linux sketch group passed 542 checks. Review identified an inert navigation key that could keep requesting frames after switching tabs. Frame setup clears that request before the visible pad reads input.

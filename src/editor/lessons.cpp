// SPDX-License-Identifier: GPL-2.0-or-later
// Learn tab content. Every lesson connects three things:
//   the Unity editor concept  <->  the Blender concept / source file  <->  the theory,
// citing the reference books in "Blender Documents":
//   [FoCG]   Marschner & Shirley, Fundamentals of Computer Graphics, 5th ed.
//   [GEA1]   Gregory, Game Engine Architecture, Vol. I  - Foundations and Core Engine Systems
//   [GEA2]   Gregory, Game Engine Architecture, Vol. II - Graphics, Motion, and Sound
// Chapter/section numbers were taken from the books' own tables of contents.
//
// Markup (one item per line):
//   # Heading           - Bullet            | a | b | c   Table row (first row = header)
//   > Book reference    @ Blender source    ! action | Button label
//   ? Question | Answer (revealed on click)  (blank line) paragraph break   other: paragraph text
#include "learn.h"

namespace bl {

static const Lesson kLessons[] = {
    {"Welcome to Blendity", "How this editor and this tab work", R"(
Blendity is Blender's modeling core rebuilt inside a Unity-style editor. You navigate, select and organise the scene the way Unity does. The data underneath (meshes, modifiers, edit-mode operators) follows Blender's design and source code.
# Help for the current task
Use the Learn Window shortcut shown under Help > Learn Blendity. It follows the control you reached by keyboard, then the active tool or panel. The status bar's question mark opens the same help. During a Blockout resize you can read a short explanation while holding the handle. Release or cancel to see the full lesson.
Tab to an unavailable Unwrap command to see what it needs. Its explanation stays beside the control even when a job fills the status bar.
# Reading a lesson
Each lesson connects three layers so you can move between the two programs and understand both:
- The Unity concept you can see on screen (a window, tool or shortcut).
- The equivalent Blender concept, plus the folder in Blender's C/C++ source where it lives (the blender folder next to this project).
- The theory behind it, cited from the reference books in your Blender Documents folder.
# The reference books
> [FoCG] Marschner & Shirley - Fundamentals of Computer Graphics, 5th ed. (math, viewing, rasterization, meshes)
> [GEA1] Gregory - Game Engine Architecture Vol. I (engine foundations: math, memory, game loop, tools)
> [GEA2] Gregory - Game Engine Architecture Vol. II (rendering, lighting, animation, physics, gameplay)
# How to use this tab
- Pick a lesson on the left. Your progress is saved between sessions.
- "Try it" buttons drive the editor for you, so you can watch the concept happen.
- Click a question to reveal the answer.
- Hover over almost any button or field in the editor to see its Blender equivalent.
# The manual
The same ground in one document, by stage of the work - getting around, reference and planning, blocking out, modeling, UVs, materials, lighting and rendering, rigging, animation, files, performance, shortcuts, the console - with short examples to follow (a brick wall material, rigging a character in five minutes) and what each stage is good for: docs/MANUAL.md, also on GitHub (Help > Open Manual). Each chapter names the lessons here that go deeper. Console: `manual`.
# Installing and sharing
Blendity comes as an installer for each system, from the Releases page on GitHub: a setup program for Windows that installs for you alone (no administrator needed) and opens .scene files with a double-click, an AppImage for Linux (one file: make it executable and run it) and a disk image for macOS. Your work is kept apart from the program, in a project folder - BlendityProject in your home folder unless you open another - so updating or removing Blendity never touches it. A project is just a folder with Assets inside, like Unity's: copy it to another machine and open a scene in it.
? Why is the project kept outside the program's folder? | The program's folder belongs to the installer: an update replaces it and an uninstall removes it. Your scenes, materials and renders must survive both.
# Project folders and recovery
File > New Project starts in an empty folder. File > Save Project saves the active scene and its edited assets. Keep Blendity.project and Assets together. File > Open Project reopens the last saved scene. File > Projects and Recovery lists ten-minute recovery copies. Open one, check it, then Save Project to keep it separately.
In Blendity Hub, pin project folders you open often. Forget removes a bookmark and keeps your files. Check for Updates looks for new builds. Changelog opens Version History so you can read the release notes before installing.
File > Set Up GitHub opens repository setup. Preview the ignore rules and the remote before confirming. In Version Control, open History and select a commit to inspect its parents and branches.
# Coordinate work on a shared project
Open File > Collaboration in a shared project, then open Scrum Board. Create a card for a scene that needs lighting, enter the lighting artist's name as its assignee and link the shared scene. The artist can filter by their name, open the scene from the card and move the card to Done when the lighting is finished.
! cmd:collaboration panel | Open Collaboration
? You move a card while an offline teammate changes its assignee. Which change survives the merge? | Both. Each field has its own project record.
# Updates and older versions
Once a day, when online, Blendity asks GitHub whether a newer build exists - every pull request merged into the project makes one, and version tags make the stable releases. If there is one, a window shows what it brings, with Install, Not now and Skip this one. Install downloads it, checks its SHA-256 against the release's list (a corrupted or altered download is refused), saves your scene and installs it. Help > Version History lists every build with its notes: pick an older one to go back to how Blendity was before a certain change. Preferences > Updates turns the daily check off, or limits it to stable releases.
# With or without Blender's libraries
An install holds two programs: Blendity, which uses only its own code and always starts, and Blendity-full, built with Blender's libraries (Embree's ray tracing, OpenImageDenoise, OpenColorIO, Jolt physics, FFmpeg). Blendity starts first and hands over to the full one in a moment - if its libraries are there, they load, and you want them. If one is missing or damaged, or you are offline, Blendity simply runs on its own code; when it is online it asks whether to download the libraries for this build. Preferences > Libraries > Use Blender's libraries is always your choice, and --no-libs starts without them once.
? Blendity starts but path tracing is slower and there is no MP4 output. What is the likely reason and the fix? | It runs without Blender's libraries (missing, damaged or turned off): Preferences > Libraries shows why, and Download or the switch brings them back.
! cmd:update history | Open the Version History
! cmd:manual | Open the manual
! layout:Learning | Use the Learning layout (Learn tab beside the Scene)
! lesson:1 | Next: the editor layout
)", "welcome"},
    {"The Editor Layout", "Unity windows and Blender editors", R"(
Unity and Blender both split one window into panels. Unity calls them windows and docks them with tabs. Blender calls them editors inside screen areas, and you split or join areas by dragging their corners. Both programs let you save arrangements: Unity Layouts, Blender Workspaces.
| Unity window | Blender editor | What it does
| Scene view | 3D Viewport | Edit the world with gizmos and navigation
| Game view | Camera view (Numpad 0) / Render | What the active camera sees
| Hierarchy | Outliner | Tree of objects and parenting
| Inspector | Properties editor | Fields of the selected object and its components
| Project | File Browser / Asset Browser | Files on disk (Assets folder)
| Console | Info editor / Python Console | Log messages and commands
| Toolbar | Top bar + Tool settings | Tools, pivot, snapping, play controls
| Layouts menu | Workspaces tabs | Saved window arrangements
# Docking in Blendity
- Drag a tab onto another tab bar to group it, or onto a panel edge to split that panel. Unity docks the same way.
- Drag the thin gaps between panels to resize them. In Blender you drag area borders.
- Middle-click a tab to close it. Right-click a tab to add windows. Use Window > Layouts to restore a preset.
@ blender/source/blender/editors/screen  (areas, splitting, workspaces)
@ blender/source/blender/editors/space_view3d, space_outliner, space_buttons, space_file, space_info
> [GEA2] 16.4 The Game World Editor - why editors are built around a world view, an object tree and a property grid.
? Which Blender editor plays the role of Unity's Inspector? | The Properties editor (space_buttons in the source). It also shows modifiers, materials and physics as tabs.
! layout:2 by 3 | Try the "2 by 3" layout
! layout:Default | Back to Default
# Find anything: the command palette
Press Ctrl+K (or F3, Blender's key) and type what you want: "hair", "unwrap", "bake", "camera", "editing". Every keymap action, window, layout, object you can create and many console commands answer, each with its shortcut beside it, so the palette also teaches the keys. The recent ones come first; Enter runs the top one, the arrows choose another. It reaches tools the current layout hides. It is VS Code's palette and Blender's F3 search; Unity's search box does the same for assets.
# Quick Favorites
Right-click a command in the palette, or a row in a menu, and it goes into Quick Favorites: Shift+Q opens them where the mouse is. Each layout keeps its own (modeling favorites in Modeling & Topology, lighting ones in Lighting & Rendering). Blender's Q menu works the same way.
# Keys for the controls
Every button, tick box, dropdown, slider, colour and fold arrow can be reached without the mouse. F6 puts a blue ring on the first control of the window under the pointer; Tab and Shift+Tab walk the controls in the order they are drawn, Space or Enter presses one, Left and Right move a slider, Esc lets go. F6 again goes on to the next window (Shift+F6 to the previous one). F10 - or Alt pressed and let go on its own - focuses the menu bar: Left and Right change menu, Down opens it, the arrows walk its rows, Enter runs one. In a dialog or a menu, Tab alone starts the walk. With nothing focused Tab is still Edit Mode; any click puts the ring away.
! cmd:palette run focus the menu bar | Focus the menu bar, then press Down
? How do I reach a button in the Inspector with the keyboard? | Point at the Inspector and press F6: the first control gets a ring. Tab goes down the panel, Space presses what the ring is on. Shift+Tab goes back, Esc lets the ring go - and with it Tab is Edit Mode again.
? You can't find Separate Loose Parts in the Animation layout's menus. What's the quickest way? | Ctrl+K, type "separate", Enter: the palette reaches tools a layout hides.
! cmd:palette hair | List what the palette finds for "hair" (in the Console)
# Essentials first
The Inspector shows each component's first seven fields - the ones most edits need - and keeps the rest under Show more; the All Fields button beside Add Component shows everything at once, as Unity's debug Inspector does. The first time you choose a stage layout, a strip says what it is for and offers its next three steps; Got it hides it for good (Help > Reset Guides brings them back). While dragging a gizmo's arrow, type a number to move exactly that far: 2.5, or 2*1.25.
? A Light's Inspector shows a few fields and "Show 6 more". Where are the others, and how do you see every field of every component at once? | Under Show 6 more (Show less folds them again); the All Fields button beside Add Component shows them all, everywhere.
! cmd:inspector essentials off | Show every field (All Fields on)
! cmd:inspector essentials on | Back to the essentials
# Windows on other screens
Any tab can leave the editor: drag it out past the window's edge and let go, or right-click its tab > Move to New Window (or Move to Display 2, to fill most of that screen). The new window is a dock of its own - drag more tabs in, split it - and its own size and scale on its own display; the scene, the selection and undo stay one. Right-click a tab > Move to Main Window, or close the window, to bring its tabs back; Window > Bring Back... brings them all. Blendity remembers the windows with the layout. Blender does the same with Window > New Window; Unity with floating windows.
? You drag the Render tab out onto your second screen and close Blendity. What happens next time? | The Render tab opens in its own window on that screen again (fitted to a display that is there).
! cmd:dock move Render newwindow | Put the Render tab in a window of its own
! cmd:dock move Render main | Bring it back
For a second screen that shows the render large: in the Render tab's own window, right-click its tab > Render Only (the picture alone, fitted; its buttons appear at the top when the mouse is there), then Full Screen. On a pen display, Tablet Mode (the tab menu) makes that window's buttons and fields half as big again; the pen's pressure and tilt shape the Editing tab's brush, its eraser end erases, and a palm on the screen is ignored while the pen is near.
? You fold your 2-in-1 into a tablet. What does Blendity do, and how do you stop it? | On Auto (Preferences > Pen and touch > Tablet Mode), Tablet Mode turns on: bigger targets, fingers navigate. Unfolding turns it off. Choose Off to keep it off, or switch it from the tab menu - that holds until the next fold (task 0218).
? A button's label ends in "..." in a narrow pane. How do you read the whole of it? | Hover it: its tooltip starts with the whole label, then what the button does. Widening the pane (or a smaller UI Scale) shows it whole (task 0293).
? With only a pen, how do you undo, or switch Edit Mode to faces? | Open the Wheel - click the pen's side button, or hold the pen (or a finger) still half a second - and flick through Undo (or Face) and lift, or tap it (task 0217, 0230).
? You want Bevel, Loop Cut and Smart UV Project one tap away, anywhere in the editor, and the keyboard is folded away. | Put them on the Wheel: right-click the menu row (or the palette row) > Add to the Wheel, or Preferences > Wheel. The Wheel opens with Space, the pen's side button, or the pen or a finger held still; each mode and window has its own set of up to eight slices, and a slice can open a ring of eight more. 1-8 or the first letters pick; Shift keeps it open to chain (task 0230).
? You use Smart UV Project, Subdivide and a console line of your own all day, and want them as buttons and on keys - and the same set-up on your other machine. | Right-click any menu or palette row: Add to My Tools puts it on a panel of your own (the My Tools window, dockable anywhere), Assign Shortcut... takes the next key you press, wherever you are (a console line gets a keymap action of its own, user.<n>). Then Preferences > UI file > Save writes one .blendity-ui file with the layout, the windows, the feel, the keymap, your shortcuts, panels, the Wheel's sets and favorites, the theme and the scale; Load applies it on the other machine. Two built-ins, Blender-like and ZBrush-like, show the idea (task 0231).
? Your drawing tablet sits beside the screen. How do you get a Scene view and an Inspector there, with the main window keeping its own, and the Inspector staying on the object you sculpt while you pick other things? | Right-click the Scene tab > Duplicate into New Window (or `dock duplicate Scene`): a second Scene view with a camera of its own; drag it to the tablet. Drag the Inspector tab onto that window - a tab lands in whichever editor window it is dropped on - or Duplicate it too, and press its Pin: it keeps that object while the selection moves on (task 0232).
? You draw a line in perspective over the model, then orbit - and want the line to stay where you drew it, in 3D, to build on. And you want to draw over the Game view, and move the view with the keyboard while the pen draws. | The Draw tab (Window > Draw; in the Reference & Planning and Blocking Out layouts): the scene from the Scene camera or the Game camera, the sketch tool's bar, Place in 3D on - a stroke lands on the face under the pen, or at the pivot's depth over nothing, and stays in perspective as the camera turns (sketch place 3d|flat). With the tool on, the arrows, A / D, W / S orbit and dolly the Scene camera, Shift+arrows pan (Q / E too in the Scene view: over the pad E is the Eraser), no button down. The Game view takes the pen too, in the game camera's perspective, and the 3-point guide follows the view under the pointer (task 0233). The tab works like SketchBook Pro (round 319): one toolbar - Brush, the color, Size, Ruler, Ellipse, Curve, Symmetry, Perspective, Steady and Predictive Stroke, Layers, More - and the pad zooms with the wheel about the pointer, pans with a middle-drag or Space+drag, turns with Shift, pinches with two fingers, fits with Home; Tab hides the tools, More > Source > Paper draws on blank paper. The brush palette (round 320) has SketchBook's brushes - Pencil, Pen, Inker, Felt Pen, Marker, Airbrush, the Eraser that cuts and the Stroke Eraser - and the puck: drag it sideways for the size, up and down for the opacity; over the pad B, E, [ ] and Shift+[ ] do the same from the keys.
? You ink over a rough sketch and want the rough at half strength under the inks, the inks locked while you shade on a third layer, and the shading to darken what is under it - with the pen, not the keyboard. | The Layers window (Window > Layers; in the Drawing and Reference & Planning layouts, or the Draw tab's Layers button): a row a layer, the top one first - the eye, the lock, the name (press to pick, double-click to rename, drag to reorder), the opacity slider and the blend combo. Set the rough to 0.5: two overlapping strokes stay one tone, as in Photoshop, because the layer is composited, not each stroke. Lock the inks; add a layer and set its blend to Multiply to shade. Hold the pen on a row for the Wheel's layers set (New, Duplicate, Merge Down, Delete, Hide, Lock, Blend, Undo); `sketch layer ...` does the same from the console (task 0234).
? The tab strips are crowded, some tabs run off the edge, and you lose track of which layout, mode and tool you are in. | A strip whose labels don't fit shows the inactive tabs as icons, and an overflow button (») lists the ones that still don't fit, so no tab is lost to the edge. Materials, Textures and Lighting fold into one Shading tab with a row of the three under it (Rigging & Animation and Tools fold too; right-click a tab > Fold Groups turns it off). A stage layout shows its own tabs: Rigging hides Materials (the strip's +1 lists it) until you ask for it from the Window menu or the +1, or turn on Show All Tabs in the tab menu. The Scene view's bar reads Layout > Mode > Tool, each a dropdown (`where` prints it), and the status bar names a running tool's next step (task 0235).
? You want to push a bump out of a dense mesh with the pen and have it feel like ZBrush: only what is under the brush moves, at pen speed, and Ctrl+Z takes the stroke back without a wait. | Modeling Tools > Sculpt (or `sculpt on`, or Sculpt Mode On / Off in the palette): drag over the mesh with Draw; Shift smooths, Alt carves; Size and Strength are the brush's; Pressure says what the pen drives; once in the mode the Wheel shows the sculpt set. Only the vertices within the brush's circle move - the brush reads the depth under the cursor and walks a grid of the vertices built at the stroke's start - and the mesh is written in place (13 dabs on a 24k-vertex sphere take about 25 ms in the test); a stroke's undo is a delta of the vertices it moved, not a copy of the mesh (task 0236).
? With only a pen, how do you orbit, pan and zoom the Scene view? | Drag the Scene Gizmo to orbit; drag the hand under it to pan and the magnifier to zoom (they show in Tablet Mode, or always from Preferences). Or hold the pen's side button while dragging: it orbits, with Shift it pans, with Ctrl it zooms (task 0216).
? You want the two halves of a face to match without sculpting both, a hand that shakes less than yours, a brush that lays flat clay, and a texture pressed into the surface rather than a smooth bump. | In Sculpt Mode the Sculpt section (and the Wheel's Symmetry ring) has Mirror X / Y / Z and Radial: every dab is applied at its mirror across the object's planes and turned about its Y axis, by position, so a vertex on the seam moves once by the sum and stays on the plane. Lazy Mouse (px) is the brush on a string. Clay Buildup fills toward a plane a quarter radius above the area under the brush so layers stay flat; Flatten and Scrape bring the area to its plane; Pinch and Crease draw it in; Inflate pushes along each vertex's own normal; Snake Hook pulls a strand along the drag, the stroke's place following the pointer past the silhouette. `sculpt alpha <image>` shapes each dab by the image's luminance across the brush's disc, turned to the stroke; `sculpt stroke dots|dot|rect|freehand|spray` lays the dabs down as dots, one dragged dot, one dragged stamp, one a move or a spray (task 0237).
? You have finished the lips and want the next strokes on the chin to leave them alone; you want a face in the way out of the picture for a while; you want the parts of a model named so you can work one at a time. | Hold Ctrl and paint: the mask (darker in the view) holds what it covers - a brush's weight is multiplied by 1 - mask, so a held vertex never moves and a half-held one moves half; Ctrl+Alt takes it away; Ctrl+click off the model inverts it, Ctrl+drag off the model masks a rectangle; the Sculpt section's Clear / Invert / Blur / Grow / Shrink work the whole mask (`sculpt mask ...`), and a mask stroke undoes as one light step like a brush stroke. Polygroups come from the mesh's islands, its materials or the mask (`sculpt group islands|material|mask`), Show Groups colours them, and Ctrl+Shift+click a face to see its group alone (Ctrl+Shift+click off the model shows all; `sculpt hide ...`, `sculpt show all`): a hidden face has no triangles in the render mesh, so the picture, the id plane, the brush and the renderer all leave it out (task 0238).
? You want to sculpt a smooth, dense-looking surface while keeping a light cage you can still see and edit - ZBrush's Dynamic Subdivision, Blender's Subdivision modifier in Sculpt Mode. | Set Dynamic Subdivision in the Sculpt section (or `sculpt subdiv 2`, the Wheel's Subdivide + / -): a Subdivision Surface modifier goes on the object, the eye sees the subdivided surface and the brush works the cage - the pick lands on the surface and is moved onto the cage along the ray, so a small brush still finds cage vertices. Each dab is followed locally: the subdivision keeps its per-level tables and recomputes only the points the moved cage vertices reach (a 6-px dab at level 2 recomputed 645 of 23,810 vertices in 0.04 ms where the whole subdivision takes 1.76 ms), bit for bit the full subdivision's result, written in place so the picture follows at pen speed; levels 1-3; `sculpt subdiv off` removes the modifier (task 0239).
? You have pulled a form far out of its sphere and the quads are stretched thin, or you pushed two pieces into each other and the inner walls are still there. | DynaMesh (the Sculpt section's Resolution, Smooth and button; `sculpt dynamesh 64`; the Wheel's Brushes ring): the mesh is rebuilt as a closed shell of even quads at the resolution - cells along the longest side - with what overlapped merged and the inner walls gone, the mask kept, one undo step, the mode still on. Inside and outside come from the winding number along grid lines in three directions (a line that does not close casts no vote, so an open sheet encloses nothing and is refused); the surface is laid by surface nets on the exact crossings; parts closer than a cell merge. Groups, UVs and seams are dropped - DynaMesh is for the form; ZRemesher-class topology that follows the form is the next task (task 0240).
? Your DynaMeshed form is even but the quads run every which way, and you want clean topology that follows it at a face count you choose - ZBrush's ZRemesher. | Quad Remesh in the Sculpt section (Target Faces, Preserve Sharp, Preserve Boundary, Adaptive Scale, the button; `sculpt remesh 2000`): QuadriFlow - Blender's Quad Remesh, bundled from Blender's tree when the build has Eigen - builds a smooth four-direction field on the surface and integrates quads from it, about the asked count, on a worker thread so the editor keeps drawing (the status bar says so; Esc or `sculpt remesh cancel` stops it); the result lands as one undo step when the mesh is still the one it started from, and is dropped with a log line if you sculpted meanwhile. The mask is kept; groups and UVs are not. Guide curves and painted density are not here yet: the spike's write-up says what a later round would add (task 0241).
? You pull a horn out of a sphere and the horn is as coarse as the sphere was: you want detail to appear under the brush as you go - ZBrush's Sculptris Pro, Blender's Dyntopo. | Turn Dyntopo on in the Sculpt section (or `sculpt dyntopo on`, the Wheel's Size ring) and set Detail, a fraction of the brush radius: each dab first tessellates under the brush - n-gons into triangles, edges longer than the detail split at their midpoints (the new vertices take the mean mask and weights), edges shorter than two fifths of it collapsed where that folds no triangle - then moves the vertices, so a small brush adds fine detail and a large one coarse. A Dyntopo stroke is one undo step holding the mesh (a snapshot, as a topology change always is), the picture is rebuilt on the dabs that changed faces and follows in place on the others; masks and symmetry work as before. Dynamic Subdivision must be off (the brush would tessellate the cage) (task 0242).
? You want edge wear on the edges, dirt in the crevices and dust on the tops - Substance Painter's generators - and they need to know where the edges, crevices and tops are. | GameObject > Bake Mesh Maps... (or `meshmaps 1024`): the mesh's geometry baked as images into its UV layout - the world normal and position as colour, curvature (0.5 flat, light on an edge, dark in a crevice), ambient occlusion (the share of the sky a point sees) and thickness (how far a ray goes inward before it meets the mesh again: a thin fin is dark). The bake runs on a worker while you keep working (the status bar says so; Esc stops it) and lands under Assets/Textures/MeshMaps with a record on the Mesh Renderer, one undo step; `meshmaps status` says whether the mesh has changed since. The generators of the next rounds read these maps (task 0243).
? You want chipped paint on the edges, grime in the crevices and dust on the tops of a model - without painting them - and a slider that moves at frame rate on a 2k texture. | `surface new` on the selected object makes a surface: a texture in its own UV space with the baked mesh maps inside. Add layers (Fill for a base colour, Noise, Edge Wear...) in the Textures window; each layer has a Mask that is a stack of effects - Add Effect puts a Mesh Map (curvature through levels: the edges), a Noise, a Levels or a Blur there, and an Anchor reads another layer's mask by its Name, so one edge mask drives the colour layer and the roughness layer alike. `surface mask preset 1 edgewear` (or dirt, dust, metaledgewear, positiongradient, thickness) builds the usual stacks for you, editable afterwards. A layer writes the channels its Writes boxes say - Metallic and Emission too. When you drag a slider only the layers above it are redone, inside the edited rectangle, and the whole surface evaluates on a worker while the views keep the last images (task 0244).
? You want to paint a scar across a face, a logo on a crate, rust where the generators missed - on the model, seeing it as you paint - and undo a stroke without losing the stack. | Make a surface (`surface new`), then Modeling Tools > Paint (or `paint on`). Drag over the model: everything under the brush's disc that faces you takes the brush - its Color, and Roughness, Metallic, Height and Emission too when their Paints boxes are on (a material brush, Substance's material mode); the far side and anything hidden behind are left alone, because every texel is projected through the camera and tested against what the view shows. The pen's eraser end erases; Mirror X paints both sides; `paint fill island` fills the UV island under the pointer. A stroke is one undo step that holds only the 64 x 64 tiles it touched, so a 4k texture undoes as cheaply as a small one. The paint lives in a Paint layer of the stack - give it a mask (an Edge Wear preset) and the strokes show only on the edges (task 0245).
? You built a good worn-metal stack on one crate and want it on every crate, then the textures out to Unity or a glTF viewer. | In the Textures window pick the surface: its header has a shelf - choose Worn Steel and Apply, and the group lands on top of the stack with its masks reading *this* object's mesh maps, so the wear sits on its edges, not the first crate's. Your own stack: `smat save <layer> <name>` writes the group as text under Assets/Materials/Smart, and `smat apply <name>` drops it onto the next object (a group with painted strokes is refused: its images belong to one surface). Out: `export textures unity Exports/Crate` writes Albedo, MetallicSmoothness, Normal, Emission and AO packed as Unity reads them (`gltf`, `hdrp`, `unreal`, `separate` for the others). `paint 2d on` paints on the window's canvas when a seam is easier flat; `paint stencil logo.png` masks the brush with an image held over the view (task 0246).
? You want the Blizzard / Riot hand-painted look: flat tones, painted light, brush strokes that show - and the engine must not relight it. | Lay the value first: `paint bakelight` (the mesh maps' occlusion and a key light into a Multiply layer; `paint bakegradient` the top-down gradient) or `paint gradient 0.2 0.2 0.3 0.9 0.9 0.8 object y` as paint. Then paint over it with the Paint section's Tip set to Bristle or Flat (Flat turns with your drag), Wet about 0.5 so each stroke picks up what it crosses, a little Jitter for life, `paint grain paper.png` for tooth; Smudge pulls paint along, Blend softens an edge; the palette row keeps your swatches and the picked one's shades. Add Edge Shade (Light) and Cavity to the stack for the edge highlights and the crevices, Posterize for flat tones. Last, set the material's Shading Model to Hand-painted: every renderer shows the texture as painted (unlit, a rim and a painted highlight in the CPU raster) and glTF writes it KHR_materials_unlit, so the engine does not relight your light (task 0247).
? You want a Ghibli-style scene: bushes of painted leaves, grass on the ground, rocks scattered along a path, a soft sun in a painted sky and fog carrying the palette into the distance. | Modeling Tools > Strokes: give its material a leaf alpha image (`strokeobj alpha leaf.png`), click on a branch to place cards or `strokeobj canopyfill 1 200` for a whole bush; set Normals to Canopy and the flat cards shade as one round volume - the trick every hand-painted game uses. `strokeobj grass 40 0.25 1` drops blades onto the ground under the pointer. Modeling Tools > Scatter: `scatter Rock`, then dab along the path edge; paint the path on the ground's surface and `scatter mask 1` keeps the rocks off it; `scatter merge` joins them for export. In the Lighting window's World set a Sun Disc of 8 degrees, a Horizon Band of 0.15 and turn Fog on with a near and a far colour: the Scene view, the GPU view and renders show the same sky and fog (task 0248).
? In Tablet Mode you drag a finger up the Inspector from a slider. Does the slider change? | No: up or down scrolls the panel. A finger moves a slider only once it has gone more across than up or down, and then the scroll leaves it alone. To drag a row to a new parent, use the pen or the mouse (task 0215).
? In Tablet Mode, what does one finger do in the Scene view, and what does the pen do? | One finger orbits (a tap selects, a double tap frames, a flick glides on); two pinch, pan and twist. The pen selects and moves things, as the mouse does. A finger on a gizmo handle still drags the handle (task 0214).
? You put one finger on the Scene view, then a second to pinch. Why doesn't the first finger start a box select? | A finger's press waits up to 0.12 s (or 10 px, or its lift), and a pinch's second finger usually lands in that time, so the first never pressed. A second finger after that takes the press back: nothing is selected, dropped or docked (task 0213).
? A pen is pressed lightly and tilted on the Editing tab's mask brush. What happens to the stroke? | It is thinner where the pressure is light and wider where the pen leans, as with a pencil; turning the pen over erases.
# Fingers and a pen on a 2-in-1
With the keyboard folded away, Tablet Mode splits the work: fingers move the view, the pen does the work. Tablet Mode turns on by itself when the laptop folds (Preferences > Pen and touch > Tablet Mode: Auto), or from any tab's menu. Its targets are half as big again.
| Touch | In Tablet Mode
| One finger in the Scene view | Orbits; a tap selects, a double tap frames, a flick glides on
| Two fingers | Pinch zooms, drag pans, twist turns
| One finger on a list | Scrolls it; sideways it still moves sliders
| The pen | Selects, moves, draws, as the mouse does
| The pen's side button held | Orbits; Shift pans, Ctrl zooms
| Side button clicked, or the pen or a finger held still | The Wheel: flick or tap a command (Space opens it too; Shift+Space in the Adobe keymap)
| The Scene Gizmo, its hand, its magnifier | Drag to orbit, pan, zoom
? With the keyboard folded away, how do you delete the selection? | Open the Wheel - click the pen's side button, or hold the pen or a finger still half a second - and tap Delete (or flick through it and lift).
? Two fingers touch the Scene view a moment apart. Does the first one start a box select? | No: a finger's press waits a moment, and a second finger in that time makes it a pinch; a later second finger takes the press back.
! cmd:window tablet on | Tablet Mode on (the main window)
! cmd:window tablet off | Tablet Mode off (the main window)
! cmd:navbuttons always | Show the hand and the magnifier always
! cmd:navbuttons tablet | Show them only in Tablet Mode again
! cmd:wheel open | Open the Wheel in the Scene view (with the Scene view showing)
@ blender/source/blender/editors/space_view3d/view3d_navigate.cc  (the navigation gizmo's orbit, pan and zoom)
@ blender/intern/ghost/intern/GHOST_SystemWin32.cc  (pointer and pen input)
# Layouts for each stage
A 3D job goes through stages, and each needs only some of the tools. The Layout dropdown (top right, as in Unity; Blender's Workspaces) has a layout for each: Reference & Planning, Blocking Out, Modeling & Topology, UV Unwrapping, Texturing & Materials, Lighting & Rendering, Editing, Rigging, Skinning & Weight Painting and Animation. Each arranges the windows for its stage (the UV Editor beside the Scene view for UVs; the Materials and Textures windows for texturing; the Rigging window for rigs) and shows that stage's tools in the Modeling Tools window, the GameObject menu and Add Component; the others step aside. Nothing is gone: the keys and the console reach every tool, and Window > Layouts > Show All Tools shows them all. Default shows everything, as do the arrangements (2 by 3, Tall, Wide, Learning). Save Layout... keeps your own arrangement under a name.
| Stage | Windows | Tools shown
| Reference & Planning | Scene, Game, Project | create, reference images, cameras
| Blocking Out | Scene, Modeling Tools | primitives, drawing, snapping
| Modeling & Topology | Scene, Modeling Tools | Edit Mode, checks, curves and lattices
| UV Unwrapping | Scene + UV Editor | Edit Mode, UV
| Texturing & Materials | Scene, Game, Materials, Textures | materials, textures, baking
| Lighting & Rendering | Scene, Game, Lighting, Render | lights, cameras
| Editing | Editing, Render | developing a render or an image
| Rigging / Skinning | Scene, Rigging | bones, skins, weights, IK
Reference & Planning has GameObject > Reference Image...: a picture to model from, an unlit plane the picture's shape, kept out of renders (Blender: Add > Image > Reference; console `refimage <path> front|side|top`).
! layout:Modeling & Topology | Use the Modeling & Topology layout
! layout:UV Unwrapping | Use the UV Unwrapping layout
! layout:Texturing & Materials | Use the Texturing & Materials layout
In Lighting, switch Simple to Advanced for more actions. Show details expands help. Choose Customize to pin, hide or move actions. Restore defaults resets this panel in the current workspace.
! cmd:window Lighting | Try customizing Lighting
? How can you bring a hidden control back without losing the rest of your layout? | Choose Customize, then Show beside the control and Done.
! cmd:alltools on | Show All Tools
! layout:Default | Back to Default (everything)
? A tool you need isn't in the menu in this layout. What do you do? | Its key and its console command still work; or Window > Layouts > Show All Tools; or switch to the layout of that stage.
)", "layout"},
    {"Navigating the Scene View", "Unity controls vs Blender controls (shortcut sheet)", R"(
Both programs describe the viewport camera as a pivot point, an orientation and a distance. Navigation changes these three values. Blender stores them in RegionView3D as ofs, viewquat and dist. Unity's SceneView has pivot, rotation and size. Blendity uses Unity's mouse mapping.
| Action | Unity / Blendity | Blender
| Orbit | Alt + Left drag | Middle drag
| Pan | Middle drag (or Q tool + Left drag) | Shift + Middle drag
| Zoom | Wheel, or Alt + Right drag | Wheel, or Ctrl + Middle drag
| Fly | Hold Right mouse + W A S D, Q/E down/up, Shift = fast | Shift + ` (Walk/Fly navigation)
| Frame selection | F (or double-click in Hierarchy) | Numpad . (View Selected)
| Axis views | Click the Scene Gizmo cones | Numpad 1 / 3 / 7 (Ctrl = opposite side)
| Perspective / Ortho | Click the gizmo centre | Numpad 5
| Frame everything | F with nothing selected | Home (View All)
# What the math is doing
The camera position is pivot - forward x distance. The view matrix is built with a look-at construction (FoCG 8.1 Viewing Transformations). Orbiting changes yaw and pitch and keeps the pivot fixed. Flying keeps the camera position fixed and moves the pivot. Zooming only changes the distance. In orthographic mode the distance sets the size of the view volume instead (FoCG 8.2-8.3).
> [FoCG] 8.1 Viewing Transformations, 8.3 Perspective Projection, 8.5 Field-of-View
> [GEA1] 5.3 Matrices, 5.4 Quaternions - camera orientation is stored as a quaternion here and in Blender
@ blender/source/blender/editors/space_view3d/view3d_navigate_view_rotate.cc  (orbit)
@ blender/source/blender/editors/space_view3d/view3d_navigate_walk.cc  (walk / fly)
? In Unity you hold the right mouse button and press W. What happens, and what is the Blender equivalent? | The camera flies forward like in a first-person game. Blender's equivalent is Walk navigation (Shift + `), which also uses W A S D.
? Why does clicking the Y cone of the Scene Gizmo give an orthographic top view? | Looking straight down an axis is used for precise alignment, and parallel projection keeps sizes comparable. Blender does the same with Auto Perspective when you press Numpad 7.
! tool:View | Select the View (hand) tool
! frame | Frame the selection (F)
)", "navigation"},
    {"GameObjects, Components and Objects", "Two ways to build a thing in a scene", R"(
In Unity everything in a scene is a GameObject. A GameObject is an empty container with a Transform. Behaviour comes from the components you add: a MeshFilter holds geometry, a MeshRenderer draws it, a Light emits light, a Rigidbody falls.
Blender uses a fixed structure instead. An Object has a transform and exactly one data-block that decides its type (Mesh, Camera, Light, Curve...). Extra behaviour is attached through modifiers, constraints and physics settings.
| Unity | Blender | Notes
| GameObject | Object | Both have a name, transform, parent and visibility
| MeshFilter.mesh | Object data (Mesh data-block) | Blender can share one mesh between objects (Alt+D)
| MeshRenderer + Material | Material slots | Unity: material per renderer. Blender: per face slot
| Light / Camera component | Light / Camera object type | In Blender the data-block decides the type
| Adding components | Modifiers, constraints, physics tabs | Unity is open-ended; Blender is a fixed set of stacks
| Empty GameObject | Empty object | Used for grouping and as a pivot
This is the component-based object model described in game engine literature. Instead of a deep class hierarchy (Monster -> FlyingMonster...), an object is assembled from small parts.
> [GEA2] 16.2 Implementing Dynamic Elements: Game Objects
> [GEA2] 17.2 Runtime Object Model Architectures - object-centric vs property-centric designs
@ blender/source/blender/makesdna/DNA_object_types.h  (struct Object: loc, rot, scale, parent, data)
@ blender/source/blender/blenkernel/intern/object.cc
? A MeshRenderer without a MeshFilter draws nothing. Why does Unity split them? | Geometry (what) and rendering (how) are separate concerns. Different renderers, like a SkinnedMeshRenderer, can reuse the same idea. Blender separates Mesh data from Material slots for a similar reason.
! create:Cube | Create a Cube, then look at its components in the Inspector
! window:Inspector | Show the Inspector
# Object fields: drag, don't type
Some fields name another object: a Boolean's or a Lattice's Object, a Curve modifier's curve, an IK Target and Pole, a skin's Armature. Type the name, or drag the object from the Hierarchy and let go over the field, as with Unity's object fields (Blender: the eyedropper, or dragging from the Outliner). The field lights up while an object is over it. Pressing a row and dragging it onto a field doesn't select it, so the Inspector stays on the object whose field you're filling (in Unity the press selects, so you lock the Inspector first); a click, or a drag anywhere else, selects as usual.
! cmd:select Cube; component BooleanModifier | Give the Cube a Boolean, then drag another object onto its Object field
? Why does Unity need the Inspector's lock icon to drag one object onto another's field, and Blendity doesn't? | Unity selects a row as you press it, which turns the Inspector to the dragged object. Blendity selects when the button comes up, and not at all when an object field took the drop.
# Typed fields and asset fields
Each object field says what it takes, as Unity's do: a skin's Armature reads None (Armature) until you drop an armature on it, then Armature (Armature); a Lattice modifier's Object takes only a Lattice, a Boolean's only a mesh. Drag an object of the wrong kind over a field and it turns red; let go and nothing changes (the Console says why). The small target at the field's right (Unity's object picker) lists None and every object of that kind in the scene. Fields that hold a file work the same way with the Project window: drag a clip (.anim) onto an Animation's Clip, or a .seq onto a Sequencer's Sequence; the picker lists the project's files of that kind. A press on a file row that turns into a drag doesn't select the file, so the Inspector stays where it was.
? A Skin's Armature field turns red as you drag the Cube over it. Why? | The field takes objects with an Armature component; the Cube has none, so the drop would be refused.
! cmd:create Armature; create Cube; component SkinModifier | A Cube with a Skin modifier: drag the Armature from the Hierarchy onto its Armature field
)", "objects"},
    {"Hierarchy, Parenting and the Scene Graph", "Local vs world space", R"(
The Hierarchy (Blender: Outliner) shows the scene graph: a tree in which every child is positioned relative to its parent. A child's world matrix is the parent's world matrix multiplied by the child's local matrix, applied recursively up to the root.
- Unity: drag one object onto another in the Hierarchy to parent it. Drag it onto empty space to unparent it.
- Blender: select the child, then the parent, press Ctrl+P > Object. Alt+P clears the parent.
- Both keep the world position when you reparent ("Keep Transform"), so the local values change instead.
# Inside Blendity
Each GameObject caches its world matrix with a dirty flag. When you edit a transform, that object and its descendants are marked dirty, and they are recomputed only when something reads them. The stress test measures this: on deep hierarchies it is much faster than recomputing every chain every frame. Open docs/PERFORMANCE.md for the numbers.
> [FoCG] 12.2 Scene Graphs
> [GEA2] 17.6 Updating Game Objects in Real Time (dependencies between object updates)
@ blender/source/blender/editors/object/object_relations.cc  (parent set / clear operators)
@ blender/source/blender/editors/space_outliner
? You parent a cube at world position (2,0,0) to an empty at (1,0,0). What is the cube's local position? | (1,0,0). The world position stays (2,0,0), so the local offset from the parent is 2 - 1 = 1 on X.
! window:Hierarchy | Show the Hierarchy
)", "hierarchy"},
    {"Move, Rotate, Scale", "Transform tools and gizmos", R"(
| Tool | Unity / Blendity | Blender
| View / Hand | Q | (navigate with the middle mouse button)
| Move | W | G (grab), or the Move tool
| Rotate | E | R
| Scale | R | S
| All-in-one | Y (Transform tool) | Transform tool in the toolbar
| Snap while dragging | hold Ctrl (or toggle the magnet) | hold Ctrl (toggle with Shift+Tab)
| Constrain to an axis | drag an arrow or ring | type X, Y or Z after G / R / S
| Handle position | Center / Pivot button | Pivot Point menu (Median, Active, Individual...)
| Handle orientation | Global / Local button | Transform Orientation (Global, Local, Normal...)
Gizmo colours are the same in both programs: X is red, Y is green, Z is blue. Drag a square to move on a plane, and drag the outer white ring to rotate around the view direction.
# The math
A transform is an affine matrix built as Translate x Rotate x Scale (FoCG 7.3). Rotations are stored as quaternions to avoid gimbal lock and interpolate smoothly. The Inspector shows Euler angles because people find them easier to read. Unity applies them in Z, X, Y order. Blender's default mode is XYZ Euler. The same three numbers can therefore describe different rotations in the two programs.
> [FoCG] 7.2 3D Linear Transformations, 7.3 Translation and Affine Transformations, 7.4 Inverses of Transformation Matrices
> [GEA1] 5.3 Matrices, 5.4 Quaternions, 5.5 Comparison of Rotational Representations
@ blender/source/blender/editors/transform  (the modal G/R/S system)
@ blender/source/blender/editors/gizmo_library
# The origin (pivot)
Every object rotates and scales around its origin, the point its Transform position names. Imported meshes often have it in an odd place. Set Origin (GameObject menu, or Inspector > Transform > Origin) moves it without moving anything on screen: the mesh shifts one way, the object the other, and children stay where they are. Bounds Center and Median are geometric middles. Center of Mass (Surface) weights each face by its area. Center of Mass (Volume) uses the enclosed volume, where a solid would balance. Bottom Center puts the pivot on the floor, the way Unity likes characters and props. Origin to Point takes coordinates you type, and Geometry to Origin moves the mesh instead of the pivot.
@ blender/source/blender/editors/object/object_transform.cc  (object_origin_set_exec)
! cmd:select Cube; origin bottom | Put the Cube's origin at the centre of its base
! cmd:create Quad Sphere; snap origins on | A Quad Sphere (a cube pushed onto a sphere, all quads; press F9 for its Subdivisions and Method) and Snap to Object Origins on: add a Cube, hold V and drag its Move gizmo to the sphere's origin and it lands exactly on it
? Why might rotating 90 degrees on X then 90 on Y give a different result from Y then X? | Matrix multiplication is not commutative. Order matters, which is why Unity documents its Z-X-Y order and Blender lets you choose a rotation mode.
! tool:Move | Move tool (W)
! tool:Rotate | Rotate tool (E)
! tool:Transform | Transform tool (Y)
)", "transform"},
    {"Coordinate Systems and Handedness", "Y-up left-handed vs Z-up right-handed", R"(
| | Unity / Blendity | Blender
| Up axis | +Y | +Z
| Forward | +Z | -Y ("front" view looks along +Y)
| Handedness | Left-handed | Right-handed
| Euler order | Z, X, Y | XYZ by default (selectable)
| Units | 1 unit = 1 metre | 1 unit = 1 metre (Unit Scale 1.0)
When you move a model between the programs, an exporter converts the axes. Blender's FBX/OBJ exporters have Forward/Up settings. Unity's importer mirrors X when it reads right-handed files. Blendity's OBJ importer does the same: it negates X and reverses each face's vertex order.
Why reverse the order? Mirroring one axis turns a clockwise loop of vertices into a counter-clockwise one. The face normal (computed with a cross product) would point inward. Back-face culling would then hide the outside of the model and show the inside.
> [FoCG] 7.5 Coordinate Transformations
> [GEA1] 5.2 Points and Vectors (left- vs right-handed coordinate systems)
@ blender/source/blender/io/wavefront_obj  (axis conversion options)
? A model exported from Blender appears inside-out in another tool. What are the two likely causes? | Flipped normals (fix with Mesh > Flip Normals, or Blender Alt+N > Flip), or a handedness conversion that mirrored an axis without reversing the face winding.
)", "coordinates"},
    {"Meshes: Vertices, Edges, Faces", "How the two programs store geometry", R"(
A polygon mesh is a list of vertex positions plus faces that index into it (FoCG 12.1 "indexed meshes"). Blendity stores meshes exactly like modern Blender does:
- positions[] - one point per vertex
- face_offsets[] - face i uses corners face_offsets[i] up to face_offsets[i+1]
- corner_verts[] - the vertex index of each corner
So faces can have any number of corners (n-gons). Unity stores triangles only: a vertex array plus an index array of 3 indices per triangle. Vertices are duplicated wherever normals or UVs differ, for example at hard edges. When a renderer needs triangles, Blendity triangulates n-gons with ear clipping and caches the result.
| Concept | Unity Mesh | Blender Mesh
| Polygons | triangles only (plus quads for some topology) | n-gons (any corner count)
| Hard / soft edges | split vertices / smoothing angle | Shade Smooth / Flat, sharp edges
| Index limit | 65,535 by default (16-bit), optional 32-bit | 32-bit indices
| Editing | via script or ProBuilder | Edit Mode (Tab)
# Normals
Flat shading uses one normal per face. Smooth shading averages the normals of the faces around each vertex (area-weighted here) and interpolates them across the face (FoCG 9.2).
> [FoCG] 12.1 Triangle Meshes
> [FoCG] 9.2 Operations Before and After Rasterization (interpolating attributes)
@ blender/source/blender/makesdna/DNA_mesh_types.h  (face_offset_indices, corner_verts)
@ blender/source/blender/blenkernel/intern/mesh_normals.cc
? A cube has 8 vertices, 12 edges and 6 faces. Check Euler's formula V - E + F. | 8 - 12 + 6 = 2. That holds for any closed mesh with no holes, and extruding or insetting keeps it true.
! create:Cube | Create a Cube and read its stats in the Inspector
)", "meshes"},
    {"Edit Mode: Modeling Like Blender", "Vertices, faces, extrude and inset", R"(
Unity has no built-in mesh modeling; the ProBuilder package adds it. Blendity gives you Blender's Edit Mode inside the Unity-style Scene view:
| Action | Blendity | Blender
| Enter / exit Edit Mode | Tab (or the Edit Mode button) | Tab
| Vertex / Face select | 1 / 3 | 1 / 3 (2 = edges)
| Select / box select | Click / drag | Click / drag (B for box)
| Select all / none | Ctrl+A / Ctrl+Shift+A | A / Alt+A
| Move selected | W tool + gizmo | G
| Extrude faces | Ctrl+E | E
| Inset faces | Ctrl+I | I
| Delete faces | Delete | X > Faces
# What extrude does to the topology
Region extrude duplicates the selected faces' vertices and moves the copies along the averaged normal. It then builds one new quad for each boundary edge of the selection (an edge used by exactly one selected face). Edges inside the region don't get walls. Winding is chosen so the new side faces point outward.
> [FoCG] 12.1 Triangle Meshes (mesh connectivity)
@ blender/source/blender/bmesh/operators/bmo_extrude.cc
@ blender/source/blender/editors/mesh/editmesh_extrude.cc
? You extrude one face of a cube. How many faces does the cube have now? | 10. The original face moves up as the cap and 4 side quads are added: 6 + 4 = 10.
! create:Cube | Create a Cube
! edit | Enter Edit Mode on the active object
# Blender's modal keys, Unity's navigation
In the Unity feel (the default) navigation is Unity's (hold RMB to fly, Alt+LMB orbit, MMB pan), and so are the W / E / R gizmo tools; Edit > Editor Feel switches to Unreal's, Blender's or Maya's. Editing works the Blender way. G grabs the selection and moves it with the mouse. During a G, R rotates and S scales. X, Y or Z lock to an axis (press twice for the object's own axis), and Shift+X / Y / Z lock to the plane without it. Type a number for an exact value, hold Ctrl to snap, then click or press Enter to keep it, or press Esc to cancel. Ctrl+E extrudes and then moves along the normal, I insets as you move toward the centre, and Ctrl+B bevels as you move away (the wheel sets the segments). Edit > Blender Transform Keys makes R and S rotate and scale directly. docs/USABILITY.md explains how the two keymaps share the keyboard.
@ blender/source/blender/editors/transform/transform_mode_translate.cc
! cmd:select Cube; edit face; fsel facing 0 1 0 | Select the Cube's top face, then press G, Z, type 0.5 and Enter in the Scene view
# Typing a size (Dimensions)
In Edit Mode the Inspector's Dimensions rows show the X / Y / Z size of what is selected, as Blender's Transform panel does (N). Global measures along the world's axes, Local along the object's own. Type a number in a row and the selection is scaled about its median - the point S scales about - until it has that size; the other two axes keep theirs. It is the same operator as everything else, so F9 re-runs it from the mesh as it was (type 3 after 5 and you get 3, not 5 times 3), and one Ctrl+Z undoes it. A flat selection (one face) has no size along its normal, and one vertex has none at all: typing a size there is refused with a message, because zero can't be scaled to anything. Typing 0 on an axis that has a size flattens it. Console: `editop dimensions 4 - -` (a dash keeps an axis; add `local` for the object's axes).
? You select one face of a cube and type 2 in the Dimensions row of the axis the face points along. What happens? | Nothing is scaled and a message says the selection has no size along that axis: a flat face is zero thick, and any factor of zero is still zero.
? You type 5 into Y, then change Y to 3 in F9. How big is it? | 3: the operator starts again from the mesh before it each time, so the factors never multiply.
! cmd:select Cube; edit face; fsel facing 0 1 0 | Select the top face, then type a size in the X row of the Inspector's Dimensions
# Work like Unreal, Blender or Maya
Coming from another program, your hands already know its keys and its mouse. Edit > Editor Feel (also in Preferences > Keymap, or the console's feel command) switches both together. Unity is the default. Unreal keeps Unity's navigation (hold RMB and WASD to fly, Alt+LMB orbit) and adds Alt+P to play, End to drop the selection to the floor, and Alt+G / H / J / K for the perspective, front, top and side views; holding LMB and RMB together pans. Blender orbits with MMB, pans with Shift+MMB and zooms with Ctrl+MMB or the wheel, with G / R / S, Tab and A as in Blender; RMB and Alt+LMB don't move the view there. Maya tumbles with Alt+LMB, tracks with Alt+MMB and dollies with Alt+RMB, with Q / W / E / R and F8 for components. Window names, layouts and the Y-up axis stay Unity's whatever the feel. The keymap preset can still be chosen alone afterwards, and your own key changes stay on top of whichever feel you pick.
? A Blender user drags with RMB in the Scene view and nothing happens. Why, and what should they use? | In the Blender feel RMB doesn't move the view (Blender keeps it for menus); the view orbits with MMB, Shift+MMB pans. Alt+click selects a loop, as in Blender.
? Which part of the editor doesn't change with the feel? | Window names, layouts and the up axis: only keys and mouse navigation change.
! cmd:feel Blender | Switch to the Blender feel (MMB orbits)
! cmd:feel Unity | Back to the Unity feel
# Colours: Dark, Light and Emiliano
The editor's colours are a theme: Preferences > Theme, or the console's theme command. Dark is Blendity's own, close to Unity's Professional skin; Light is like Unity's Personal skin. Emiliano Light and Emiliano Dark take the palette of the author's site, defined as variables in Figma: a warm paper background (#F1EEE5) with charcoal text (#292927) in Light, the two swapped in Dark, an amber accent (#D7882B) for selection and buttons, and its signal colours for meaning: mint for focus and the green axis, red for errors and X, blue for Z, amber for warnings. The windows draw from the theme, so a list's stripes, a key's diamond, a tooltip and a ruler change with it; the Scene and Game views and the UV editor's drawing keep their own colours, which read over any picture. The choice is kept with your preferences.
? Why do the themes keep red, green and blue for the X, Y and Z axes? | Every 3D program uses them; a theme may change their shade, but changing their meaning would mislead.
! cmd:theme Emiliano Light | Switch to Emiliano Light
! cmd:theme Dark | Back to Dark
)", "edit"},
    {"Modifiers vs Components", "Non-destructive editing and Catmull-Clark", R"(
Blender's modifier stack changes a mesh on the fly without touching the original: Subdivision Surface, Mirror, Smooth... Each modifier feeds the next. Unity has no modifier stack. Any procedural change is done by a script component.
Blendity combines the two ideas: modifiers are components, shown together in the Inspector's Modifiers panel as Blender's stack. Add Modifier lists them by Blender's groups: Edit (Weld), Generate (Array, Bevel, Boolean, Decimate, Mirror, Screw, Solidify, Subdivision Surface, Triangulate, Wireframe) and Deform (Cast, Curve, Displace, Lattice, Mesh Deform, Simple Deform, Smooth). They run from the top down, and the result is cached until the mesh or a setting changes. Each header has Blender's three toggles: Edit Mode (draw the result while you edit the cage), Viewport and Render. Its menu applies, duplicates, copies to the other selected objects or moves the modifier. Apply bakes one modifier into the mesh, like Blender's Ctrl+A; Apply All bakes the whole stack.
# Order matters
Mirror then Bevel bevels the seam in the middle; Bevel then Mirror doesn't, because the seam doesn't exist yet when the bevel runs. Array then Simple Deform bends the whole row; Simple Deform then Array repeats one bent copy. Move a modifier up or down and watch: drag its name in the header to another place in the stack (a line shows where it lands, as in Unity's Inspector and Blender's stack), or use its menu's Move Up / Down. The same drag reorders a camera's filters, a texture's layers and the Sequencer's tracks; each drop is one undo step, and a click without moving still folds the header.
? You drag Bevel from the top of a stack of Bevel, Array and Smooth to below Smooth. What is the order now? | Array, Smooth, Bevel: the dragged modifier goes where the line was, and the ones below it move up.
! cmd:select Cube; component BevelModifier; component ArrayModifier | Give the Cube two modifiers, then drag Bevel's name below Array's in the Inspector
# A lathe from a line
Screw sweeps edges round an axis. Draw a profile with wire edges (Edit Mode, vertex mode: select a vertex and press Ctrl+E repeatedly to grow a line), add Screw, and the outline becomes a vase or a bottle. Screw > Screw raises each turn: springs and threads.
# Bending along a curve
GameObject > Curve adds a path: Bezier (smooth, near its points), Catmull-Rom (through every point) or Poly (straight lines). Click the curve to select it, click a point to select that point (Shift adds), then move, turn or scale points with the gizmo; Esc lets go of them. A Curve modifier on a mesh bends it along the curve: the mesh's X (or the Deform Axis) runs along the path from its start, and the other two axes stay across it, so a straight curve changes nothing. Array with Fit Type Fit Curve makes as many copies as fit the curve's length: Array then Curve, both naming the same curve, makes a fence, a chain or a ring of blocks. Each point's Tilt twists the mesh round the path and its Radius thickens it there.
# More points, by the vertex and edge keys
Curves and lattices take Edit Mode's keys for their points (your keymap's, Unity's shown first, Blender's in brackets). Click a curve's end point and press Extrude (Ctrl+E, E): a new point continues the curve, selected, ready to move. Loop Cut (Ctrl+R) with the mouse over a segment drops a point on the curve right there; over a lattice's edge it adds a row of points across it, keeping the lattice's shape. Merge at Center (Alt+M, M) joins the selected points into one; Delete removes the selected points (a curve keeps two), or a whole selected row of a lattice. Alt+C opens or closes a curve. Each is one undo step. Console: `points extrude|cut|merge <object> <index...>`, `points close <object>`, `points lattice <object> u|v|w +1|-1`.
! cmd:create Curve: Path; select Path | Make a curve to grow: click its last point, then Ctrl+E
? Why does a lattice's new row land at even spacing, not under the mouse? | Lattices are uniform grids (as in Blender): their points sit at even fractions of the box. The row is added across the edge's axis, and the old shape is kept by resampling.
# Squashing with a lattice
Select a mesh and choose GameObject > Lattice: a box of points is fitted round it and the mesh gets a Lattice modifier naming it. Click a point and move it with the gizmo: the part of the mesh near it follows. Points U / V / W add points along each side (the shape is kept); Linear follows the points exactly, B-Spline is smoother and softer. Strength on the modifier fades the effect. It is how cartoon squash and stretch, bulging muscles and bent buildings are done without touching a vertex.
# Point clouds and Gaussian splats
A point cloud is an object made of points instead of faces. Its Type (Inspector) is Points - a dot per point, Point Size across - or Gaussian Splats: each point a soft, turned ellipsoid with an opacity, whose colour changes as you walk round it (its spherical harmonics, SH Degree 0 to 3). Splats are what photogrammetry-style capture apps make: a real place or object as millions of them. Blender 5.3 added the same object (Add > Point Cloud). GameObject > Point Cloud makes an empty one of either type; Test Splats makes one filled with 10,000 random splats to try. Count says how many points it holds. Undo, duplicate and save share the points until one copy changes them.
! cmd:create Test Splats | Make a cloud of 10,000 test splats and look at its Inspector
The Scene view draws splats back to front as soft ellipses, mixed with the meshes round them. Orbit round a cloud (Alt+drag; Blender: middle-drag): each splat's colour shifts as the view does, which is its SH at work. A Points cloud beside it draws plain dots of one size, the same from every side. The Game view shows the clouds through the scene's camera, as a player would see them. F12 traces the splats in the path tracer: each splat is a glowing, fuzzy ellipsoid that a ray stops in with its opacity, so splats show in mirrors and glass, cast soft shadows onto meshes and light the meshes round them. A Points cloud is left out of path-traced renders. Render Properties > Device > GPU Compute sends the same render to the graphics card (Vulkan or OptiX); the two should give nearly the same picture.
! cmd:camera 140 20 5 | Orbit to the cloud's other side: watch the colours change (try it yourself with Alt+drag)
! cmd:create Point Cloud; pointcloud random points 10000 0 2; position 2.5 0.5 0; camera 30 20 8 1.25 0.5 0 | Put a cloud of plain Points beside the splats and compare them
! cmd:select Main Camera; window Game | See both clouds in the Game view, through the Main Camera
! cmd:engine path; device cpu; samples 8; render wait; window Render | Render the splats with F12 on the CPU path tracer (8 samples: a quick look)
! cmd:engine path; device gpu; window Render | With a graphics card, GPU Compute traces the splats there: press F12 to compare with the CPU's picture
? Why do the Points look the same from every side while the splats change colour? | Points carry one colour each. Splats keep spherical harmonics too, colour terms that depend on the direction they are seen from.
? The Points cloud is in the Scene view but missing from the F12 render. Why? | The path tracer traces meshes and Gaussian splats; a Points cloud is a viewport display of dots and has no surface or volume to trace.
? In the F12 render a splat lights the floor under it, but in the Scene view's Shaded mode it doesn't. Why? | The path tracer treats a splat as a glowing ellipsoid, so its light reaches other surfaces. The rasterized view draws each splat as its own colour over what is behind it, with no light leaving it.
? The card's render and the CPU's look almost but not exactly alike. Is something wrong? | No: both trace the same splats, but they pick their random samples differently and add the light up in a different order. More samples bring the two pictures together.
? A splat looks red from the front and blue from the side. What makes that? | Its spherical harmonics: besides the base colour, a splat keeps colour terms that depend on the direction it is seen from (SH Degree 1 to 3). At degree 0 it looks the same from every side.
? What does lowering SH Degree from 3 to 1 do, and can you get the detail back by raising it again? | It drops the higher bands, so the view-dependent colour gets simpler; raising it adds zero bands, so the dropped detail doesn't come back (Undo does).
# A cage round a mesh
A lattice is always a box; a cage can be any shape. Model a rough, closed, low-poly mesh round a detailed one (a few boxes round a character), add Mesh Deform to the detailed mesh, set Object to the cage and press Bind. Now move the cage's vertices in Edit Mode: the detailed mesh follows smoothly, near parts most. Blendity binds with mean value coordinates (Ju, Schaefer and Warren 2005): each vertex is a weighted average of the cage's vertices, weights that reproduce any move, turn or stretch of the whole cage exactly. The cage must be closed; hide it from renders (Display As Wire) and keep Mesh Deform first among the deforming modifiers.
# Vertex groups
A vertex group is a name and a weight (0 to 1) for every vertex. In the Inspector, MeshFilter > Vertex Groups > Add makes one; in Edit Mode select vertices, set Weight and press Assign. Every deforming modifier (Displace, Simple Deform, Smooth, Cast, Curve, Lattice, Mesh Deform) has Vertex Group and Invert: name a group and only its vertices move, each as much as its weight, so a Displace can rough up the top of a rock and leave its base. The groups follow their vertices through every edit: a vertex that stays keeps its weights, a new one takes what the surface had where it is.
# Weight painting
Under Vertex Groups, press Weight Paint: the mesh turns blue (weight 0) to red (weight 1) for the chosen group, and dragging over it paints. Add Weight (the brush Weight Paint starts with) raises the weights, Subtract lowers them, Set Weight moves them towards Weight, Blur evens out sharp borders, dab after dab even at low Strength. Radius is in screen pixels, Strength how much each dab gives, Falloff how it fades towards the edge of the brush. Mirror X paints both sides of a symmetric model at once; Front Faces Only stops the brush reaching the back. Each stroke is one undo step. Normalize All makes every vertex's weights add up to 1 (what a skin wants), Clean drops tiny weights.
# Automasking the weight brush
Blender 5.3 brought sculpting's automasking to weight painting; Blendity has it under Weight Paint > Automasking. Each option holds part of the mesh back from the brush, and they multiply. Topology paints only the connected piece the stroke starts on: a sleeve modelled as its own piece takes paint without the arm it touches. Mesh Boundary keeps the brush off the mesh's open edges (a collar's rim, a cut-off neck), fading in over Propagation Steps edges. Cavity paints the hollows more than the ridges, Inverted the ridges more than the hollows; Cavity Factor sharpens it, Cavity Blur looks at a wider ring. View Normal paints only the faces turned towards you, up to View Limit degrees; Area Normal only those turned the way the surface faced where the stroke began, so a stroke started on a box's top never spills over its edge. With Set Weight a half-masked vertex settles at half the Weight, not at all of it after a few strokes, as in Blender.
@ blender/source/blender/editors/sculpt_paint/mesh/sculpt_automasking.cc
! cmd:create Cube; weightpaint on; wpautomask area on | Weight Paint a cube with Area Normal on: start on the top and drag over the side
? You paint a sleeve that touches the arm, and the arm picks up weight too. Which option stops that? | Topology: only the connected piece the stroke starts on is painted, and the sleeve is its own piece.

# Vertex colours and Vertex Paint
A mesh can carry colours of its own: colour attributes, as Blender calls them, or vertex colours, as games read them (Unity's Mesh.colors, glTF's COLOR_0). Select a mesh and press Vertex Paint under its MeshFilter: a white layer called Color is added if it has none, and dragging paints it. Draw blends the brush colour in - Mix, or Add, Subtract, Multiply, Lighten, Darken - and Ctrl paints the inverse; Blur evens colours out with the neighbours, Average with the whole brush, Smear drags colour along the stroke. A stroke gives an element at most one dab's worth, as Weight Paint does, and the Automasking options are the same. A layer is one colour per vertex (Point, the default) or per face corner (New Corner Layer: a colour can change sharply across an edge). Point colours follow every edit that keeps vertex groups - Extrude and Subdivide blend them into the new vertices. Corner colours follow their face through mesh edits. Paint neighbouring faces different colours along their shared edge, then subdivide them to see the seam on their child faces. Export writes the render layer: glTF's COLOR_0, PLY's red, green, blue and alpha. To see the colours in the Shaded and Game views and in F12, tick Vertex Color on the material: it multiplies them into Base Color and Alpha, as Blender's Color Attribute node does. PLY, glTF and FBX files that carry vertex colours bring them in as a layer.
@ blender/source/blender/editors/sculpt_paint/mesh/paint_vertex.cc
! cmd:create Cube; vpaint on; vpcolor 1 0 0 | Vertex Paint a cube in red
? You painted a mesh in Vertex Paint, but the Shaded view still shows the plain material. What's missing? | The material's Vertex Color: tick it, and the render colour layer multiplies into Base Color and Alpha in the Shaded and Game views and in F12.
? What happens to a painted seam when you subdivide faces with a Corner colour layer? | Each child face interpolates the colours of its parent face, so both sides keep their own colours along the shared edge.

# Bones and skins
A skeleton is a hierarchy of bones: in Blendity each bone is a GameObject with a Bone component, under a root with an Armature. Pose it by turning bones with the Rotate gizmo, like any object. A mesh follows through its Armature (Skin) modifier: each vertex moves with the bones its vertex groups are named after, weighted. Select a mesh and choose GameObject > Armature: a bone the mesh's height is made and the mesh bound to it with automatic weights (by distance); `bone add <parent>` adds bones at a parent's tip, and Bind: Automatic Weights binds again; Weight Paint fixes what automatic weights get wrong. Linear blending makes twisted joints thin (the candy wrapper); Armature > Deform: Dual Quaternion keeps their girth. Armature > Rest Position shows the mesh unposed; `armature reset` puts the bones back, `armature apply` makes the pose the new rest. Rigged FBX and glTF characters import with all of this set up. A character saved mid-pose imports in that pose: each bone's rest is its bind pose (where it was when the skin was bound, as Blender, Unity and Maya read it), so `armature reset` gives the shape it was modelled in.
# Inverse kinematics
Turning a thigh and then a shin until the foot lands on a step is slow; IK does it backwards. An IK constraint on the shin (Chain Length 2: shin and thigh) turns both so the shin's tip reaches the Target object: move the target and the leg follows, every frame and in Play. Two bones have one exact answer (the triangle of thigh, shin and hip-to-target, the law of cosines) up to which way the knee points: a Pole object picks that. Longer chains (a tail, a spine) are solved by cyclic coordinate descent: from the tip up, each bone turns the tip towards the target, a few dozen rounds. Weight fades from the rest pose to the solution. A bone IK turns refuses the gizmo and G / R / S: move its target. GameObject > Rig > Humanoid or Quadruped makes a whole skeleton with targets (FootIK, HandIK) and poles; Auto IK on Selected Skeleton finds the legs and arms of an imported Mixamo, Unity or Rigify skeleton by their names. Console: `ik add <bone>` (makes its target and pole) or `ik add <bone> <target> [pole] [chain]`, `rig humanoid|quadruped|autoik`. All of it is in the Rigging window (Window > Rigging).
> Welman, C. (1993) Inverse Kinematics and Geometric Constraints for Articulated Figure Manipulation. MSc thesis, Simon Fraser University (CCD).
@ blender/source/blender/ikplugin/intern/iksolver_plugin.cc
? A thigh and a shin are 0.45 m and 0.43 m. Can the foot reach a target 0.9 m from the hip? | No: the chain is at most 0.88 m long, so IK points the straightened leg at it.
! cmd:rig humanoid; window Rigging | Make a humanoid rig and open the Rigging window
# Automatic weights by inpainting
Weights by distance alone (Envelope) go wrong wherever two parts sit close: a hand hanging by the thigh takes some of the leg, an inner arm some of the chest. Bind: Automatic Weights does it in two steps, after Epic's "Robust Skin Weights Transfer via Weight Inpainting" (SIGGRAPH Asia 2023). First, the vertices it can trust: those clearly nearest one bone (nearer than 0.8 of the next one's distance) and in its sight (nothing of the mesh between the bone and the vertex) take that bone whole. Then the rest are inpainted: given the trusted weights, it finds the smoothest weights for everything else, the ones that change least in curvature over the surface. That is one sparse linear solve per bone, Q w = 0 with the trusted weights fixed, Q = -L + L M^-1 L built from the cotangent Laplacian L and the vertex areas M: a bi-Laplacian, so the weights blend round joints without kinks. A loose part with nothing trusted (a button, an eye) takes the distance weights. Large meshes solve on a worker thread with a progress bar; the editor keeps drawing.
> Abdrashitov, R., Raichstat, K., Monteiro, J., Stoll, C., Dvoroznak, M., Jacobson, A. (2023) Robust Skin Weights Transfer via Weight Inpainting. SIGGRAPH Asia 2023 Technical Communications.
> Meyer, M., Desbrun, M., Schroeder, P., Barr, A. (2003) Discrete Differential-Geometry Operators for Triangulated 2-Manifolds (the cotangent Laplacian and Voronoi areas).
? Why does the solve fix some weights instead of computing all of them? | With nothing fixed, the smoothest weights are constant: every vertex the same. The trusted vertices are the boundary condition that makes the answer mean something, as the temperature at a radiator does for heat spreading through a room.
? A vertex in the armpit is about as near the upper arm as the chest. What happens to it? | It isn't trusted (the ratio test fails), so it's inpainted: it gets a smooth blend of both from the trusted vertices around it.
! cmd:skin bind | Bind the selected mesh again, by inpainting
! cmd:skin bind envelope | Compare: bind it by distance alone (Envelope)
# Weights onto clothing
A shirt, a sleeve or armour should follow the same bones as the body under it. Rigging > Transfer Weights copies them: drag the rigged body from the Hierarchy onto From, then press Transfer Weights (console: skin transfer <body> [mesh]). Each vertex of the clothing looks for the closest point on the body; it copies the body's weights there only when that point is near (within 5 % of the clothing's size) and faces the same way (normals within 30 degrees, or opposite, for a garment's inside). Everywhere else - a sleeve's end that hangs past the hand, a collar near the neck and the shoulders at once - the weights are inpainted from the copied ones, as in automatic weights. A vertex group named InpaintMask (weight over 0.5) forces its vertices to be inpainted, for places where copying would pick the wrong part. The clothing gets the body's Armature (Skin) modifier.
? A sleeve's end passes close to the hip. Plain closest-point copying (Blender's Data Transfer) gives it hip weights. Why doesn't Transfer Weights? | The hip's surface there faces sideways, the sleeve's outward from the arm: the normals disagree, so the match is refused and those vertices are inpainted from the sleeve's arm-weighted part.
! window:Rigging | Open the Rigging window (Transfer Weights)
# Auto-rig with markers
Mixamo rigs a character from a few markers: you tell it where the chin, wrists, elbows, knees and groin are, and it fits a skeleton. Rigging > Auto-Rig does the same, for people and for four-legged animals. Select the mesh and press Humanoid or Quadruped: the Scene view turns to an orthographic front view (an animal: its left side) and the Rigging window draws a little figure with the marker to place next in orange. Click it on the mesh. The marker goes inside the body, not on its skin: the click's ray enters the first part under the mouse and leaves it again, and the marker sits halfway between - the middle of the arm, not its front. With Symmetry on, placing a left marker places its right twin, mirrored across the mesh's middle; drag any marker to move it, Remove Last takes one back. Build Rig makes the skeleton with the same bone names as GameObject > Rig (Hips, Spine, Chest, Neck, Head, LeftUpperArm, ...; an animal also gets a three-bone tail), puts IK on every limb, and binds the mesh with inpainted weights. Bones the markers say nothing about follow proportions: shoulders 40 % of the way from the neck to the elbows, ankles just above the floor, a quadruped's leg tops a quarter of the way down from the withers or the hips.
? Why do the markers go to the middle of the limb and not where you clicked on its surface? | A joint turns about the inside of the limb. A marker on the skin would put the bone at the surface, and bending it would fold the mesh round the wrong axis.
? You placed the left elbow with Symmetry on. Where is the right one, and when would you turn Symmetry off? | Mirrored across the mesh's middle (same height and depth, the other side). Turn it off for a character posed unevenly, such as one arm raised.
! cmd:rig humanoid; window Rigging | Compare: the Humanoid preset rig (the same bone names Auto-Rig makes)
! window:Rigging | Open the Rigging window (Auto-Rig)
# Keyframes and the dopesheet
An animation is numbers that change over time: a bone's rotation, a door's position, a light's intensity. You set a few of them at chosen frames (keyframes) and the program fills in the frames between. Window > Animation is Unity's Animation window: select an object, press Create and it gets an Animation component and a clip (Assets/Animations/<name>.anim). Each row is one number of one object below it (Lid : Position.y); each diamond a key. Turn on Record (the red dot), move the playhead along the ruler, and move or turn objects with the gizmo or the Inspector: every change becomes a key at the playhead. Preview shows the clip on the scene as you scrub, and turning it off puts everything back, so scrubbing never changes the scene. Click a key to select it, Shift+click or drag a box for several, drag them along the ruler to retime them, Delete removes them, Ctrl+C / Ctrl+V copy them to the playhead, double-click a row to add one, right-click for how the curve leaves a key: Auto (smooth, never overshooting between two keys, Unity's Clamped Auto), Linear or Constant (a jump). In Play the Animation component plays its clip (Loop, Once, Ping Pong, Clamp Forever), before IK solves, so you can animate IK targets as well as bones. A clip names objects by their path below the animated root (Hips/Spine), so it plays on any character with the same bone names.
? Why does the clip store "Hips/Spine" rather than the bone itself? | So the clip is a separate asset you can reuse: any object whose children have the same names can play it. (Rename the bone and its rows turn yellow: the clip can't find it.)
? Two keys: 0 at frame 0, 10 at frame 20. What is the value at frame 10 with Linear, and with Constant? | Linear: 5, halfway. Constant: 0 - it holds the first key's value until frame 20, then jumps.
! cmd:window Animation | Open the Animation window
! cmd:layout Animation | Use the Animation layout (the Animation window along the bottom)
# Curves and tangents
The dopesheet says when keys are; the Curves view (the Animation window's Curves button, as Unity's) says how the value travels between them. Each property is a line of its value over time: x red, y green, z blue. Click track names to choose which curves show (Ctrl+click for several), F to frame them, the wheel to zoom the values. Drag a key to move it in time and value (Shift: one direction only). A selected key shows its tangent handles: the slope the curve leaves it at. Drag one and the key turns Free Smooth (the same slope both sides, so the motion stays smooth); right-click for Broken (each side its own slope: a bounce, a sudden turn), Flat (level: an ease in and out) or back to Clamped Auto (worked out from the neighbours, never overshooting). The curve is a cubic Hermite spline: between two keys, the one smooth curve with their two values and those two slopes.
? A ball drops and bounces. Which tangent mode suits the key where it hits the floor? | Broken: it comes down steeply (a big negative in slope) and leaves going up (a positive out slope), a sharp corner at the floor.
? Why does Flat at both ends of a door's swing look natural? | The slope is 0 at each key, so the door starts slowly, speeds up and slows to a stop (an ease in and ease out).
! cmd:window Animation | Open the Animation window (then Curves)
# Physics for animation: the center of mass
Cascadeur makes keyframed animation physical by weighing the body. Blendity does the same: each bone weighs the share of the skinned mesh it moves (its volume, scaled so the whole is the Armature's Body Mass, 75 kg unless you change it), and an armature without a skin gets capsules round its bones. The Animation window's Center of Mass button draws where the body's center of mass goes over the whole clip, where it is at the playhead, and the point straight below it. A standing pose looks balanced when that point is over the feet.
! cmd:window Animation | Open the Animation window (then Center of Mass, with a character selected)
? Why does a character with heavy legs keep its center of mass lower than one with heavy arms raised? | Each bone's mass sits where its share of the mesh is; the center is the mass-weighted average of those places.
# Animation assistants: switched on when you want them
Blendity has tools that make animation for you - the physics tools (center of mass, contacts, flight, AutoPhysics, the ragdoll, AutoPosing, spring bones), Walk Cycle, footsteps along a path, Locomotion in Play and AI inbetweening. Not every animation needs them, so each is a switch in Preferences > Animation Assistants: the physics tools and Walk Cycle start on, the others off. A tool switched off is simply not there - no buttons, no overlays, its console command says how to turn it on. Animating by hand never changes: keys, curves, Record, posing and the IK and FK controls work the same with every assistant off, and whatever an assistant makes is ordinary keys you edit, delete or undo like your own.
! cmd:assist list | List the assistants and whether each is on (console: assist on walk, assist off physics)
? You switch the physics tools off: what happens to the keys AutoPhysics wrote last week? | Nothing: they are ordinary keys in the clip. Only the buttons and overlays go.
# Walk Cycle: walking made from the rig
Walk Cycle (on from the start; Preferences > Animation Assistants switches it off) makes walking and running cycles from the rig, as 3ds Max's CATMotion does: pick a preset - walk, jog, run, sneak, limp, or walk, trot, gallop for four legs - in the Rigging window's Walk Cycle section, change any of its numbers (speed, stride, how long each foot stays down, foot lift, heel-toe roll, bounce, sway, hip twist, arm swing, lean, crouch) and press Generate. Each foot is planted at one spot for as long as it is down, so it never slides; the pelvis bounces, sways and twists over the planted foot, the spine turns back against the hips and the arms swing against the legs. The stride follows the leg's length (the Froude number), so the same preset looks right on a child or a giant. In Place makes a treadmill loop for games; off, the body walks forward through the clip. The keys land on the rig's own controls - the hips, the feet's IK targets, spine and arms - so you tweak the result by hand like any animation. Console: walk cycle run 4 2 travel, walk set bounce 0.04, walk save MyWalk.
! cmd:rig humanoid; anim new Walk; assist on walk; walk cycle walk 1.4 2 travel | A person walking two cycles forward (Walk Cycle switched on)
? Why does a run have frames with both feet off the ground and a walk never? | Each foot is down for less than half the cycle in a run (Feet Down under 0.5), so there are moments when neither is; a walk keeps each down for more than half.
? A character twice as tall walks with the same preset: why are its steps not just twice as long and as quick? | The Froude number: at the same look its speed grows with the square root of its leg, so its steps are twice as long but only 1.4 times slower.
# Footsteps: walking along a path
Footsteps (switch it on in Preferences > Animation Assistants) walks a character along a curve, as 3ds Max's Biped footsteps do. Draw a path (Add > Curve > Path), pick it in the Rigging window's Footsteps section and press Walk Along Path: footprints are laid along it, left and right in turn, at the stride of Walk Cycle's style - shorter for the first and last steps and in turns, the inner foot's shorter than the outer's - and each lands on whatever is under it (a floor, a ramp, the stairs' steps). The character is keyed walking on them: each foot planted on its print, the pelvis carried over the planted feet at their height, swaying and twisting with the gait, the swing foot lifted higher over a step up. Every print is an object of its own (blue left, red right, its landing frame on it): move or turn one with the gizmo, change its Frame in the Inspector, and Update walks the character on the prints as they are; Re-plan lays them out along the path again (after changing the path or the style) and keeps the ones you moved by hand. The keys are ordinary keys, one undo step each time. Console: walk path <curve>, walk steps update, walk steps replan.
! cmd:rig humanoid; anim new Steps; assist on footsteps; create Curve: Path; select Humanoid; walk path Path | A person walking along a path on its footprints (Footsteps switched on)
? Why are the inner foot's steps shorter in a turn? | It walks a smaller circle: both feet take the same number of steps, so the inner foot covers less ground with each.
? You drag one print 10 cm sideways and press Re-plan: where does that print end up? | Where you put it: Re-plan keeps prints moved by hand and lays out only the others.
# Locomotion: walking live in Play
Walk Cycle and Footsteps write keys; Locomotion (switch it on in Preferences > Animation Assistants) walks a character live in Play instead, as a game's locomotion controller does. Add the Locomotion component to the character's root and press Play: W walks forward, Shift+W runs, A and D turn, S steps back slowly - or a PlayerController, a Rigidbody or a script's set_move moves the character and Locomotion follows. Each frame the gait goes on with the speed (the walk blending into the run as it speeds up), each swinging foot is aimed at where the body will be when it lands and put on whatever is under it there - a ramp, stairs - and the pelvis stays within reach of both feet, leaning into turns. Let go and it finishes the step it is taking, then stands with both feet down. Upper Body off leaves the spine, head and arms to an Animation clip (carrying something, aiming) while Locomotion walks the legs. Nothing is keyed: Stop puts everything back.
! cmd:rig humanoid; assist on locomotion; component Locomotion | A person with Locomotion: press Play, then W, A, D and Shift
? Why does a foot land where the body will be, not where it is now? | The body moves while the foot swings: aiming at where the body will be half-way through the next stance keeps it under the body, so the step looks balanced at any speed.
? You let go of W mid-step: why doesn't the character freeze on one leg? | It finishes the step under way - the swinging foot lands - and only then stands still.
# Automatic walking: which tool when
Blendity has three ways to make a character walk, each a switch in Preferences > Animation Assistants (Walk Cycle on from the start, the other two off until you want them; hand animation works the same either way). Walk Cycle makes a loop or a straight walk from a preset - the quickest start for a game's walk, run or sneak. Footsteps walks a character along a curve on footprints you can move one by one - for a route, a corner, stairs. Locomotion walks it live in Play wherever the keys, a controller or a script move it - nothing is keyed. The first two write ordinary keys you edit like your own (and AutoPhysics can make them physically possible afterwards); the third never touches the clip.
! cmd:assist on walk; assist on footsteps; assist on locomotion; assist list | Switch the three walking tools on and list the assistants
? You need a character to climb a staircase in a cutscene: which tool? | Footsteps: lay a path up the stairs; each print lands on a step and the body is keyed walking on them.
? A game character must walk wherever the player steers it: which tool? | Locomotion: it steps live in Play from how the character moves, so nothing has to be keyed for every direction.
# AI inbetweening: the motion between two keys
AI Inbetweening (Preferences > Animation Assistants; it needs its download - ONNX Runtime and the model, about 25 MB - offered the first time you switch it on, or Install there, or the console's ai install) fills the motion between two keys with a small network trained on ten hours of the CMU motion-capture database, as Cascadeur's AI Inbetweening does. Put the playhead between two keys, pick a style (walk, run, jump, fall, crawl, combat, acrobatic or other) and press AI Inbetween in the Animation window: the span is made in the background and shown as a purple ghost; Variation makes it again a little differently, Apply writes it as keys (one undo step). Only that span changes - the keys at its ends and everywhere else stay exactly as you set them - and if you change a key at either end afterwards the ghost turns grey: generate again. Spans of up to about a second work best: longer ones slide the feet more (Contacts and AutoPhysics clean them up). Fit to Clips teaches the network how your character moves from the clips of yours that animate it (its last layer, fitted in the background in a few seconds; ai finetune off goes back to the shipped model).
! cmd:rig humanoid; anim new Inbetween; anim key Hips Position 1 0 0.95; anim key Hips Position 1 40 0.95; assist on ai; ai style walk; ai span 0 40 | A person with two keys 40 frames apart, AI Inbetweening asked to fill them (it says how to get its download if it isn't installed)
? Why does AI Inbetween leave the keys at both ends exactly as they were? | It only makes the frames strictly between them: the network is given both ends and only fills the gap, so your poses stay yours.
? You move the second key after generating: why does the ghost turn grey instead of updating? | Nothing changes your keys on its own: the made span belongs to the old keys, so it waits for you to press AI Inbetween again.
# Importing models: their materials made for you
Drop a model onto the window (or File > Import, or the console's import <file>) and Blendity does what Unity's importer does. The file goes into Assets/Meshes, its textures into Assets/Textures/<model>, and every material into Assets/Materials/<model>/<name>.mat, already on the model's meshes: edit a .mat and every copy of the model changes with it. Textures packed inside the file (FBX's Embed Textures, a .glb's images) are taken out. A link that points somewhere that no longer exists (another machine's C:\ path) is looked for beside the model, in its .fbm folder and in a textures or images folder. A material the file left bare gets a texture set found by name: Body_BaseColor, Body_Normal, Body_Roughness, T_Body_ORM and so on, matched to the material's or the mesh's name, or the folder's only set. The finder looks through the folders around the model (its own and three levels below, and the folders beside it, as Sketchfab's source/ and textures/ are laid out), reads two-word names (Base_color, Normal_OpenGL), ignores sizes (_2k, _4096), and pairs each bare material with the set its name is likeliest to own; the Console says which file went where, and a wrong guess is one slot to change in the material's Inspector. Gloss and smoothness maps are inverted into roughness, and packed maps (glTF's metallic-roughness, Unity's metallic-smoothness, Unreal's ORM) are split into the channels Blendity reads. A mesh with no material at all gets one named after it. Importing the model again keeps the .mat files you edited.
! cmd:window Project | Open the Project window (Assets/Materials/<model> holds an imported model's materials)
? A model's textures are in a folder called "textures" beside it, but the FBX names a path on someone else's computer. What happens? | Blendity looks for the file by its name beside the model, in its .fbm folder and in textures/images folders, and uses the one it finds.
? You recoloured an imported model's material and import the model again. Is your colour lost? | No: the .mat file already exists, so the import uses it as it is.
? A Sketchfab download has source/model.fbx and textures/Body_Base_color.png, and the FBX names no textures. Is Body textured? | Yes: the finder reads the folders beside the model and pairs Body with the Body_Base_color set; the Console says so, and the Inspector can change it.
# Textures stream in (round 447)
Opening a big imported scene used to freeze the window while every texture was decoded in the first frame that showed it. Since round 447 the Scene, Game and Camera Preview views draw a material's colours at once and a worker loads the image files, a batch at a time; each batch that lands makes the materials resolve again and the maps appear. Renders, bakes and exports never stream - they wait for every file, so a saved picture is always whole. A frame also sends the card at most 48 MB of material maps while it streams, so hundreds of textures don't land in one frame. A file that won't load is tried once: its material shows it missing (the log says so, once) until you fix the file. In a script, `perf wait` waits for the stream and `perf frames N` steps N frames; the numbers are in docs/PERFORMANCE.md.
? Why does a freshly opened scene show plain colours for a moment and then its textures? | The views draw before the files are decoded: a worker loads them and the maps appear as each batch lands, instead of one long frame holding everything.
? Does an F12 render or an export use the plain colours while textures stream? | No: renders, bakes and exports are outside the stream - they decode every file they need first, so their pictures never show a missing map.
! cmd:window Profiler | The Profiler: open a large scene and watch the first frames stay short while the maps arrive
# Shape keys: faces and morphs
A shape key (Blender's name; Unity says blend shape, glTF morph target, MMD vertex morph) is a named offset of a mesh's vertices: a smile, a blink, a puffed cheek. The mesh keeps its basis shape and each key; the MeshRenderer's BlendShape sliders say how much of each is added, from 0 to 1, before the skin bends the mesh, so an expression moves with the head. Imported FBX, glTF, MMD and VRM characters bring their keys and values. The weights are ordinary numbers to key in the Animation window (Add Property > MeshRenderer > BlendShape/...). Console: shape list, shape add <name> [amount] (a key pushing the surface out along its normals), shape set <name> <weight>, shape remove <name>.
! cmd:create Sphere; shape add Puff 0.2; shape set Puff 0.5 | A sphere with a shape key "Puff", half applied (see MeshRenderer > BlendShape/Puff)
? Why are shape keys added before the skin rather than after? | So the expression is bent with the bones: a smile keyed on the face turns with the head instead of staying where the face was at rest.
? An imported face has 50 keys. Does every frame cost 50 times as much? | Only the keys with a weight above 0 are added.
! cmd:create Cube; shape add Smile; export glb Exports/Learn Smile.glb | A cube with a shape key exported to the project's Exports/Learn Smile.glb: the file holds it as a morph target named Smile (FBX as a blend shape)
? You export an avatar for VRChat and its visemes are gone in Unity. What's the first thing to check? | The log: a Subdivision Surface changes the mesh, and a Skin whose rig isn't exported (Armatures and Animation off) poses it, so the keys are left out and the log says which - apply the modifier, or export the rig. Export's Shape Keys option must be on.
# Importing: preview the look
A model dropped onto the window (or opened with File > Import) is shown first, in the Import Preview (task 0152): the
model on a slow turntable (drag to turn it) lit from the preview's own camera, with the import's notes beside it - what the
file held, which textures were found. The Shading row decides how every material comes in before anything is
written: As Imported (what the file made: a VRM's MToon, an MMD's toon), PBR, or a toon style - Classic, Guilty
Gear, Soft Anime, Painterly, Manga - over the file's materials (their maps stay). Outline puts a line on every mesh.
Import writes the model, its textures and the .mat files with that shading into Assets (a model imported before gets
its existing .mat files rewritten with the look, unless As Imported); Cancel writes nothing. Several files dropped at
once take their turns, one preview after another.
Preferences > Import turns the preview off (the model comes in at once, as before) and sets the shading it opens
with. From the console, import <file> <shading> skips the dialog: import Assets/Meshes/hero.fbx guiltygear.
? Why pick a toon style at import rather than afterwards? | The .mat files are written with it, so every copy of the model and every scene that uses them has the look from the start; the Materials window changes them later all at once.
! cmd:window Project | Open the Project window: drop a model onto the Scene view to see the Import Preview
# MMD models: PMX and PMD
MikuMikuDance characters (.pmx, and the older .pmd) import like any model: drop one onto the window. MMD measures in units of 8 cm and faces its characters the other way, so the model comes in scaled to metres and turned to face +Z like every other character. Its bones point at their tails, and the standard ones get the names Blendity's rig tools read (左ひざ becomes LeftLeg, 頭 Head), so Walk Cycle, Add IK and the physics tools find the legs, spine and head. Hair, skirt and accessory bones keep their own names. The legs' IK comes with it (an IKConstraint on each knee, aimed at the foot's IK bone, with a pole in front of the knee). Bones MMD simulates (hair, skirts, ribbons) become Spring Bones chains. Faces (vertex and group morphs) become shape keys under their Japanese names. Materials are Toon-shaded with MMD's colours, textures and toon ramp, and the model's edge becomes an Outline. Bone, UV and material morphs, and bones that copy another's turn (twist and eye helpers), are listed in the Console as not carried over.
! cmd:window Project | Open the Project window: drop a .pmx or .pmd there or onto the Scene view
? Why does an MMD model come in 0.08 times its size in the file? | MMD's unit is about 8 cm: a model 20 units tall is a 1.6 m person in metres.
? A PMX's hair swings in MMD. What makes it move here? | Its simulated bones become Spring Bones chains, which move in Play and can be baked into keys.
# MMD motions: VMD dances on your character
A .vmd file is a MikuMikuDance motion: keys for bones by their Japanese names, for the face's morphs, and switches for the legs' IK. Drop one onto the Scene view with an MMD character selected (or File > Import, or the console's import <file>) and it becomes Assets/Animations/<character>/<motion>.anim, played by the character's Animation component and open in the Animation window like any clip. MMD keys a bone as a turn in its rest frame; Blendity's bones point at their tails, so each key is converted into the bone's own rotation, and MMD's timing curves become the keys' slopes - where a curve can't follow a long turn exactly, the frames between are keyed from the true arc. Morph keys land on the BlendShape sliders of every mesh that has the morph; IK switched off in the motion keys the constraint's Weight to 0. Bones the character hasn't are listed in the Console. MMD's own camera and lights aren't imported.
! cmd:window Project | Open the Project window: drop a .vmd onto the Scene view with its character selected
? A motion made for one MMD model is dropped onto another. Does it fit? | Yes, as far as the bones are standard: they are matched by MMD's names (左ひざ, 頭), so any model with them plays it; extra bones are listed as not found.
? Why does a long turn get a key on every frame between two of the motion's keys? | A clip's curves are Euler angles; a big turn interpolated in angles drifts off MMD's arc, so the frames between are keyed from the arc itself.
# VRM characters: VRoid and UniVRM avatars
A .vrm file is a glTF with the VRM extension: the format VRoid Studio, UniVRM and most VTuber tools write, in its 0.x or 1.0 form. Drop one onto the Scene view and it comes in as a character facing +Z: its humanoid bones named for the rig tools (leftUpperLeg becomes LeftUpLeg, head Head), so Walk Cycle, Add IK and the physics tools find them; its expressions (A, I, U, E, O, blink, joy...) as shape keys on the meshes they move, each the weighted mix of morph targets the file says; its spring bones (hair, skirts, ribbons) as Spring Bones chains with the file's stiffness, drag, gravity and radius; and its MToon materials as Toon shading with the shade colour, toony edge and an Outline of the width the file asks for. The model's title, author and license are listed in the Console: a VRM's terms (what it may be used for) belong to its author.
! cmd:window Project | Open the Project window: drop a .vrm onto the Scene view
? A VRM 0.x and a VRM 1.0 of the same avatar: why does Blendity turn one of them around? | A 0.x model faces -Z in the file and a 1.0 model +Z; both are turned to face +Z here, like every character.
? Where did the expression "blink" go? | It is a shape key on each mesh the file binds it to: the MeshRenderer's BlendShape/blink slider, animatable like any key.
# VRChat avatars: visemes and the checklist
VRChat moves an avatar's mouth with 15 shape keys named vrc.v_sil, vrc.v_pp ... vrc.v_ou, one per mouth sound (a viseme). Sculpting fifteen mouths is slow, so Blendity does what the CATS Blender plugin does: you sculpt three - AA (open), OH (round) and CH (wide) - and Create Visemes mixes them into the fifteen (dd is 0.3 AA and 0.7 CH, ou all OH; sil moves one vertex a hair, because Unity drops a key that moves nothing). Window > Avatar is the avatar's home: Create Visemes, then a checklist of what VRChat and Unity's Humanoid import expect - the 15 Humanoid bones and Unity's names for them, a T or A pose, a height between 0.5 and 5 m, the root at the origin, upright and facing +Z, the visemes, eye bones for Eye Look, and the VRChat PC rank (round 355's budget). Each item is green when it passes, amber when not, with a Fix where one exists. Humanoid Rig with a mesh selected fits the skeleton to it: its feet at the mesh's bottom, its head at its top. The Inspector says under a mesh's shape keys when one moves nothing, two share a name, or visemes are missing.
> CATS Blender Plugin, Create Visemes (github.com/absolute-quantum/cats-blender-plugin, MIT)
> VRChat Creator Docs: Avatar Descriptor, Lip Sync (creators.vrchat.com/avatars/creating-your-first-avatar)
! cmd:create Sphere; shape add AA; shape add OH; shape add CH; visemes | Three mouths on a sphere, then the 15 vrc.v_* keys mixed from them (the Inspector lists them)
! cmd:window Avatar | Open the Avatar window: select a character's mesh or rig for its checklist
? Why sculpt three mouths rather than fifteen? | The fifteen visemes are mixes of an open, a round and a wide mouth; Create Visemes builds them from AA, OH and CH, as CATS does, and you refine any by hand after.
? The checklist's Visemes item is amber with "0 of 15". What does its Fix do? | It selects the avatar's face mesh and runs `visemes`: the 15 keys from its AA, OH and CH (sculpt those first).
# VRChat avatars: Fix Model
A character from MikuMikuDance, Mixamo, VRoid or another program rarely comes as Unity's Humanoid import wants it: bones named in Japanese or with a "mixamorig:" prefix, extra bones between the hips and the spine, bones that move nothing, IK that VRChat won't run, a dozen meshes and the same material in several slots. Fix Model (the first button in Window > Avatar, as in the CATS Blender plugin) does it in one Undo step: the 15 Humanoid bones get Unity's names (MMD's Japanese translated, Mixamo's prefix dropped); a bone between two of them - MMD's Center above the hips - is merged into the one above, its weights with it; bones that move no vertex go (never a Humanoid bone, an eye, a twist bone or a spring chain); IK and empty vertex groups go; the avatar's meshes become one, Body, keeping every shape key; slots holding the same material become one. The skinned body doesn't move: weights go where the bones went, and the clips' tracks follow their bones. Its options (Keep Twist Bones, Remove Zero-Weight Bones, Remove Constraints, Join Meshes, Combine Materials) are under the button.
> CATS Blender Plugin, Fix Model (github.com/absolute-quantum/cats-blender-plugin, MIT)
> Unity Manual: Humanoid Avatars (docs.unity3d.com/Manual/AvatarCreationandSetup.html)
! cmd:rig humanoid; avatar fixmodel | A Humanoid Rig, then Fix Model: its IK removed and the bones that move nothing gone (the Console lists each step)
? Why does Fix Model merge a bone above the hips instead of deleting it? | Its vertices would lose their bone; merged, its weights go to the hips, so the body moves as before.
? Your avatar's face has 15 visemes and its body none. What happens to the visemes when Fix Model joins them? | They stay on the face's vertices: Join carries every shape key by name, zero on the vertices that come from the body.
# VRChat avatars: Model Options, Pose and Shape
Under Fix Model the Avatar window has the CATS plugin's smaller tools, each one Undo step. Model Options: Merge Weights (the selected bones into their parents, weights and all), Delete Zero Weight Bones, Join Meshes, Separate by Material, Loose Parts or Shape Keys (the faces a key moves apart from the rest - the rest of the body then needs no shape keys at all, which VRChat's ranks reward), Remove Doubles, Apply Transforms (the shape keys turn with the vertices), Recalculate or Flip Normals, and Connect Bones (each bone pointed at its one child). Pose and Shape: Pose to Shape Key keeps a pose as a key; Apply as Rest Pose makes the pose the rest, the meshes taking its shape and their keys carried through; Apply Shape Key as Basis adds a key into the mesh and makes a '- Reverted' key to take it back; Sort Shape Keys puts the visemes in VRChat's order; T-Pose and A-Pose turn the arms level or 45 degrees down and apply that as the rest.
> CATS Blender Plugin, Model Options and Pose tools (github.com/absolute-quantum/cats-blender-plugin, MIT)
! cmd:rig humanoid; avatar apose | A Humanoid Rig turned to an A pose: its arms 45 degrees down, applied as the rest
? Why carry the shape keys through Apply as Rest Pose? | A key is an offset of the mesh at rest; when the rest changes, the offsets change with it, or a smile made in a T pose would pull the mouth sideways in the A pose.
? What does Separate by Shape Keys buy you? | The faces no key moves become a mesh without shape keys, which is cheaper to skin; VRChat counts the skinned meshes and their keys.
# VRChat avatars: Decimation, Bone Root and Bone Merging
VRChat ranks an avatar by its triangles and by its PhysBones (one component a spring chain, and every bone it moves). The Avatar window's Decimation cuts the triangles with a Decimate modifier on each mesh, one ratio so the avatar comes to the number you give, choosing the meshes as the CATS plugin's modes do: Smart cuts every mesh and keeps its shape keys; Safe only meshes without keys; Half only meshes with fewer than 4 keys; Full every mesh, its keys dropped first. Exclude names meshes never cut (the face, whose visemes want every vertex). Bone Root puts spring chains that share a parent and a name (Hair_L, Hair_R) under one RootBone_ bone: VRChat then needs one PhysBone for the group, and the budget counts it so. Merge Bones merges a share of each chain's bones into their parents, evenly along it - fewer PhysBone transforms, the weights going with them.
> CATS Blender Plugin, Decimation, Bone Root and Bone Merging (github.com/absolute-quantum/cats-blender-plugin, MIT)
> VRChat Creator Docs: Avatar Performance Ranking System (creators.vrchat.com/avatars/avatar-performance-ranking-system)
! cmd:rig humanoid; avatar boneroot | Bone Root on a fresh Humanoid Rig: no chains to group, as the Console says
? Why keep the face out of a decimation? | Its visemes move many small vertices around the mouth; a cut there makes the lips jagged when they move, while the body loses little.
? What does Bone Root change in VRChat's ranks? | The PhysBone components: the grouped chains share one, the root's, so the count drops by all but one for each group.
# VRChat avatars: Eye Tracking and the Texture Atlas
VRChat's Avatar Descriptor moves the eyes to look at people near the avatar (Eye Look) and shuts them (blinks) when it has eye bones and blink keys. Set Up Eyes in the Avatar window does what the CATS plugin's Eye Tracking does: it finds the eyes - a vertex group or a mesh named for an eye (Eye_L, LeftEye, Eyes; not a brow, lash or lid) - puts LeftEye and RightEye bones under the head at their middles (left is the rig's -X, as Unity's rigs face +Z), makes the eyes follow them (a skinned eye's vertices weighted fully to its bone, a separate eye mesh parented to it), and splits a Blink key (and LowerLid) into vrc.blink_left and vrc.blink_right by side. Eye Movement and Eye Blinking choose which. The Test buttons turn the eyes and shut them, and Reset puts them back. Make Atlas bakes each of the avatar's meshes into one texture set with one material, as CATS' Material Combiner does: fewer draw calls, which VRChat's ranks count as material slots.
> CATS Blender Plugin, Eye Tracking and Material Combiner (github.com/absolute-quantum/cats-blender-plugin, MIT)
> VRChat Creator Docs: Avatar Descriptor, Eye Look (creators.vrchat.com/avatars/avatar-descriptor)
! cmd:rig humanoid; avatar eyes | Set Up Eyes on a bare Humanoid Rig: no eyes to find, as the Console says (add eye meshes named Eye_L and Eye_R under the head, then try again)
? Why split one Blink key into a left and a right? | VRChat blinks each eye with its own key (vrc.blink_left, vrc.blink_right); one key sculpted for both is cut at the face's middle.
? What does the atlas change in VRChat's ranks? | Material slots: each mesh ends with one material, one texture set, so one draw call.
# VRChat avatars: Merge Armatures, Attach Mesh, Translate, Export
Hair, an outfit or a prop often comes with its own armature. Merge Armatures takes it into the avatar's, as the CATS plugin does: the bones both have (Head, Hips) become one, its other bones hang from the avatar's bone of their parent's name, and its meshes are skinned to the avatar - at rest nothing moves, and the hair then turns with the avatar's head. Attach Mesh gives a selected rigid prop (a ring, a hat) wholly to one bone. Translate renames Japanese shape keys and materials from a dictionary of MMD's common names (まばたき Blink, あ A, 肌 Skin), the key weights following. Export for VRChat writes the avatar as Unity wants it - FBX, Y up, metres, its skeleton, skin and shape keys - and first says how many of the checklist's items pass and its VRChat PC rank, warning when it would go out past Poor or without its visemes.
> CATS Blender Plugin, Custom Model, Translate and Export Model (github.com/absolute-quantum/cats-blender-plugin, MIT)
! cmd:rig humanoid; avatar translate | Translate on a fresh Humanoid Rig: its names are English already, as the Console says
? Why does the merged hair stay where it was at rest? | A skin moves a vertex by its bone's pose against its rest, in the world: the avatar's Head rests where the hair's did, so at rest the move is nothing; posed, the hair follows the avatar's head.
? What does Export for VRChat check before it writes? | The avatar's checklist and its VRChat PC rank: it says how many items pass, and warns when the rank is past Poor or the 15 visemes are missing.
# VRChat worlds: Colliders and baked lighting
A world's floors and walls need collision, and its lighting baked. The Collider component (Add Component > Physics) gives an object its physics shape apart from its mesh, as Unity's colliders do: Box, Sphere and Capsule (what engines collide fastest), Convex (the mesh's hull) or Mesh (its triangles, for still objects). Tick Fit to Mesh and it is sized to the mesh; the Scene view draws it as a green wire, Play's physics (Jolt) uses it, and an export writes it as its own mesh named the way the engine reads it - <name>_Collider for Unity (the Blendity bridge's import postprocessor makes it a MeshCollider), UCX_<name>_00 for Unreal's FBX import, <name>-convcolonly for Godot (the Export dialog's Colliders). Generate Lighting bakes only what has Contribute GI on (Unity's Static); with nothing marked it says so and offers Mark Static Meshes, which ticks every mesh that stays still (no Rigidbody, no Skin, no Animation).
> Unity Manual: Collider components; Lighting > Static GameObjects (docs.unity3d.com)
> Unreal Engine docs: FBX Static Mesh Pipeline, collision (UCX_) (dev.epicgames.com)
! cmd:create Cube; component Collider | A Cube with a Collider: a Box the size of its mesh, drawn as a green wire
? Why give a detailed wall a Box collider instead of its mesh? | A box is what physics tests fastest, and players walk along the wall, not its carvings; VRChat worlds run better with simple colliders.
? Generate Lighting says no object has Contribute GI on. What does Mark Static Meshes tick? | Contribute GI on every mesh that doesn't move - none with a Rigidbody, a Skin or an Animation - so the bake has its surfaces.
# VRChat worlds: LOD Groups
A world full of trees and rocks runs faster when the far ones have fewer triangles. The LOD Group component (Add Component > Rendering) does what Unity's does: LOD0 is the mesh itself, and each next level a Decimate of it (a share of its triangles) shown while the object stands smaller on screen - each level's Screen Height is the share of the view's height the object must reach for it, and Cull Below Last hides it once it's smaller than the last. The Game view switches the levels as the camera moves; an export writes each level as <name>_LOD0, <name>_LOD1..., the names Unity's model import builds its LOD Group from. The levels are made with meshoptimizer (Blender's libraries); without it the object draws and exports whole. A skinned or keyed object, whose shape changes every frame, is drawn whole in the Game view (its export still has its levels).
> Unity Manual: LOD Group; Importing LOD meshes (docs.unity3d.com)
! cmd:create Sphere; component LODGroup | A Sphere with an LOD Group: three levels (the mesh, half its triangles, a quarter)
? Why does an exported tree come out as Tree_LOD0, Tree_LOD1 and Tree_LOD2? | Unity's model import sees the _LOD suffixes and builds an LOD Group from them.
? A tree's LOD2 shows when it is still big on screen. What do you change? | LOD1's Screen Height (and LOD2's): a level shows while the object's height on screen is at least its share; lower the thresholds to keep the detailed levels longer.
# Animatics and cinematics: cards and camera cuts
The Sequencer lays out more than animation clips. An animatic starts as drawings held on screen: drop an image or a paper from the Project window onto a lane and it becomes a card - a picture shown full-frame over the Game view (letterboxed on black) for its bar's length, and over Render Animation's frames, so a storyboard plays and renders as a film before anything is modelled. A camera cut bar (seq cut <camera> <track> <start> [frames]) switches the scene's camera for its length, as Unreal's Camera Cut track does - in Play and in the Sequencer's Preview, which gives the camera back when it ends. The topmost track's card or cut wins where two overlap.
> Unreal Engine docs: Sequencer, Camera Cut Track (dev.epicgames.com)
! cmd:seq new Animatic; window Sequencer | A new sequence in the Sequencer: drop images or papers onto a lane for cards, and add camera cuts with seq cut
? How does a storyboard become a first cut of the film? | Each drawing a card on the timeline, held for its shot's length; Render Animation renders the cards as frames, so the animatic plays at the film's timing before any shot is built.
? A cut to the close-up camera and a wide shot's card overlap. Which shows? | Both work at once: the cut chooses the camera, the card covers the view while it lasts - the topmost track's card if two overlap.
# Sound on the timeline: dialogue, music and effects
A film is half sound. Drop a WAV file from the Project window onto a Sequencer lane (or seq sound <file.wav> <track> <start>) and it becomes a sound bar as long as the recording, played through your speakers in step with the playhead - in the Sequencer's Preview and in Play - and put back in step whenever the playhead jumps. Trim its ends to use part of it, and set its Volume in the bar's details (seq volume <bar> <v>; 1 as recorded). Render Animation mixes every sound bar into sound.wav beside the frames, and into the MP4's sound when Blendity makes the video.
> Blender Manual: Video Sequencer, Sound Strips (docs.blender.org)
! cmd:seq new Film; window Sequencer | A new sequence in the Sequencer: drop a WAV file onto a lane for its sound bar
? Why does the sound bar's length come from the file? | A sound plays at its own speed - a 3-second line of dialogue is 3 seconds of timeline. Trim its ends to use less of it.
? The rendered video has no sound. Where is it? | sound.wav beside the frames always has it; the MP4 carries it when Blendity makes the video itself (the build with Blender's libraries) or with an ffmpeg program found.
# A video from Render Animation
Render Animation writes each frame as a PNG in Renders/<scene>_animation_<time>, then makes an MP4 of them - with the Sequencer's sound, if it has any - when it can. The build with Blender's libraries makes it itself, through FFmpeg, as Blender does. The dependency-free build can't: when it finishes, its message offers Blender's libraries for this build in a click (or, if you turned them off, turns them back on), and an ffmpeg program on the PATH or set in Preferences works too. Until then the numbered PNGs open in any editor, or in Blender's Video Sequencer.
> Blender Manual: Render Output, FFmpeg Video (docs.blender.org)
! cmd:libs | Lists Blender's libraries this build uses - FFmpeg is the one that makes the MP4
? Render Animation finished with frames but no MP4. Why? | This build runs without Blender's libraries, and no ffmpeg program was found; the message's Fix gets the libraries (downloads them, or turns them back on).
? Where does the video go? | Beside the frames' folder in Renders, named for the scene; a sequence with sound bars also leaves its sound as sound.wav in the folder.
# Quick objects, names and the console
GameObject > 3D Object makes primitives as Unity does - Cube, Sphere, Capsule (2 m tall, a character's stand-in), Cylinder, Plane and the rest - at the view's centre, and a new Camera where the view is, looking where it looks. A second Sphere is named Sphere (1), as Unity names it, so selecting by name finds the one you mean. The console takes the same steps by name: create <kind> (an unknown kind is refused, not made empty), rotate <x y z> and scale <s> or <x y z> on the selection, set Transform.Position|Rotation|Scale, save [path], open <path>, new and saverender [path]. help lists every command.
> Unity Manual: Primitive and placeholder objects (docs.unity3d.com)
! cmd:create Capsule; rotate 0 0 90; scale 0.5 | A capsule made, then turned on its side and halved from the console
? You made a second Sphere. What is it called? | Sphere (1) - names stay unique, so select Sphere still finds the first.
? Join refused before when the last thing selected was a light. What does it do now? | The last mesh selected keeps the result, as if it had been selected last.
# Sculpting with a pen
A pen sculpts the way it draws. Its eraser end inverts the brush as Alt does - Draw digs, Clay Buildup carves, Inflate deflates - and with a mask it takes the mask away. With Use Tilt on (in the brush settings; off at first, since a pen at rest already leans), tilting it turns Clay Buildup's, Flatten's and Scrape's plane the way the pen leans, by its angle times Tilt Strength, so you can plane a cheek at an angle without turning the model; the alpha turns to the lean too, and with Mirror on the other side leans the mirrored way. The Pressure Curve beside Pressure shapes how hard you press into how much the brush does: bow it down for a light touch that builds up slowly. Sculpt and Paint share it, and it's kept between sessions. In the Adobe keymap, E switches Carve.
> Blender Manual: Sculpting, Brush Stroke (Use Tilt) and Pressure Curve (docs.blender.org)
! cmd:create Sphere; sculpt on; sculpt brush clay; sculpt tilt on | A sphere in Sculpt Mode with Clay Buildup and Use Tilt on - lean the pen as you stroke and the layer tips with it
? How do you dig a groove with a pen without reaching for Alt? | Turn the pen over: its eraser end inverts the brush.
? Your light strokes do too much. What do you change? | The Pressure Curve: bow its middle down so half pressure does far less than half.
# Each brush keeps its own size
As in Blender 5.3, every brush remembers its own Size, Strength and (in Paint) Color. A big Smooth and a small Draw stay that way as you switch between them, in Sculpt, Paint and Weight Paint. A brush you have not used yet starts with the size you had. Turn on Unified Size, Unified Strength or Unified Color in the brush section when you want one value shared by all of a mode's brushes, as before. In Paint, Hardness Pressure and Spacing Pressure let the pen shape the edge and how close the dabs fall, each through a curve you draw. What you set is saved with your preferences (brushes.txt beside prefs.txt).
> Blender Manual: Brush Settings, unified size and strength (docs.blender.org)
! cmd:create Sphere; sculpt on; sculpt brush draw; sculpt size 20; sculpt brush smooth; sculpt size 120 | Sculpt Mode with a small Draw and a big Smooth - switch the Brush field between them and each keeps its size
? You set Draw to 20 px and Smooth to 120 px. You pick Draw again. What size is it? | 20 px: each brush keeps its own size unless Unified Size is on.
? You want every sculpt brush to share one size, the old way. What do you turn on? | Unified Size in the Sculpt section (or `brush unified sculpt size on`).
? Why might a firm press give a harder, denser paint stroke with Hardness and Spacing Pressure on? | Hardness is multiplied by the curve's value at the pressure, and the spacing by 1.5 minus it, so a firm press makes a hard edge with dabs close together.
# Unity packages: bringing an asset pack in
Asset packs for Unity - VRChat avatars and worlds, prefab packs, texture sets - come as .unitypackage files. Drop one on Blendity's window, or use File > Import Unity Package... (or import <file>.unitypackage), and it is unpacked into Assets/Imported/<package name>/ with Unity's own folders, while you keep working: the job tray shows its progress and can cancel it. Models and textures are then ordinary project files - drag a model into the scene as any other. Scripts, shaders, prefabs and materials are kept exactly as they were, for the engine to run them later, and each file's Unity GUID is kept in the folder's .unity-guids so a package going back to Unity finds the same assets. A path inside the package that would land outside its folder is left out and named.
> Unity Manual: Importing local asset packages (docs.unity3d.com)
! cmd:window Project | The Project window, where an unpacked package's folder appears under Assets/Imported
? Where do a package's files go? | Assets/Imported/<package name>/, in the same folders they had in the Unity project.
? Why are the scripts kept but not run? | Blendity doesn't run Unity's C# or Udon - the code stays intact for Unity, where the work is finished.
# Unity prefabs and scenes
Once a package is unpacked, its prefabs and scenes come into the scene whole: import <file>.prefab or <file>.unity (or drop one on the window) and its objects appear under one root named for the file, with Unity's hierarchy and transforms - Unity and Blendity share Y-up and the same handedness, so nothing flips. Meshes are found by their Unity GUID, an FBX's part by the fileID its .meta names; Unity's built-in Cube, Sphere, Plane and the rest become Blendity's; lights, cameras and Box / Sphere / Capsule / Mesh Colliders become Blendity's own; nested prefabs come in with their position, rotation, scale, name and active overrides. Everything else - your scripts, Udon, VRChat's components - becomes an Engine Component holding its data exactly as Unity wrote it, kept for the way back to Unity. A model dragged into a prefab (how a VRChat avatar's prefab is made) comes in as its objects, with the Avatar Descriptor and PhysBones on its root. The whole import is one Undo step.
> Unity Manual: Prefabs, and the YAML scene format (docs.unity3d.com)
! cmd:window Project | The Project window: an unpacked package's .prefab and .unity files are under Assets/Imported - import one to bring its objects in
? A prefab's script didn't run in Blendity. Is it lost? | No - it's an Engine Component with its fields as Unity wrote them, kept byte for byte for the way back.
? Why does the imported scene sit under one object named for the file? | So the whole of it moves, hides or deletes together, and one Undo takes the import away.
# Unity materials and VRChat's components
A package's Unity materials (.mat) open as Blendity materials, read by their shader: Unity's Standard and URP's Lit and Unlit become PBR (colour, maps, metal, smoothness, emission, Cutout or Transparent), and the toon shaders VRChat avatars wear - lilToon, Poiyomi, MToon, UTS2 - become Toon with their shade colour and texture, their blend and cull modes, and the outline their outline shaders draw put on the objects that wear them. Unity keeps colours in gamma; they come in linear, as Blendity's are. A shader Blendity doesn't know keeps its main texture and colour, and the Console says which. Unity's own .mat file is never written over: an edit lasts the session (Duplicate as Asset makes a Blendity copy whose edits are saved). VRChat's PhysBones leave their settings - stiffness, bounce, gravity, radius - as spring bones on their root bones, ready for when the skin's bones come in (an import doesn't bind them yet, so they don't move); the PhysBone, the Avatar Descriptor and Udon behaviours stay as Engine Components for Unity.
> lilToon, Poiyomi, MToon and UTS2 documentation; VRChat Creators: PhysBones (creators.vrchat.com)
! cmd:window Materials | The Materials window: a package's Unity materials are listed there, converted
? You changed an imported Unity material's colour and reopened the project - the change is gone. Why? | Unity's .mat file is never written over, so the edit lasted only the session; Duplicate as Asset makes a Blendity copy that keeps its edits.
? Does an imported avatar's PhysBone hair move in Blendity yet? | Not yet - its settings are kept as spring bones on the root bones, but the import doesn't bind the skin's bones yet; the PhysBones stay for Unity.
# Back to Unity: Export Unity Package
When the work done here should go back into the Unity project for its finishing touches, File > Export Unity Package... (or export unitypackage <folder>) writes the package's folder as a .unitypackage. Every file goes back under its own GUID, Unity path and .meta, kept since it was imported, so importing it into the original project updates those very assets in place. Files you added get new GUIDs. In the package's prefabs and scenes, what you changed here - an object's name, whether it's active, its position, rotation and scale - is written into that object's own lines, and every other line stays exactly as Unity wrote it, so scripts, Udon and VRChat's components come back untouched. Your project's copies of Unity's files are never written over: the package carries the edits.
> Unity Manual: Exporting a package; Importing local asset packages (docs.unity3d.com)
! cmd:export unitypackage Assets/Imported/NoSuchPackage | Refused, writing nothing - give it the folder an unpacked package is in
? You moved a prop in an imported prefab. What does Unity see after importing the exported package? | The same prefab (same GUID) with the prop's new position - and its scripts and VRChat components as they were.
? You added a texture to the package's folder. Does it go back? | Yes, under a new GUID with a fresh .meta - Unity sets its import settings.
# Godot scenes: in and back
A Godot project's scenes open here as they are: File > Import Model... (or import <file>.tscn, or a drop on the window) brings a .tscn's nodes in under one object named for the file, as one Undo step. Godot 4's and Godot 3's scenes both read. Node3D becomes an object, MeshInstance3D its mesh - Godot's box, sphere, cylinder, capsule, plane, quad and torus at Godot's sizes - with its StandardMaterial3D (colour, maps, metal, roughness, emission, transparency, cull, unshaded); lights, Camera3D and CollisionShape3D come in as Blendity's. An instanced scene comes in with it, and an instanced .glb, .gltf, .obj or .fbx as the model. res:// paths are found from the project.godot above the file. Godot's axes are glTF's, so X mirrors both ways, as every import and Live Link do, and a light or camera (which looks down -Z in Godot) is its object turned around. An inherited scene's edits to its nodes are made on those nodes. Everything Blendity doesn't run - a script, a body, an AnimationPlayer - is kept as an Engine Component with its lines as Godot wrote them. File > Export Godot Scene (or export tscn [out]) writes the scene back with your moves and what you showed or hid written into those nodes' own lines and every other line untouched, to Exports/ - or wherever you name, your Godot project's own file included.
> Godot Docs: TSCN file format; Importing 3D scenes (docs.godotengine.org)
! cmd:export tscn | Refused, writing nothing - select an object imported from a Godot scene first
? You moved a crate in an imported Godot scene. What changes in the exported .tscn? | Only the crate node's transform line - its script and every other line stay as Godot wrote them.
? An imported Godot node has a GDScript. Does it run here? | No - it's kept as an Engine Component and goes back unchanged; Godot runs it.
# Steam Workshop: choosing Source content
When Steam finishes installing an item, open File > Import > Source Engine Assets. Choose its installed folder, a compiled model or map, or its VPK. Choose a model or map by its relative path and check the file or archive listed below it. Some maps live in an inner VPK, and the archive chain tells you which copy you chose. If an import names a missing resource, add a Workshop or game content folder or VPK and choose Import again. The item is searched before the extra roots, in the order you added them.
> Steamworks documentation: Steam Workshop item installation (partner.steamgames.com)
! cmd:import source | Open Source Engine Assets
? An item contains two models. How do you choose which one enters the scene? | Select its relative path in the list, then choose Import.
# Blender and Unreal into Blendity
A .blend file opens here through your own Blender: import <file>.blend (or a drop, or File > Import Model...) runs Blender in the background, which writes the scene out with its own glTF exporter - meshes, rigs and skins, shape keys, actions, materials - and Blendity brings it in as one Undo step, with each light's and camera's settings and every object's custom properties. blender path names which Blender, if it isn't found by itself. Blender's and Unreal's Live Link bridges both have Send to Blendity: it writes the scene (or the selection) as a snapshot into the folder Blendity's Live Link names, and Blendity imports it within a second. Unreal sends its level through its own FBX exporter, with each actor's lights, cameras and place, and a Blueprint actor keeps its class as an Engine Component for the way back. Live Link itself still only sends from Blendity: a snapshot is a file, imported like any other.
> Blender Manual: glTF 2.0 (docs.blender.org); Unreal Engine: Exporting levels to FBX (dev.epicgames.com)
! cmd:blender path | Which Blender reads .blend files - or how to name it
? You pressed Send to Blendity in Unreal. What comes across? | The level's meshes through Unreal's FBX exporter, each actor's place, its lights and cameras, and a Blueprint's class kept as an Engine Component.
? Does editing in Blendity change the .blend? | No - the .blend is read through Blender into Blendity's own objects; the file stays as it was.
# The round trip: in, refine, back
Blendity sits between the programs: bring an engine's or a DCC's work in, refine it here, and send it back with nothing of theirs lost. A Unity package's prefabs come in and go back with File > Export Unity Package - the same GUIDs, only the lines you changed, Udon and VRChat's components untouched. A Godot scene goes back with Export Godot Scene, byte for byte where you changed nothing. A .blend comes in through Blender and goes back as glTF: tick Keep Transforms in the export (or export glb all transforms <file>) so each object keeps its own pivot (each comes back as a top-level object; a sheared or mirrored one is baked). Unreal's levels come in with Send to Blendity; Live Link streams Blendity's objects into Unreal as new actors - it doesn't update the actors you sent yet.
> Unity Manual: Exporting a package; Godot Docs: TSCN file format; Blender Manual: glTF 2.0
! cmd:window Project | The Project window: an unpacked package's folder is under Assets/Imported, ready to export back
? You moved a chair in a .blend you brought in and exported glTF without Keep Transforms. What does Blender see? | The chair where you put it, but its vertices carry the move and its origin sits at the world's centre; Keep Transforms puts the move on the object and keeps its pivot.
? What does a Unity package carry back that an FBX export wouldn't? | The same GUIDs and prefabs with only your edits - scripts, Udon and VRChat's components as they were - so the project updates in place.
# Shared projects: join a host on your network
Open Window > Network. Use Host on LAN on one computer. On another, choose Refresh Nearby Sessions, select the host and Connect. Use Disconnect to leave.
Open File > Collaboration and create a shared project from a simple scene. Choose Host Session, set the seat limit, and copy a private join link. On the other computer, paste the link into Join Session. The invitation is valid for one guest.
> docs/guides/collaboration.md
! cmd:collaboration panel | Open File > Collaboration
? What happens if you lower the limit below the current number of participants? | Connected guests keep their seats. New joins wait until a seat opens.
# Live Link: the world and the look
Bake the lighting in Blendity with Unity Live Link connected. Check the receiving renderer's lightmap assignment and save the Unity scene to retain it. Keep Unity's own bake output separate.
With a bridge connected, the look follows you as you light. The world - Gradient colours, Sky, HDRI, a plain colour, its strength - and the distance fog, the render's exposure and view transform, and the render camera's Bloom, Vignette and Color Grading are all sent as you change them. Blender builds them as its world and compositor, Unity as its RenderSettings (and a URP Volume when the project uses URP), Godot as a WorldEnvironment, Unreal as a SkyLight, an Exponential Height Fog and a Post Process Volume. A camera's other filters travel as data the engines keep. Each engine's own lighting is kept: Blender's comes back when the link stops, Unity's with Blendity Look's Restore Scene Lighting. Nothing needs re-sending: change the fog in Window > Lighting and the engine's fog moves with it.
> docs/LIVELINK.md: world, render, filters; Unity Manual: Volumes (URP); Godot Docs: Environment and post-processing; Unreal: Post Process Volume
! cmd:window Lighting | Window > Lighting: the world and fog Live Link sends as you change them
? You turned the fog on in Blendity with Unity connected. What changes in Unity? | RenderSettings' fog: on, linear, from the same start to the same end distance, in the same colour.
? A camera has Bloom and a Posterize filter. What does Unreal show? | The Bloom, on its Post Process Volume; Posterize travels as data - Unreal has no such effect to draw.
# Live Link: textures as you paint them
A texture reaches the engines by its pixels, not its file: a painted surface, a procedural texture, a generated grid or an image file all go the same way, and every time they change. A painted surface goes each time you lift the pen; a procedural texture you're adjusting updates a few times a second as you drag; pixels that didn't change aren't sent again. Every map a material has goes along - Base, Normal, Metallic, Roughness, Emission - and each engine puts it where its own material takes it (Unreal shows the Base Map). Nothing to save or export first: paint in Blendity, see it in the engine.
> docs/LIVELINK.md: texture
! cmd:window Textures | The Textures window: what you paint here reaches the engines as you paint it
? You painted a surface with Unity connected but never saved the image. Does Unity see the paint? | Yes - Live Link sends the texture's pixels, not its file, each time you finish a stroke.
? A procedural brick texture is on a wall. What does Godot get? | The texture's pixels as a PNG, on the wall's StandardMaterial3D, updated whenever you change the bricks.
# Live Link: characters with their skin
A skinned character goes to the engines once, at rest, with its skin and its shape keys; after that only its bones' poses and its shape weights travel, however many vertices it has. Unity gets a SkinnedMeshRenderer on the bones, Godot a Skeleton3D and a Skin, Blender an armature following the bones; the shape keys are blend shapes there, and moving a viseme slider in Blendity moves the engine's. Unreal still gets the posed vertices. A character with another modifier on it (a Mirror, a Subdivision) streams its vertices as before - apply that modifier first to stream it lightly.
> docs/LIVELINK.md: mesh (a rig's), weights
! cmd:window Rigging | The Rigging window: bind a mesh to a rig and it goes to the engines with its skin
? A 30,000-vertex character walks in Blendity with Unity connected. What travels each frame? | Its bones' pose and, when they change, its shape weights - not its 30,000 vertices; Unity skins it on its own bones.
? You moved the Smile slider. What does Godot change? | The blend shape's value on its mesh - one weights message, not a new mesh.
# Live Link: clips
A clip on an object's Animation component goes to the engines baked - each animated object's place, turn and scale at every frame - and again whenever you key it in the Animation window (at most four times a second while you keep changing it). Unity keeps it as an AnimationClip asset in Assets/Blendity Live Link/Clips, Godot as an Animation on an AnimationPlayer under the object, Blender as an Action with a fake user. Live Link still poses the objects itself; the engine's clip is yours to put on an Animator, a state machine or a timeline. Only the transform tracks go; shape keys and other properties stay in Blendity's clip. Unreal doesn't take clips yet.
> docs/LIVELINK.md: clip
! cmd:window Animation | The Animation window: a key set here sends its clip to the engines again
? You moved a key in the Animation window while Godot is connected. What changes there? | The Animation in the root's AnimationPlayer "blendity" library is made again from the new baked frames.
? Does Unity play the clip by itself? | No - Live Link keeps posing the objects; the clip is an asset for an Animator or a Timeline.
# Volume Groups
Open Window > Volume Groups or search for Volume Groups in the command palette. Use Generate to preview rooms, Pick to select regions and Manage to group them. Choose a group in Browse and edit its settings in Inspector. Overlay shows regions independently of collision previews. Use Trace in Play to check events. Close returns to the object Inspector.
! cmd:volume_groups | Browse Volume Groups
# Keep a doorway open
Outside Play and Edit Mode, select one static mesh with no collider. In the Inspector, choose Add Component > Auto Colliders if setup is hidden. Choose Advanced Preview, then Architecture and Generate Preview. When the pending parts appear, set Preview to Collision only. Red outlines show solids and green outlines show trigger volumes. Look through the doorway from both sides. Open Route clearance, enter Start feet and End feet in world metres and choose Check Supported Segment. This checks only the pending shapes along that line. A fitted floor in the preview counts as an obstacle too. For a level floor try a line 0.03 m above it, then verify footing and headroom in Play. If a box spans the opening, adjust the part or cancel and preview with less padding. Check thin walls even when the samples look good. Show Preview controls pending shapes. Show Applied Colliders controls saved wires. Collision Enabled controls contacts.
Try Props on a crate and check for protruding edges. Try Stairs on two flights and inspect the landing from above. Keep Trigger off for solid steps. Apply Pending Parts commits the set in one Undo step. Save, reopen and choose Check Applied Geometry. If Jolt skips this object, refit or correct the Rigidbody and preset before Play. Test with a player in a Jolt build and again in your engine. Live Link delivery is unconfirmed and Blender keeps metadata only.
For a closed rectangular ramp or roof panel, generate an Architecture preview. If it shows a rotated box, inspect both ends. If you mark an opening, check that padding leaves it clear.
On one eligible mesh, Auto Fit Collision applies the fit immediately. To inspect a basic fit first, choose Preview Colliders. Review the red outlines, then choose Apply Compound. For an existing basic fit, choose Replace Compound.
For several meshes, choose Preview Selected Objects. Check the ready rows you want and choose Apply Checked Objects to save those fits. Choose Cancel Batch to discard the preview. For sample scenes and engine limits see docs/guides/auto-colliders.md.
# Live Link: levels of detail and colliders
A world's LOD Groups and Colliders reach the engines while you work. Unity gets an LOD Group (the object's renderer, then <name>_LOD1, _LOD2...) and Box, Sphere, Capsule or Mesh Colliders; Godot levels switched by visibility range and a StaticBody3D with the matching shape; Unreal the static mesh's own LODs and simple collision; Blender keeps both for export. The levels are decimated on a worker, and while you sculpt or edit they wait until the mesh has stood still for half a second. Change a collider's size and the engine's follows at once.
> docs/LIVELINK.md: collider, lod and lodmesh
! cmd:create Cube; component Collider; component LODGroup | A crate with collision and three levels: watch both appear in a connected engine
? You sculpt a rock that has an LOD Group while Unity is connected. When do its levels change there? | Half a second after you stop: the levels are made again from the mesh once it has stood still.
? Your collider is a Mesh collider and you sculpt the mesh. When does Godot's collision follow? | Half a second after you stop: its trimesh shape is made again from the mesh once the deforms stop.
# Live Link: an avatar set up for VRChat
With VRChat's SDK in your Unity project, Live Link sets your avatar up as you work: the VRC Avatar Descriptor on the avatar's root (the object above its armature and meshes - parent them under one) gets its view between the eyes, Lip Sync on the 15 vrc.v_* visemes, and Eye Look with the eyes and the blink; each spring chain becomes a VRC Phys Bone under "Blendity PhysBones". In a world project without one, the Live Link root gets a VRC Scene Descriptor, and every mesh with Contribute GI gets Unity's static flags. Without the SDK nothing of VRChat's is added. Make the eyes and visemes in the Avatar window first.
> docs/LIVELINK.md: avatar and springs
! cmd:window Avatar | The Avatar window: Eye Tracking and Create Visemes make what the Avatar Descriptor takes
? Where does Unity's VRC Avatar Descriptor put the view after Live Link sets it up? | Between the LeftEye and RightEye bones at rest (a little above the Head without eyes).
? Your spring chain's Damping is 0.2. What is its PhysBone's Spring? | 0.8 - what the damping leaves.
# Live Link: working while the engines follow
Live Link costs the editor a millisecond or two a frame with four engines connected, even with a 100,000-vertex mesh changing and a rig posing every frame: meshes, levels, textures and clips are built on its own workers. Jobs that run on workers (a skin bind, a bake, a render) don't stop it - what you change meanwhile still reaches the engines. Its window shows what went: messages, meshes, deforms, clips.
> docs/LIVELINK.md: What it costs the editor
! cmd:window Live Link | The Live Link window: what was sent, and how long building it took
? You bind a heavy mesh's skin and move a prop while it works. When does Unity see the prop move? | The next frame: the bind runs on a worker, Live Link's tick goes on.
? Where are a mesh's glTF bytes made? | On Live Link's mesh worker: the main thread only copies the mesh when its topology changes.
# VR View: the scene at life size
With a headset connected (SteamVR, the Oculus app with Quest Link, or Windows Mixed Reality), Edit > VR View puts you in the scene at 1:1: you stand on the ground (y = 0) below where the Scene view looks, facing the way it faces, and your head moves the view. vr scale 2 makes the world look half size; vr here moves you to wherever the Scene view looks now; vr stop ends it. Each eye is drawn at half the headset's size each way - vr start 0.35 draws smaller eyes if it's slow. Without a headset or runtime, VR View says why.
> docs/tasks/0360-vr-view.md: Your own check with the headset
! cmd:vr status | VR View's state, and why it's off when it is
? You want to judge whether a doorway is tall enough. What do you set? | Nothing - VR View is 1:1 by default: a 2 m doorway looks 2 m tall from your own eye height.
? VR View is choppy. What helps first? | vr start 0.35 - smaller eyes to draw; the runtime's reprojection fills in between frames.
# VR View: moving around and scale
In VR View your controllers move you: squeeze one grip and drag to move the world with your hand; squeeze both and pull them apart or together to scale the world (it snaps to life size at 1:1) or twist them to turn it. Hold the right trigger to throw an arc, let go to stand where it lands. The left stick walks where you look, the right stick snap-turns 30 degrees. The A button (or X) shows a tape measure between your hands, in the world's metres. The render camera's frame floats in front of it so you can see what a render will show.
> docs/tasks/0361-vr-navigation.md: Built
! cmd:vr status | VR View's state; with a headset, try the grips, the trigger and the sticks
? You pulled both hands together to half their distance. How big does the world look? | Half as big - the world at 1:2 (the readout says so); pull them apart again and it snaps back at 1:1.
? You want to know how wide a doorway is in VR. What do you do? | Press A (or X) and hold your controllers at its sides - the tape shows the distance in metres.
# VR View: sketching in the air
With `vr sketch on` your right controller draws in VR View: hold the trigger and move your hand - the harder you press, the wider the stroke, and the stroke turns with your hand like a flat brush. Press X to draw tubes instead of ribbons, flick the left stick sideways to pick one of 8 colours (they ring your left hand), and flick the right stick up or down to make the brush bigger or smaller. A undoes the last stroke. The strokes go into a Stroke object of their own, "VR Sketch", each colour a material of its own, so they render and export like any mesh.
> docs/tasks/0362-vr-sketch.md: Built
! cmd:vr sketch | Sketching on: with a headset, hold the right trigger and draw
? You want a thick stroke that tapers to a thin end. How do you draw it? | Start with the trigger pressed hard and ease off as you finish - the width follows the pressure, from 15% of the brush to all of it.
? You drew a stroke you don't want. What do you press? | A - it undoes the last stroke (only a stroke: a change made at the desk is left for the desk's Undo).
# VR View: painting with your hands
Turn Paint on for an object at the desk, then `vr paint on`: in VR View your right controller's ray paints it - hold the trigger and sweep, the harder you press the stronger the paint, and the brush's ring shows where it lands. Hold the right grip while painting to erase. Flick the right stick up or down to make the brush bigger or smaller, the left stick sideways for its opacity, and press A to undo the last stroke. It is the desk's brush - its colour, tip, symmetry and channels - so what you paint in VR is what you would paint with the mouse.
> docs/tasks/0363-vr-paint.md: Built
! cmd:vr paint | Painting in VR: needs Paint on for an object first (the message says so)
? You want to erase a smudge in VR. What do you hold? | The right grip while you paint: the stroke erases (the grip doesn't grab while painting; the left one still does).
? Why does `vr paint on` say to turn Paint on first? | VR paints the object in Paint mode, with the desk's brush and layer - choose the object and turn Paint on at the desk.
# Draw: selections, masks and blend modes
The Draw tab's layers work as Photoshop's. A layer's blend list has Photoshop's 27 modes - Multiply for shadows, Screen and Soft Light for light. Clip makes a layer show only where the layer under it is (colour inside your linework without going over). More > Select > Rectangle or Lasso picks an area: Alt+Backspace fills it with the pen's colour, Delete cuts it out of the active layer, Add Mask shows the layer only inside it, and Ctrl+D deselects.
> docs/tasks/0365-draw-blend-masks-selections.md: Built
! cmd:sketch layer blend soft-light | The active sketch layer in Soft Light
? You painted shadows on a layer above your colours and they spill outside the shapes. What fixes it? | Clip the shadow layer to the colour layer under it (Layers > Clip): it shows only where the colours are.
? How do you fill a rectangle with the pen's colour? | More > Select > Rectangle, drag it on the pad, then Alt+Backspace (or More > Select > Fill).
# Draw: Free Transform, Space and the pen's tilt
Ctrl+T puts the active layer's drawing - or what is in your selection - in a box: drag a corner to scale it (Shift for free), an edge to stretch it, Ctrl and a corner to distort it, Ctrl and an edge to skew it, just outside a corner to turn it, inside to move it; Enter keeps it, Esc puts it back. In the Adobe keymap H is the Hand tool and Space held with a drag pans the view, as in Photoshop. The Pencil widens as you tilt the pen, like a pencil on its side; any brush's Tilt sets how much.
> docs/tasks/0366-free-transform-space-tilt.md: Built
! cmd:sketch transform scale 1.5 | The active sketch layer's drawing scaled by 1.5 about its middle
? You transformed a sketch and don't like it. How do you get it back before committing? | Press Esc: the drawing goes back where it was (Enter would have kept it).
? How do you make a box into a slanted shape, one corner at a time? | Hold Ctrl and drag a corner of the Free Transform box: that corner alone moves (distort).
# Draw: shapes, the Pen and SVG
More > Shapes has Illustrator's tools. Drag a Rectangle, an Ellipse, a Polygon or a Star on the pad (Shift makes it even, Alt draws it from the middle). With the Pen, click for a corner, drag for a curve and click the first anchor to close the shape; Enter or Esc ends an open path. What they make takes the pen's color and width for its line and the fill color inside; Stroke: None leaves the fill alone. Free Transform moves a path with its anchors. `sketch svg export` writes the drawing as SVG, each layer a group, cut to an artboard if you name one; `sketch svg import` brings an SVG in, Blendity's as its layers and another program's on a layer of its own.
> docs/tasks/0367-vector-shapes-pen-svg.md: Built
! cmd:sketch on; sketch fillcolor ff8800; sketch shape star 5 200 150 400 350 | A filled star on the active sketch layer
! cmd:sketch on; sketch pen 150 300 250 200; sketch pen 450 300; sketch pen end | A Pen path: a smooth anchor pulled up, then a corner
? You drew a closed Pen path but it has no fill. What sets one? | The fill color: More > Shapes > Fill: Pen Color (or `sketch fillcolor <hex>`) before you draw, or Restyle Selection afterwards.
? An SVG from another program comes in where, and how big? | On a new layer named after the file, its height fitted to most of the view; Blendity's own SVG comes back as its layers, where they were.
# Sequencer: footage, keys, Add Edit and export presets
The Sequencer edits like Premiere. Drop a video onto a lane and it plays there as footage, the frame under the playhead shown over the Game view and in Render Animation. Give a card keys - opacity, x, y, scale and rotation - and it fades and moves over the render: `seq key <bar> opacity 0 0` then `seq key <bar> opacity 24 1` fades it in over a second at 24 frames. Alt+B (Add Edit) cuts every bar under the playhead in two; Shift+Delete (Ripple Delete) removes a bar and moves the later ones left to close the gap. The Render window's preset picks what the frames become: H.264 to share, ProRes 422 to finish in After Effects or Premiere, or VRChat's MP4 (at most 1080 lines, streamable) for a world's video player.
> docs/tasks/0368-footage-keys-blade-presets.md: Built
! cmd:window Sequencer | Open the Sequencer: drop a video onto a lane, then Alt+B cuts it at the playhead
! cmd:renderanim preset vrchat | Render Animation makes VRChat's MP4 (at most 1080 lines, its index first)
? You want a picture to fade in over its first second at 24 frames a second. What keys? | Two opacity keys on its bar: 0 at frame 0 and 1 at frame 24 (`seq key <bar> opacity 0 0`, `seq key <bar> opacity 24 1`).
? What does Ripple Delete do that Delete doesn't? | It closes the gap: the later bars on the track move left by the deleted bar's length.
# Textures for VRChat: presets, ID masks and Bake All Maps
A surface's Bake All Maps (the Textures window, beside Load Mesh Maps) bakes the object's mesh maps - normal, position, curvature, occlusion, thickness and the material IDs - and loads them into the surface in one step. A layer's menu then has Material ID Mask: the layer only on one material slot's faces, as Substance's ID mask. Export Textures... has the packings VRChat's shaders read: Poiyomi (its Packed Maps - metallic in red, smoothness in green), lilToon (metallic and smoothness each a grey map) and URP Lit, every file named for the slot it goes in.
> docs/tasks/0369-texture-presets-id-bake-all.md: Built
! cmd:window Textures | Open the Textures window: Bake All Maps sits beside Load Mesh Maps on a surface
? Your avatar uses Poiyomi. Which preset, and where does the smoothness go? | `poiyomi`: the Packed Maps file holds metallic in red and smoothness in green (the reflection and specular masks white).
? How do you put rust on the armor's material only, not the cloth's? | Give the rust layer a Material ID Mask on the armor's slot (its layer menu), from the ID map Bake All Maps writes.
# Unity scenes: opened as Unity shows them
Open a world's .unity (File > Open, or drop it on the window) and it becomes the scene: its objects at the top, its ambient and fog, the package's materials on its models. A scene puts its .mat files on a model's parts as overrides, and names each part by the number Unity gave it on import - Blendity knows a model's meshes and its root, and asks Unity for the rest: when the import says overrides wait for Unity's numbers, its Fix (or `unity modelids`) runs your installed Unity in the background, once, and the next import puts every material where Unity does. Filamented's four setups come in as PBR. Baked lightmaps stay Unity's, so a world lit by them looks dark until you bake it here.
> docs/tasks/0372-unity-scenes-as-unity.md: Built
! cmd:unity modelids | Number the last import's models' parts with Unity (said when there are none, or no Unity)
? A world's models came in grey and the import says overrides wait for Unity's numbers. What do you do? | Click Number Parts with Unity (or `unity modelids`), then import the scene again: its materials land where Unity puts them.
? You opened a Unity scene and it looks almost black. Why? | It's lit by Unity's baked lightmaps, which stay Unity's: its ambient is often black and its lights Baked. Bake it in the Lighting window, or turn Environment to Gradient to look around.
# VRChat avatars: one root for the rig and its meshes
VRChat's avatar is what its descriptor's object holds, so Live Link sets an avatar up on the object above both the armature and the meshes skinned to it - put them under one, as a character's file has them; until then the log says so and nothing is set up (a descriptor on the armature alone would upload with no body). In Unity the bridge adds what VRChat's SDK asks for - an Animator on that root, a pipeline manager beside each descriptor - and the link's own components are ones VRChat's builds drop. The Profiler's Budget counts the bones the skinned meshes name - each skin's armature with everything under it, once - which is how VRChat's Performance Rank counts them.
> docs/tasks/0373-real-vrchat-sdk.md: Built
! cmd:window Avatar | The Avatar window: the setup VRChat's SDK in Unity takes from your character
? Live Link says your rig's meshes aren't under one object with it. What do you do? | Make an empty object and put the armature and its meshes under it: that object becomes the avatar's root in Unity.
? Your rig has 60 bones but the Budget counts 61. Why? | The armature itself is one of the skeleton's transforms in Unity, and VRChat counts it as a bone too.
# VRC Light Volumes: VRChat's baked light, in a box
A Light Volume (Component > Rendering > Light Volume) is a box of baked lighting VRChat worlds light their avatars and moving things with, on PC and Quest alike: scale its object to the room, and the box is the room. With VRC Light Volumes in your Unity project, Live Link makes the package's own Light Volume there - and its Manager, when the scene has none - and a light with Light Volume on gets a Point Light Volume beside it. The Profiler's Budget shows how many you have against what VRChat lights at once: 32 volumes, 128 lights. Unity's scenes come back with theirs. Bake in Blendity turns Unity's bake off for that volume, so the lighting Blendity bakes for it is kept.
> docs/tasks/0374-vrc-light-volumes.md: Built
! cmd:create Cube; component LightVolume | A Light Volume on a cube: scale the cube to the room it lights
? Your room is 10 m long, 2.5 m high and the volume uses 3 voxels a metre. What grid does it bake? | 30 x 8 x the depth's: each side's metres times 3, rounded (7.5 becomes 8, as the package rounds half to even).
? You switched Light Volume on for the sun. Why does nothing appear in Unity? | Directional lights have none: only point, spot and area lights get a Point Light Volume.
# VRC Light Volumes: baked in Blendity
Tick Bake in Blendity on a Light Volume and Generate Lighting bakes it here - the same path tracer as your lightmaps and probes, every voxel of its grid. Select it and its dots take the light it baked. Live Link sends the bake to Unity, where it is checked (the grid, a checksum, every value a number), the textures it replaces are copied into a Backup folder, and the package saves it as its own; the volume's Bake goes off there so Unity's bake leaves it. Save your Unity scene first - the package writes the bake beside it. Opening a Unity scene brings Unity's bakes back the same way.
> docs/tasks/0375-light-volumes-baked-in-blendity.md: Built
! cmd:window Lighting | The Lighting window: Generate Lighting bakes the volumes with Bake in Blendity on, after the lightmaps and probes
? Unity says the bake was refused: baked at 6 x 3 x 6 voxels, the volume has 12 x 6 x 12. Why? | The volume's size or Voxels Per Unit changed in Unity: bake it again in Blendity (or match them) and Live Link sends the new one.
? Where is Unity's own bake after Blendity's lands? | In a Backup folder beside the volume's textures - copied before they were replaced, never deleted.
# VRC Light Volumes: seen in Blendity's views
A baked Light Volume lights the things that move the way VRChat does: an object with no lightmap, standing inside the box, takes its ambient light from the volume - the voxels around it blended smoothly, L0 plus L1 along the surface's normal, so a wall's colour reaches the side of a character that faces it - in the Scene and Game views, on the card and on the CPU alike, and in renders. Where the box ends the light fades out over its Smooth Blending and the probe volume takes the rest; inside two boxes the smaller one wins. Lightmapped objects keep their lightmaps. The Lighting window's Light Volumes in Views turns it off, to see the probes' light instead.
> docs/tasks/0419-light-volumes-in-the-views.md: Built
! cmd:set Lighting.LightVolumesInViews true | Light Volumes in Views on (the default): a dynamic object in a baked volume takes the volume's light
? A character walks into a baked volume and its colour changes. Is that a bug? | No: the volume's light replaces the probe volume's on it, as VRChat's does; off the box it uses the probes again, and at the box's edge the two blend over the Smooth Blending.
? Your Light Volume is baked but a prop inside it doesn't change when you turn the setting off. Why? | The prop has a lightmap (Contribute GI, Receive GI = Lightmaps): only objects without one sample the volume.
# Light probes: nine numbers a colour, and tetrahedra
A light probe remembers the light arriving at one point from every direction, so a moving object can be lit by the room it stands in. Blendity's probes kept it as six numbers - one per axis - which is exact straight along the axes and blurry between them: a lamp at 45 degrees lit a surface facing it at only 58 % of what it should. Since round 442 they keep nine numbers per colour (spherical harmonics up to band 2, as Unity's probes), which follow the light's direction far more closely - a sun-lit probe's error fell from 0.13 to 0.02. Unity places probes by hand in Light Probe Groups and blends between them over tetrahedra (four probes around each point); Blendity now reads Unity's probes the same way, fitted from 26 directions Unity's own shading reports.
? A probe-lit statue faces a lamp at an angle and looks dimmer than the lightmapped wall beside it. What did round 442 change about that? | The probes now keep nine numbers per colour instead of six axis values, so light from between the axes isn't blurred away - the statue gets nearly the full light the wall does.
? Why does Unity blend between light probes over tetrahedra rather than a grid? | Its probes are placed by hand wherever the designer wants, not on a grid. Four probes around a point - a tetrahedron - always surround it, and their weights blend smoothly from one to the next.
> docs/tasks/0418-l2-sh-probes.md: Built
! cmd:bake | Bake the probes, then move a sphere around a lamp: its light follows the lamp's direction
# Unity avatars and worlds: as Unity shows them
A booth avatar or a world package comes in the way Unity puts it together. The model's Materials tab sends its own materials to the package's .mat files (lilToon, Filamented), so every part wears its textures. Its skeleton and skin come with it, and so do its blend shapes as the prefab sets them. A PSD's picture is read. The Budget counts what VRChat's SDK counts: hidden outfits and switched-off renderers, each PhysBone on a shared root, and every texture a material names, sized by Unity's own import settings. Type budget list to see each object's share, the heaviest first.
> docs/tasks/0376-unity-packages-against-unity.md: Built
! cmd:budget list | Each object's triangles, kind, material slots, bones and spring chains, the heaviest first - a hidden one marked, as VRChat counts it too
? An imported avatar's Budget says 61 MB of textures, but Blendity only draws a few of them. Why? | VRChat counts every texture the materials name (lilToon's masks, matcaps, second layers), at the size and format Unity imports them: Blendity counts them the same way, from each texture's .meta.
? Import says some overrides "name model parts Unity's own numbers don't have". Is something missing? | No: the model changed after the prefab was made, and Unity keeps those overrides unused too. They are kept so the prefab goes back unchanged.
# Unity's baked lightmaps
A Unity world lit by Baked lights looks dark until its lightmaps show: Unity keeps them in its own binary LightingData, which only Unity reads. Open the scene and Blendity offers Use Unity's Lightmaps (the Lighting window has it too): your installed Unity opens the scene in a scratch project in the background and reports each object's lightmap and the UVs it uses there, the lightmaps' pixels, the lights' bake modes and the baked light probes. Blendity matches every triangle to Unity's and shows the lightmaps as the scene's baked lighting, directional ones shaded by each surface as Unity's shader does; moving an object drops only its own. Generate Lighting replaces them with Blendity's own bake; Unity's files go back to Unity unchanged.
> docs/tasks/0377-unity-lightmaps.md: Built
! cmd:window Lighting | The Lighting window: Use Unity's Lightmaps for a scene opened from Unity, and Generate Lighting for Blendity's own bake
? Why does Blendity need Unity to show Unity's lightmaps? | Unity stores which object takes which part of which lightmap in LightingData.asset, a binary only Unity reads - so Unity is asked, once, and the answer is kept beside the scene.
? An object you moved went back to plain lighting. Is the bake broken? | No: its lightmap was baked where it was. The rest keep theirs; bake again in Unity (then Use Unity's Lightmaps) or Generate Lighting in Blendity.
# Unity's ACES curve and its reflections
A scene whose post-processing tonemaps with ACES now looks through ACES (full fit, Unity's): the curve of Hill's fit of the ACES RRT and ODT, the one Unity applies, with no exposure scale - the greys and the lamps' highlights land where Unity's do, a saturated colour a touch more saturated. A scene opened from Unity weighs its reflection probes as Unity's BRDF does: the Fresnel rises from the surface's F0 to its grazing term (smoothness plus reflectivity), so a rough concrete wall catches more of a probe at a grazing angle than Blendity's own look gives it, as Unity's walls do. Glass, candle-flicker and mirror shaders come in as glass, an emissive flame and a mirror.
> docs/tasks/0382-unity-residuals.md: Built
! cmd:set Render.ViewTransform ACES (full | The view transform set to Unity's ACES (the entry whose name begins ACES (full): compare the Game view with ACES (built-in), Blendity's own curve
? Two ACES entries - which is Unity's? | ACES (full fit, Unity's): the curve of the fit of the full RRT + ODT with no exposure scale. ACES (built-in) is Blendity's lighter approximation (scaled 0.6 x); an imported post-processing profile picks the first.
? A rough wall in a Unity world catches more of the reflection probe at a grazing angle than it did. Why? | A scene from Unity weighs its reflections as Unity's BRDF does: the Fresnel rises to the grazing term - smoothness plus reflectivity, 0.24 for rough concrete - where Blendity's own approximation gives a rough surface nearly nothing at grazing.
# Retargeting a clip to another rig
A clip is made on one rig's bones; another character has other bones with other names. Retarget (the Animation window's button, or anim retarget <object>) remakes the clip for the rig you pick by what each body part does: the humanoid map finds hips, spine, chest, neck, head, shoulders, arms, hands, legs, feet and toes on any naming scheme, and at every frame each part turns from its rest as the source's did, in the rig's own space. The hips' moves are scaled to the new rig's height; an A-posed rig's arm drop is reconciled with a T-posed one's as Unity reads them: a clip made on a T-posed rig means arms horizontal at its rest frame, so an A-posed avatar's arms rise to horizontal there. The new clip is saved beside the source's, named for the rig, and opened on it.
> docs/tasks/0385-humanoid-retarget.md: Built
! cmd:window Animation | The Animation window: with a clip open on a rig, Retarget lists the scene's other humanoid rigs
? The source rig is a T pose and the avatar stands in an A pose. What happens to the arms? | The humanoid map measures each rig's arm drop at rest; the difference is taken out of the upper arms' turn, so the clip's rest frame (arms horizontal on the T rig) puts the avatar's arms horizontal too, and a raised arm raises by the same angle - as Unity's Humanoid retargeting reads the two poses.
? The avatar is twice the dancer's size. Does it float or sink? | No: the hips' moves from their rest are scaled by the two rigs' hip heights (a bob of 10 cm on a 1 m rig is 20 cm on a 2 m one); the turns need no scaling.
? What doesn't come across? | Fingers, the face's blend shapes and anything outside the 21 parts keep the avatar's own keys; feet are not planted (no IK); a rig whose bones roll about their length differently carries the roll with the turn (Unity's muscle space would not).
# Unity's .anim clips, in and out
A Unity animation clip is a .anim file of YAML; Blendity's own clips are .anim files of their own text. Blendity reads both: a Unity clip's positions, rotations (Euler or quaternion), scales, blend shapes (Unity's 0-100 as Blendity's 0-1) and Active come in with their tangents, at Unity's sample rate. Import one (import <file.anim>, the Import dialog, or a drop) and it opens in the Animation window on the selected object. The Unity file is never written over: your edits save to a Blendity copy beside it, and export anim writes a new Unity file from the open clip. Export Unity Package converts Blendity's own clips on the way out.
> docs/tasks/0384-unity-anim.md: Built
! cmd:create Cube; anim new; anim key . Position 1 0 0; anim key . Position 1 30 1; export anim Exports/lesson.anim | The open clip written as Exports/lesson.anim - Unity's YAML: a position curve of two keys, the x and z of the Cube filled in
? A clip's blend shape key reads 100 in Unity and 1 in Blendity. Is one of them wrong? | No: Unity's blend shape curves run 0-100, Blendity's tracks 0-1; the file is converted both ways.
? You edited a clip that came from a Unity project and saved. Where did the edit go? | To a Blendity copy beside it, "<name> (Blendity).anim": the Unity file is never written over, since a Unity clip can hold what Blendity doesn't carry. export anim writes a Unity file when you want one.
? What of a Unity clip doesn't come across? | Material and script float curves (Blendity's material fields have other names), object reference curves, animation events and Humanoid muscle curves - each is reported on import.
# Blend shapes as Unity shows them, and the Animation window's rows
The MeshRenderer's BlendShapes foldout lists a mesh's shape keys the way Unity's Skinned Mesh Renderer does: a row a shape with a slider and a number in 0-100, a filter box once there are eight or more, the name blue when the open clip animates the shape and red when it has a key at the playhead. Edit on a row opens that shape for Edit Mode and Sculpt: your moves shape the key, the basis stays, and the edit folds into the key when you press Edit again, leave the mode or save. The Animation window lays its rows out as Unity's: a Summary row of every key, an object row per animated object, its property rows under it, a key button on every row and a value field on each track that keys what you type.
> docs/tasks/0383-blendshapes-menu.md: Built
! cmd:create Sphere; shape add Smile 0.2; shape add Blink 0.1; shape set Smile 0.4 | A sphere with two shape keys: find the BlendShapes foldout under its MeshRenderer - Smile at 40
? A shape key's number reads 40 here and 0.4 in a clip. Which is right? | Both: the foldout shows 0-100 as Unity does, the clip and the files keep 0-1 (Blender's and glTF's). Typing 40 sets 0.4.
? You pressed Edit on a shape, moved a vertex in Edit Mode and the basis didn't change. Where did the move go? | Into the shape's delta, when the edit folded (Edit again, leaving Edit Mode or saving): Edit this shape is Blender's active shape key.
? What does the Summary row's key button do? | A key of every track at the playhead with its current value (Unity's Add Keyframe); an object row's keys that object's tracks, a track's row only its own.
# Comparing a Unity project with Blendity, station by station
tools/unity_compare.py renders the same stations - camera positions in a JSON - in Unity (batch mode, through the scene's Main Camera with its post-processing) and in Blendity (the imported scene with Unity's lightmaps, the CPU rasterizer) and scores each pair: the mean absolute error per channel, SSIM and a luminance grid's correlation, with a side by side and a difference map, against the target of MAE 4 / 255, SSIM 0.90 and correlation 0.95. The console's `render wait` holds a script till the render is done, so a `saverender` after it saves the whole picture. tools/unity_attribute_table.py lists every component class a project uses and what Blendity does with it.
> docs/hci/compare-unity-vrchat-2026-11.md: Results
! cmd:render wait | A render a headless script waits for (in the editor the render runs as F12 does); saverender <path> after it saves the whole picture
? A station's MAE is 2.4 but its grid correlation 0.75 - is the picture wrong? | Not necessarily: a nearly uniform picture (a dark tunnel) has little luminance to correlate; the MAE and SSIM say the two pictures are close. Look at the side by side.
? Why does the tool refuse a VCC project? | It never touches the user's own project; put an empty BLENDITY_COPY file into a copy and point it there.
# Unity's components as data: the world's descriptor, scripts, audio
Every component Blendity keeps for Unity - an audio source, a canvas, a particle system, an Udon behaviour, a VRChat mirror - now shows its own fields in the Inspector under Unity's names: numbers, text, vectors and colours you can edit (the edit rewrites that line of the kept document, so Export Unity Package writes it back as Unity wrote it), references and lists you can read. VRChat's SDK classes are named by the id Unity gives a class in a DLL. The world's Scene Descriptor (spawns, their order, the reference camera, the respawn height, gravity, capacity) and its Pipeline Manager (blueprint id, content type) are Blendity components, written back and sent over Live Link.
> docs/decisions/0101-unity-components-as-data.md: Decision
! cmd:create Empty; component VRCSceneDescriptor | A Scene Descriptor on an empty object: set its Respawn Height Y and Capacity in the Inspector; Live Link puts VRChat's on the object
? A kept Unity script showed MonoBehaviour and a guid, nothing more. What does it show now? | Its class's name when it is one of VRChat's SDK (the id is Unity's hash of the class's full name), and its own fields, editable.
? You changed an Audio Source's Volume in Blendity. What reaches the Unity project? | Export Unity Package writes the document back with that one line changed; every other line stays as Unity wrote it.
# lilToon and the avatar's VRChat components
A VRChat avatar from Unity shades as lilToon shades it: a Toon material carries a lilToon group with lilToon's own fields - the Light Min / Max Limits, the 1st and 2nd shadow with their Border, Blur, Strength and Color, the Shadow Border Color along the terminator, the Rim by its Fresnel Power and Border, the Backlight, a MatCap, the Emission, the HSVG tone correction - and the CPU views, F12 and the path tracers shade by lilToon's formulas (checked against lilToon's own renders to a fraction of a step). The avatar's VRChat components come in as Blendity's: the Avatar Descriptor, each PhysBone with every field, PhysBone Colliders, Contacts, VRC Constraints and the Animator, with Unity's names in the Inspector; Export Unity Package writes the changed fields back into the prefab, Live Link sets them on the real SDK's components, and the parent constraints pose the avatar as Unity does.
> docs/decisions/0100-liltoon-avatar.md: Decision
! cmd:create Sphere; newmat Toon; assignmat Assets/Materials/Toon.mat | A Toon material on a sphere: in the Inspector's lilToon group, turn lilToon on and set the 1st Shadow's Border and Blur
? The avatar's shadow has two tones and a warm line between light and shadow, as in Unity. Where do they come from? | The lilToon group: the 1st and 2nd shadow's borders and blurs, and the Shadow Border Color over its range - lilToon's own model, not Blendity's toon bands.
? Why does the GPU view's shading differ a little from F12's on a lilToon avatar? | The GPU views draw lilToon through derived toon fields (the 1st shadow as the threshold and softness); the CPU views, F12 and the path tracers use lilToon's formulas.
? A PhysBone's Pull was changed in the Inspector. How does it reach the Unity project? | Export Unity Package writes the changed field into the PhysBone's own document in the prefab (nothing else changes); Live Link sets it on the SDK's component as you edit.
# A Unity scene's look: fog, skybox, post-processing, reflection probes
A Unity world opened in Blendity now looks as its Game view does. Its fog comes in as Unity's mode - Linear, Exponential or Exponential Squared - by the view depth, as Unity fogs; its skybox material sets the world (a procedural sky, a panorama, a plain colour); its Main Camera keeps its clear flags, background, HDR and physical lens; its post-processing profile's tonemapper, exposure, grading, bloom and vignette go on the camera, and the Scene view looks through them; its lights keep their shadow type, strength and indirect multiplier; and its Reflection Probes are Blendity's: metal and glass inside a probe's box reflect the room Unity baked (Use Unity's Lightmaps brings the cubemaps along) or the room Blendity bakes (Generate Lighting renders each probe's six faces last). Export Unity Package writes the world, the cameras, the lights and the probes back into the .unity.
> docs/decisions/0099-unity-scene-look.md: Decision
! cmd:window Lighting | The Lighting window's World: Fog Mode and Density as Unity's; Generate Lighting bakes the Reflection Probes last
! cmd:create Cube; component ReflectionProbe | A Reflection Probe on the selection: its box (cyan) is what reflects it; Generate Lighting fills it
? Unity's fog looks thinner at the picture's corners than Blendity's did. Why? | Unity fogs by the view depth - the distance along the camera's forward - not the straight-line distance; a corner lies farther from the eye than its depth. Blendity now does the same.
? A world's metal reflects a blue sky, though the world is a tunnel. What is missing? | The reflection probes' bakes: Use Unity's Lightmaps reads them from Unity, or Generate Lighting bakes them. Until then, the box reflects the world's sky.
? The Scene view is brighter and glows since the import. Is something wrong? | No: the scene's post-processing (its exposure, ACES and bloom) came in on the Main Camera, and the Scene view looks through it, as the Game view does. Take the effects off the camera to see the plain picture.
# Imported animations: a model's clips
A model file often carries its animations: a Mixamo character with its walk, a Blender export with its actions, a glTF with animations. Blendity does what Unity's importer does: each becomes a clip asset in Assets/Animations/<model>/, the first one playing on the model's root through an Animation component, open in the Animation window and listed in the Sequencer. An FBX's clips are read at the file's frame rate, every bone's turn and move a frame at a time; a glTF's at the rate its keys fit (Blender's 24, 25, 30...), the turns baked a frame at a time (a quaternion curve isn't a few Euler keys) and the moves at the file's own keys. Shape-key animation comes along as BlendShape tracks. The clips are files: edit them, bake springs onto them, or play another on the character.
! cmd:window Animation | Open the Animation window: an imported model's clips play on its root
? A Mixamo FBX has one animation. Where is it after the import? | In Assets/Animations/<model>/<clip>.anim, playing on the model's root; the Animation window shows it.
? Why is a turn keyed on every frame when the file had only two keys? | The file's turn is a quaternion arc; Blendity's curves are Euler angles, which can't follow a long arc with two keys, so each frame is keyed from the arc.
# Motion capture: BVH
A .bvh file is motion capture in Biovision's text format: a hierarchy of joints with their offsets and channels, then a row of values a frame. Drop one onto the window and it comes in as a skeleton (a bone per joint, at the file's offsets, in metres: a capture in centimetres is scaled) with its motion as a clip in Assets/Animations/<file>/, playing on the skeleton's root at the file's frame rate. The rotation channels are composed in the order the file lists them, as the format means, and keyed as Euler angles that never wrap. The skeleton has no mesh: skin one to it (Rigging > Bind), bake its clip onto another character's rig with the same bone names, or copy keys across in the Animation window. Retargeting onto a rig with other names isn't automatic.
! cmd:window Animation | Open the Animation window: a capture's clip plays on its skeleton
? A CMU capture comes in 1.7 m tall although the file's numbers are around 170. Why? | A skeleton taller than 10 units is taken to be in centimetres and scaled to metres.
? The file lists Zrotation Xrotation Yrotation. In what order are they applied? | In that order, as the format means: each about its own axis, one after another.
# Collada: .dae scenes
Collada is the XML scene format Blender, Maya, SketchUp and Mixamo export: geometry with materials and textures, skins with their joints, a node hierarchy, and animations. Blendity reads it with its own XML reader: drop a .dae onto the window. The file says its up axis (Z up from Blender, Y up from most others) and its unit (centimetres from many tools), and everything is brought into Blendity's Y-up metres, so a Z-up model in centimetres stands the right way up at the right size. Materials come from their effects (the diffuse colour or texture, emission, shininess as roughness, transparency); skins bring their joints as bones with their bind matrices; the animations (matrix channels, or translate / rotate / scale channels by name) become one clip in Assets/Animations/<model>/, playing on the root.
! cmd:window Project | Open the Project window: drop a .dae onto the Scene view
? A SketchUp export is Y up in inches. What happens to it? | The file's unit (0.0254 m) and up axis are read from its asset block: it comes in at the right size, the right way up.
? Blender's exporter writes a 4x4 matrix per joint per frame. How does that become a clip? | Each node's matrix at each key is turned into position, rotation and scale keys, the rotation as Euler angles nearest the key before.
# Physics for animation: a jump from start to finish
Blendity's physics for animation follows Cascadeur's order. Weigh the body (from its skin), mark where it touches the ground (Contacts), then let physics correct what you keyed: Flight fixes the air alone, AutoPhysics the whole clip. Secondary motion (spring bones on hair, ears, tails and cloth) and an active ragdoll (hits and falls) come on top, and AutoPosing helps make the keys in the first place. Each correction is shown as a ghost with its frames coloured - green fine, blue changed, red impossible - and nothing is written until you press Apply, as one undo step. The Try-it below makes a person jump in straight lines, the way a first blocking pass often looks: find the contacts, show the flight, and see the straight lines become a parabola.
! cmd:rig humanoid; anim new Jump; anim key . Position 1 0 0; anim key . Position 1 5 0; anim key . Position 1 15 1; anim key . Position 1 25 0; anim key . Position 1 40 0; window Animation; body contacts find; body flight show | A person jumping in straight lines: its contacts found and its flight corrected (the ghost; Apply writes it)
? Why are the contacts found before the flight is corrected? | The contacts say when the body is in the air: only between them does gravity alone decide where the center of mass goes.
? What does AutoPhysics change that Flight doesn't? | The frames on the ground too: a take-off too sudden for the legs or a landing that stops too fast, using the forces the contacts can give.
# Contacts and flight
Contacts are the frames a foot or hand rests on something (Cascadeur's fulcrum points): Contacts finds them where an IK limb's tip is low and still, shows them as bars under the ruler, and keeps any you add by hand (console: body contacts add <bone> <from> <to>). Between contacts the body is in the air, and in the air physics is simple: the center of mass follows a parabola under gravity, and the spin keeps its angular momentum (tucking in turns faster, opening out slower). Flight shows the clip corrected that way as a ghost and colours the frames: green already fine, blue changed, red impossible (a jump the timing can't carry: change the poses or the timing). Apply writes it into the clip as keys on the hips (and the feet's and hands' targets), one undo step.
? A jump keyed as straight lines up and down: what does Flight change? | The rise and fall become a parabola: the body slows to the top and speeds up falling, and the top is as high as the jump's time in the air allows.
? Why does a diver turn faster when tucked? | The angular momentum stays the same in the air; tucking makes the body's inertia smaller, so it turns faster.
# AutoPhysics: the whole clip
Flight fixes only the air. AutoPhysics (Cascadeur's name for it) fixes the whole clip, the take-offs and landings too: it looks for the motion nearest yours that a body could really make, where the only things pushing the body are gravity and the contacts, and each contact can only push (never pull) and only as hard sideways as friction allows (0.8 of the push). It works on the body as a whole - its center of mass and its spin - and puts the result back through the hips, with the feet and hands held where their contacts are. A take-off too sudden for the legs, a landing that stops too fast or a lean nothing could hold come back changed (blue); frames that were already possible stay green. It needs contacts first, solves in the background (a moment for a few seconds of animation) and shows a ghost; Apply writes it as keys, one undo step. Console: body physics show|apply|off.
? A character keyed leaning far forward with both feet planted and not moving: what does AutoPhysics do? | It moves the center of mass back over the feet or lets the body start to fall: standing still needs the center above what holds it up, and the feet can't pull.
? Why does AutoPhysics move the body at all on a frame where the feet are planted? | Planted feet can only push, and only within friction: if the keyed motion needs a force they can't give (a pull, or more sideways than friction allows), the motion must change there too.
! cmd:window Animation | Open the Animation window (Contacts, then AutoPhysics, with a character selected)
# AutoPosing: pose the whole body by one end
Posing a character bone by bone is slow: drag the hand and the arm, the spine and the hips should all follow. With AutoPosing on (the Animation window's button), dragging a bone with the move gizmo poses the whole body: a full-body inverse kinematics turns every joint of the spine and limbs a little (each within its limit, and pulled towards the pose it started in so it stays natural) and may move the hips, while the feet stay where they are (the contacts at the playhead, the bones you lock, or else the feet) and the center of mass stays over them so the pose is balanced. On release the moved bones are keyed at the playhead. Console: autopose on|off, autopose drag <bone> <x> <y> <z>, autopose lock <bone>.
? You drag the head forward with AutoPosing: why do the hips move back? | The center of mass must stay over the feet: the hips go back to balance the head going forward.
? Why does a hand dragged far out of reach stop with the arm straight? | Each joint is turned only as far as it may; the arm points at the target and the rest stays balanced.
# Puppet Posing: a learned prior under the IK
With the AI download, AutoPosing asks a small network first: given where the hands, the feet and the head should be, how would a person stand? It was trained on the CMU motion capture, a few goals hidden at a time, and answers in a third of a millisecond. AutoPose's IK then starts from that answer and makes every goal exact, so you get the natural bend of a real body and the precision of IK. Drag the controls - rings round the wrists, boxes under the feet, a ring above the head and one round the hips (left blue, right red, the middle yellow); they show with just the character's mesh selected, and the Armature's Puppet Control Size sizes them. A click selects one (its bone: trails, contacts and Lock follow it, with no gizmo over the control), a double-click pins it. When the rig's analysis picks a wrong bone - a hand on the forearm, a thigh on the hips - the Armature's Puppet Controls fold sets each part's bone (drop it from the Hierarchy); Extra Controls give a tail or a sword a ring of its own, and a line under them says when the left hand looks like the right; while AutoPosing a click on a bone doesn't select it (no gizmo gets in the way) - Ctrl+click does. The Puppet menu adds Reach, motion trails, onion skin, the Zoetrope, Motion Check, the Smooth Brush and Lock in Place.
! cmd:rig humanoid; set Armature.ExtraControls Chest | A rig whose Chest has a control of its own (AutoPosing on: drag its purple ring)
? You drag a hand toward the knee: why does the spine bend, not just the arm? | The prior has seen people reach low: they bend at the hips and the spine. The IK then puts the hand exactly where you dragged it, starting from that bent pose.
? Motion Check says a foot slides 3 cm while planted. What does its Fix do? | Lock in Place: the foot is held where it was when it landed, the body solved to it on every frame of the contact, eased in and out.
? The left foot rests from frame 12 but Contacts' Find missed it. How do you mark it without typing? | Select the foot, put the playhead on 12, then Puppet > Contacts > Add One Here: a contact from 12 to 21 on that foot; Pin Contacts holds it still.
! cmd:autopose on | Turn AutoPosing on: the selected character's ends become handles
# IK and FK on a limb
IK places the end: the hand on a table, the feet on the floor, and the arm follows. FK turns the bones one by one: the shoulder, then the elbow, for arcs, swings and follow-through. Each limb can be either: select the forearm or the shin and use its IK constraint's Switch to FK and Switch to IK (or Animation > Puppet > FK / IK). The pose doesn't jump - to FK the bones keep the pose the IK left; to IK the handle and the pole move to where the hand and the elbow are. With Record on, the switch is keyed at the playhead.
! cmd:rig humanoid; autopose fk larm | A humanoid rig whose left arm is FK: turn its upper arm with the rotate gizmo
! cmd:rig humanoid; autopose fk larm; autopose ik larm | FK, then back to IK: the hand's handle moved to the hand, the pose kept
? You switch an arm to FK and turn the shoulder: why doesn't the hand stay where its handle is? | In FK the IK is off (Weight 0): the bones are yours and the handle is ignored, so the hand follows the shoulder.
? An arm is animated in FK until frame 20, then must grab a rail. What do you do at frame 20? | With Record on, Switch to IK: the handle goes to the hand and the switch is keyed; then move the handle onto the rail.
# The active ragdoll: hits and falls
An active ragdoll is the character as rigid bodies - a capsule a bone, weighed as the body is weighed - joined at its joints with human limits, whose joint motors try to follow the animation. At full strength it plays the clip; hit it (an impulse on a bone at a frame) and it reacts, then recovers; turn the motors off from a frame ("limp") and it falls under gravity and comes to rest on the ground, like a knock-out. The Animation window's Ragdoll button simulates the clip in the background and shows the result as a ghost; Apply keys it. Events live in the clip: the Animation window's Puppet > Ragdoll Events adds a hit on the selected bone at the playhead (from the character's front, back, sides or below), Go Limp Here, Get Strong Here, and simulates with the motors at a strength. It needs Blender's libraries (Jolt Physics).
? Why does a ragdoll at full strength still differ a little from the clip? | The motors are springs with limits: they pull the joints towards the clip's pose but need a moment to get there, and the body's weight and contacts push back.
? You hit the head at frame 20 with the motors on: what happens after the hit? | The head and the bones joined to it are knocked away first, then the motors pull the body back towards the clip.
# Spring bones: hair, ears, tails and cloth
Hair, ears, tails and skirts shouldn't be keyed by hand: they follow the body with a lag, swing past when it stops and settle (secondary motion). Rigging > Spring Bones > Find Spring Chains lists every chain hanging off the body that isn't part of it, found by the bones' names (hair, ponytail, ear, tail, skirt, cape... Mixamo's, VRM's J_Sec_, Japanese rigs' kami, mimi, shippo) and by shape: named ones come ticked and labelled (hair, ear, tail or cloth, each with its own stiffness, damping and gravity), unnamed extras unticked. Untick any, change a label, or set one to None (not a spring chain: remembered on its first bone, so Find won't offer it again until you Unignore it), then Apply. Add Spring Bones on a selected bone does it recursively: a hair root's strands become one chain each. In Play they move live; Bake into Clip keys them frame by frame (and turns the live simulation off). Console: spring find, spring add <bone>, spring remove <bone>, spring bake.
? Why is a hair root with five strands five chains, not one? | Each strand swings on its own; the root they share stays where the head's animation puts it.
? You set a chain to None and run Find again: why isn't it listed? | None is remembered on the chain's first bone ("Not a Spring Chain"); Show Ignored lists it, and Unignore brings it back.
! window:Rigging | Open the Rigging window (Spring Bones, with a character's bone selected)
# Strands: a curl that holds, wind, the body's real width
A chain's Bend keeps each bone's animated angle to the one before it (task 0153): a curl keeps its shape instead of straightening under its own weight, a strand bends where it was bent, whichever way the chain swings. Root To Tip fades the pull toward the animation along the chain's length, so long hair's tips swing free while the root follows the head. Add a Wind component (Add Component > Scripts) anywhere: it blows along the object's forward (or away from it, Spherical, at full strength whatever the distance) at its Strength in metres a second, with Turbulence stirring and Gusts breathing; a chain's own Wind says how much it feels it, and a bake under a wind comes out the same twice. The body's capsules are as wide as the skin each bone moves, so a skirt rests on a thigh's real width; Separate keeps a chain apart from the others by its radius - never further apart than the animation laid them - so a ponytail's strands don't pass through each other.
? A ponytail's curl straightens when Play starts. Which field holds it? | Bend: each bone keeps its animated angle to the one before it; 0 lets the curl fall out, 1 holds the animated shape.
# Strands with weight: Density, Air and a lag that doesn't ring
Since task 0168 a strand is a chain of masses (Density, kg per metre: hair 0.01, a tail 0.1) held to the animated pose by springs that don't depend on the frame rate. Stiffness is how strongly it returns to the pose: hair at 0.3 sags under its own weight and follows the head with a lag; 1 is rigid. Damping takes the swing out relative to where the root is going, so the lag settles without ringing. Air holds every strand back a little even in still air, and a heavier chain feels the air less and its own weight more: a tail sags further and swings longer than a lock of hair with the same Stiffness. A Wind gives the air its motion.
? Your hair swings back and forth several times after the head stops. What do you raise, and what does it change? | Damping: it takes out the motion relative to the root, so the lag settles in one swing instead of ringing. Air also helps a little; Stiffness changes how far the hair lags, not how long it rings.
? A tail and a lock of hair have the same Stiffness, but the tail sags further and swings longer. Why? | Its Density is ten times hair's: the same spring holds more mass, and the air holds it back less.
! cmd:create Empty | Make an Empty (add a rig with a tail and Spring Bones to try Density)
! cmd:create Cube; select Cube; component Wind | Add a Wind to the Cube (its forward is the wind's direction)
# Winds you can see
A Wind shows an icon in the Scene view like a light (task 0158), on the icons layer, clicked to select it. Selected, it draws its arrow: along its forward, half a metre plus a quarter metre for every metre a second of Strength; with Turbulence, wavy streamlines beside it; Spherical shows three rings instead, since it blows away from its object every way. A Rotator and an Oscillator show icons too, so a Play-mode mover isn't an invisible empty.
? The Wind's arrow points the wrong way. What do you turn? | The object: the wind blows along its forward (+Z); turn it with the rotate gizmo and the arrow follows.
! cmd:create Empty; select Empty; component Wind; set Wind.Strength 6 | A strong wind on an Empty: a long arrow when it is selected
# Soft tissue: breasts, thighs and bellies that move
A breast, a thigh or a belly isn't a tail: it trails the body's acceleration, not its position (task 0153). Spring Bones' fifth label, Soft, is for a single bone: Lag says how much of the body's acceleration the tissue trails (a landing throws it down, a step up, a slow walk hardly moves it), Stiffness pulls it back and Damping settles it, Limit keeps it within a cone of degrees about where the animation points the bone, and Volume narrows the bone across as it stretches along its length, so the mass keeps its volume. Find Spring Chains labels bones named breast, bust, belly, butt, a thigh or hip with jiggle or soft, MMD's 胸 and 尻, VRM's J_Sec_L_Bust as Soft. A mesh whose rig has no such bones takes a Jiggle modifier instead: a vertex group's vertices move together on the same spring.
? A breast bone bounces on a slow walk as much as on a run. Which Soft field is wrong? | None - check the label: a Hair or Tail label pulls by position; Soft trails the acceleration, which a slow walk hardly has.
! cmd:create Cube; select Cube; component JiggleModifier | A Jiggle on the Cube (give it a vertex group to move part of it)
? The bone stretches but the tissue looks thinner each bounce. Which field? | Volume: at 1 the bone narrows across exactly as much as it stretches along, so the product of its scales stays 1.
# Rig hair from its mesh
Hair comes as cards (loose parts) or a shell with no bones at all. Rigging > Rig Hair from Mesh... (it asks how many locks and bones first) makes a chain of bones from the scalp to the tip of every card - or of every sector of a shell cut into locks - under a new hair armature, skins the mesh to them and puts Spring Bones (hair) on each, in one undo step; a mesh already skinned to a character hangs its rig under the head bone, so it follows the head.
! cmd:create Cube; select Cube; hair rig 4 2 | The Cube cut into four locks of two bones, each a spring chain
? Twelve hair cards give how many chains? | Twelve: every loose part is a lock with its own chain from the scalp.
# Sequencing clips
Moving between clips doesn't need a state machine here: Window > Sequencer is the scene's timeline, as in Premiere Pro. Press Create (the scene gets Assets/Animations/<scene> Sequence.seq), then drag clips (.anim) from the Project window onto its tracks. Each bar is two things: the clip, and the object it plays on - the selected character when you drop it, or any object dragged onto its Object field below the tracks - so one timeline moves a whole cast. Each clip is a bar: drag it to move it (onto another track too), drag its ends to trim it, and set its Speed, In and Out below the tracks. Where two bars on one track overlap and play on the same object, the clips crossfade over the overlap (Premiere's cross dissolve); a bar on a higher track wins for the numbers it animates, as video layers do. Preview and the playhead work as in the Animation window. Triggers make it interactive: in Play, pressing a trigger's key (a letter, a digit, Space or F1-F12) jumps to its clip, blending from the pose of that moment over the trigger's seconds, and the timeline plays on from there. From a script or the console: seq jump <clip>.
? Two clips, Walk and Run, overlap by 20 frames on one track. What happens halfway through the overlap? | Each animated number is half Walk's and half Run's: the crossfade's weights go from Walk to Run linearly across the overlap.
? Why does a trigger blend from the pose of the moment rather than from the clip it jumps from? | The jump can come at any time, even in the middle of another blend: starting from wherever the character is now never makes it snap.
! cmd:window Sequencer | Open the Sequencer window
# A character's root
Unity imports a rigged character as one object holding the mesh and the skeleton, so you move, animate or delete the character as a whole. Blendity builds rigs the same way: GameObject > Armature with a mesh selected, Rigging > Add Armature (Skin) and the auto-rig's Build Rig put the mesh and its Armature inside a new object named after it ("Robot Rig" holding "Robot" and "Armature > Hips ..."), in the mesh's old place in the Hierarchy. Move the root and the whole character moves without deforming; give the root the Animation or Sequencer component, and the Animation window picks it when you select the mesh or a bone. A second armature on the same mesh joins the same root; a skeleton that several meshes share stays where it is.
? Why put the mesh and the skeleton under one root instead of side by side? | Moving, animating or prefab-ing the character is then one object, and a clip's paths start at the root (Armature/Hips/Spine), as in Unity.
! cmd:create Cylinder; create Armature | A cylinder and an armature: see "Cylinder Rig" in the Hierarchy
# Bone heads, tails and Extrude
A bone runs from its head (the object's origin) to its tail. With a bone selected, its two ends show handles in the Scene view: drag the tail (blue) to aim and stretch the bone, Shift+drag the head (orange: a plain press there is the gizmo's) to move its start while the tail stays; the bones below keep their places, and the result becomes the rest pose (Blender's armature Edit Mode, without the mode). Extrude (Ctrl+E with Unity's keys, E with Blender's) grows a new bone from the tip whose tail follows the mouse; click to keep it, Esc to take it back - the quickest way to draw a spine or a tail. Hold Ctrl while dragging to snap to the grid. Console: bone tail <bone> x y z, bone head <bone> x y z, bone extrude <bone>.
? You drag a thigh's tail to make it longer. Why doesn't the shin below it stretch too? | The children keep their world places; only the dragged bone's length and direction change.
! cmd:create Armature | An armature: select its bone, drag the blue tail handle, then press Ctrl+E
# Rig controls: IK and FK
Animators grab controls, not bones. Add IK to Bone makes the target a box and the pole a diamond, coloured by side as in Maya and Blender: left blue, right red, the middle yellow; a dashed line runs from the pole to the knee or elbow it aims, and the bones IK turns are tinted. Rigging > FK Controls > Add FK Controls puts a circle on each selected bone: turn the circle and the bone turns with it (keyframe the circles; a bone with a circle is posed through it, and Reset Pose puts both back). Bones that IK turns don't get circles - remove the IK first. Any object can be a control: add the Rig Control component and pick its Shape (Circle, Square, Box, Diamond, Sphere, Arrows, Cross, Root), Size and Side. Remove IK takes away the constraint with its target and pole controls (an object of your own used as a target stays); Remove FK Controls takes the circles away and leaves the bones posed as they were. Console: ik remove <bone>, fk add|remove [bone...].
? Why are a left leg's controls blue and the right's red? | The convention of Maya and Blender rigs: you can tell the sides apart at a glance, even from behind.
? What happens to the target and pole when you remove an IK? | They go with it, unless another IK uses them.
! cmd:create Armature; bone add Bone 1; ik add Bone.001 | Two bones with IK: a box target and a diamond pole
# IK handles: size and turn
A handle is drawn at its Size in metres round its position, whatever the rig's scale (task 0156): a centimetre import's handles are no longer a hundred times too big. Preferences > Rig Control Size scales every handle at once, and Rigging > Fit Control Sizes sizes them from their bones again (a fifth of the shin for a foot target). Turn a handle and the foot or hand below the chain turns with it: Rotate End on the IK (on for new IK, whose handle starts world-aligned; ik orient <bone> turns it on for an old one, keeping the bone as it is).
? A character imported from FBX shows handles the size of the room. What fixes them? | They're drawn in metres now; if the file still holds old sizes, Rigging > Fit Control Sizes (ik fitsizes).
? You turn a foot's handle but the foot stays flat on the floor. Why? | The IK's Rotate End is off: turn it on in the Inspector, or ik orient <shin>.
! cmd:rig humanoid; select RightFootIK; tool rotate | A humanoid's foot handle under the rotate gizmo: turn it and the foot follows
# Auto-rig colours and views
The auto-rig's markers are coloured by the part of the body they are on: left blue, right red, the middle (chin, spine, hips) yellow and a tail purple; a mirrored twin is lighter, a marker not yet placed is dark, and the next one is ringed. Front, Left, Right, Back and Top under the diagram switch the orthographic view while you place them. A new marker goes to the middle of the body part the click hits; a marker you drag in a side or top view slides on the plane facing you, keeping its depth, so dragging a knee in the side view fixes how far forward it sits. Console: autorig view front|left|right|back|top.
? Why place some markers in the side view? | The front view says where a joint is left to right and up and down; the side view fixes its depth (a knee in front of the hip line, an elbow behind).
# The Rigging window
Window > Rigging gathers everything for characters, beside the Inspector: Skeleton (Add Armature, Add Bone at the selected bone's tip, the Humanoid and Quadruped rigs, Reset Pose, Apply as Rest), Skin (Add Armature (Skin) to a mesh, Bind: Automatic Weights), Vertex Groups, Weight Paint and Inverse Kinematics (Add IK to Bone makes its target and pole; Auto IK finds the limbs by name). The buttons work on the selection: to skin a mesh, Ctrl+click the mesh and one bone, or pick the skeleton in the Skin section's dropdown with the mesh selected alone, of the skeleton in the Hierarchy, then press Add Armature (Skin). While Weight Paint is on, selecting a bone in the Hierarchy paints the group named after it, as Blender does in Weight Paint mode.
! window:Rigging | Open the Rigging window
! cmd:create Cylinder; create Armature; bone add Bone 1; window Rigging | A cylinder bound to a two-bone armature: pose Bone.001 or press Add IK to Bone
? Why does Add Armature (Skin) want a bone selected as well as the mesh? | A scene can hold several skeletons: the selected bone (or armature) says which one the mesh follows.
# Catmull-Clark in three rules
- Face point = average of the face's corners.
- Edge point = average of the edge's two ends and the two neighbouring face points.
- Each original vertex moves to (F + 2R + (n - 3)P) / n. F averages the neighbouring face points, R averages the midpoints of its edges, P is the old position and n is the valence.
Every face becomes one quad per corner, so the face count grows about 4x per level. The stress test shows how quickly that grows.
> Catmull, E. & Clark, J. (1978) Recursively generated B-spline surfaces on arbitrary topological meshes. Computer-Aided Design 10(6).
@ blender/source/blender/blenkernel/intern/subdiv_mesh.cc  (Blender uses OpenSubdiv underneath)
@ blender/source/blender/modifiers/intern/MOD_smooth.cc
? A cube subdivided 3 times has how many faces? | 6 x 4^3 = 384 quads.
! component:SubdivisionSurface | Add a SubdivisionSurface modifier to the selection
# Blender 5.3's animation tools: rotation, world space, poses, scrubbing
A bone's turn can be keyed two ways. Euler keys are three angles, one curve each, and a turn of more than half a circle takes the long way round or locks up; quaternion keys (shown as Rotation (Quaternion): four numbers) take the short way and never lock. Select the bones and press Ctrl+R in the Scene view (or Animation window > Key > Convert to Quaternion / Euler, or the console's `anim rotation quaternion|euler [bake]`): each bone's rotation keys are rewritten in the other form, the same poses at every key, one undo step. "A key every frame" bakes one key on each frame instead of only the original ones. Unity writes the quaternion form as its quaternion interpolation (m_RotationCurves), so the clip survives an export.
Copy World-Space Animation (Key menu, `anim worldcopy [start end]`) samples the selected bones or objects on every frame, whatever they hang from; Paste World-Space Animation (`anim worldpaste [start]`) keys the selection so it moves the same way in the world - a hand's motion given to a prop, a child bone's to an unparented object. One copied object goes on every selected one; otherwise copied and selected objects pair by name. "start" shifts the motion to the playhead.
Copy Pose (Ctrl+C with only bones selected) and Paste Pose (Ctrl+V) move a pose between bones of the same name; Ctrl+Shift+V pastes it onto the bone on the other side (.L / .R, Left / Right), mirrored. F9 afterwards shows Influence (1 puts the pose on, 0.5 goes half way: the position by line, the rotation on the arc) and Flipped, and runs the paste again from before. Align to Transform Orientation (Animation window > Key, `pose align [global|local]`) squares each selected bone up to the orientation, about its own origin.
Two habits from Blender 5.3: pressing the Animation window's ruler while the clip plays pauses it (the playhead follows the mouse) and letting go plays on from there; the Wrap button makes the frame steps (Left / Right) and the key jumps (, and .) go round the clip instead of stopping at its ends.
! cmd:rig humanoid; anim new Turn; anim key Hips Rotation 1 0 0; anim key Hips Rotation 1 10 90; anim key Hips Rotation 1 20 180; anim key Hips Rotation 1 30 270; select Hips; anim rotation quaternion; window Animation | Try it: a hip turning a three-quarter circle, its Euler keys converted to quaternion keys (the dopesheet shows Rotation (Quaternion))
! cmd:rig humanoid; select LeftUpperLeg; rotate 40 0 0; pose copy; select RightUpperLeg; pose paste 0.5 flipped | Try it: the left thigh's pose pasted half way, mirrored, onto the right (F9 shows Influence)
? Euler keys turn a bone 0, 90, 180, 270 degrees. What does converting to quaternion keep, and what does it change? | The pose at every key is the same; the curve between keys is now a short-way arc of the quaternion instead of three separate angle curves, so it cannot lock up (gimbal lock) and never spins the long way.
? Why is a bone's world motion pasted onto an object with keys on every frame? | The object's parent may move or turn differently, so the world matrix is made local to that parent frame by frame; only a key on each frame reproduces it exactly.
? Paste Pose Flipped at Influence 0: what happens? | The pose that is already there is mirrored (Blender blends first, then flips), so a centre bone or one side's own pose is flipped in place.
? You press the ruler while the clip plays and then Esc. Where does playback go on from? | From the frame you scrubbed to - release and Esc both start it again there; a clip that was not playing stays stopped.
)", "components"},
    {"Cameras and Projection", "Scene camera, Game camera, FOV and clipping", R"(
The Scene view has its own editor camera. The Game view renders through the Camera component, preferring the object named Main Camera. In Blender, the viewport is the editor camera and the scene's active camera is the one you look through with Numpad 0.
| Setting | Unity | Blender
| Perspective size | Field of View (vertical, degrees) | Focal Length (mm) + Sensor size
| Orthographic | Size (half height in units) | Orthographic Scale (full width)
| Clipping | Near / Far | Clip Start / End
Blender's lens setting converts to a field of view with FOV = 2 atan(sensor / (2 x focal)). The default 50 mm lens on a 36 mm sensor gives about 39.6 degrees horizontal.
# Physical cameras
Tick Physical Camera (Unity's name; Blender's Lens Unit = Millimeters) and the view comes from a real lens: a focal length, a sensor size (full frame, APS-C, Super 35, IMAX ...), and which image side the sensor spans (Sensor Fit). Lens Shift slides the image without tilting the camera, which keeps an architect's vertical lines straight. Each camera can also have its own Aspect Ratio. The final render keeps the width and sets the height, and the Game view letterboxes.
# Depth of field and exposure
A real lens focuses at one distance. With Depth of Field on, each camera ray starts at a random point on the aperture and aims at the focus plane, so things nearer or farther blur. The aperture's diameter is focal length / f-stop: f/1.4 blurs a lot, f/16 hardly at all. With Aperture Blades the aperture becomes a polygon, and so do the highlights (bokeh). Physical Exposure brightens or darkens the image the way a camera does: double the ISO or the shutter time for one stop more, and close the aperture one stop (f/2.8 to f/4) for one less.
@ blender/intern/cycles/kernel/camera/camera.h  (thin lens: camera_sample_perspective)
@ blender/intern/cycles/kernel/sample/mapping.h  (regular_polygon_sample: bladed apertures)
> [FoCG] 4.3 Computing Viewing Rays, 13.4 Choosing Random Points (on the aperture), 14.10 Monte Carlo Ray Tracing
? With a 50 mm lens, what is the aperture's diameter at f/2? | 25 mm: the f-number is the focal length divided by the aperture's diameter.
# Focusing, and watching the shot
The Camera's Pick Focus Point button is an eyedropper. Click a surface in the Scene view and the focus distance becomes how far that point is in front of the camera. Lock on the Camera Preview keeps that camera's preview up while you select other things and edit meshes, so you can model while you watch the shot.
! cmd:select Main Camera; pickfocus | Pick the Main Camera's focus point (then click a surface)
! cmd:select Main Camera; set Camera.PhysicalCamera 1; set Camera.DepthOfField 1; set Camera.FStop 1.4; camerapreview rendered | Make the Main Camera physical with a shallow depth of field and preview it
# Composition guides
Show Guides (the Camera inspector's Composition Guides drop-down, or the Game view's Guides menu) draws lines over what the camera sees, never into the render. The rule of thirds splits the frame into a three by three grid: a horizon on one of the horizontal lines and a subject where two lines cross usually reads better than one dead centre. The golden ratio does the same at 0.382 and 0.618. The golden and harmonious triangles lay a diagonal across the frame with lines from the other two corners (square to the diagonal for the golden ones, to the golden section of the far edge for the harmonious ones), for compositions built on diagonals. Title Safe and Action Safe mark the margins a television might crop (Blender's defaults: Title Safe 10 % across and 5 % down, Action Safe 3.5 % both ways, of half the frame on each side).
! cmd:select Main Camera; guides thirds on; window Game | Show the Main Camera's rule-of-thirds guides in the Game view
# Depth precision
Perspective projection stores depth non-linearly (FoCG 8.4). Most precision sits close to the near plane, so a tiny near clip value causes z-fighting in the distance. Keep Near as large as you can.
> [FoCG] 8.3 Perspective Projection, 8.4 Some Properties of the Perspective Transform, 8.5 Field-of-View
> [GEA2] 11.2 Lights, Camera, Action!
? Why does setting Near to 0.0001 make distant surfaces flicker? | Depth precision is spread non-linearly between the near and far planes. A very small near value leaves almost no precision far away, so surfaces at similar depths fight (z-fighting).
! window:Game | Show the Game view
)", "cameras"},
    {"Overlays: See the Mesh, Hide the Rig", "The Scene view's overlay layers", R"(
A rigged character in the Scene view is its mesh under a thicket of bones, control shapes, icons and outlines.
The Overlays menu in the Scene view's bar (Blender: the Overlays popover; Unity: the Gizmos menu) turns each layer
off on its own: Bones, Rig Controls (the IK and FK handles), Light & Camera Icons, Curve & Lattice Points, Object
Origins, Footprints & Contacts, Selection Outline, Grid, Gizmos and Statistics. Hide the bones and keep the rig
controls, and you see the mesh while you still pose it by its handles; All Overlays shows or hides the lot. A hidden
layer can't be clicked either: with the bones off, a click lands on the mesh behind them, and the bones' head and
tail handles stay away too. The Hierarchy still selects anything, and the gizmo still moves it. The choice is
remembered between sessions.
! cmd:overlay bones off; overlay icons off | Hide the bones and the light and camera icons
! cmd:overlay all on | Show every overlay again
# From the console
overlay list prints each layer's state; overlay <layer> on|off sets one and overlay all on|off the lot - the same
names as the menu: bones, controls, icons, points, origins, footprints, outline, grid, gizmos, stats.
? You want to see a character's skin while dragging its IK targets. Which layers do you turn off? | Bones (and perhaps Selection Outline); Rig Controls stay on, so the IK handles are still drawn and can be dragged.
)", "overlays"},
    {"How This Editor Renders", "A software rasterizer you can read", R"(
Unity and Blender draw with the GPU: Unity's render pipelines, and Blender's EEVEE or Workbench through its draw manager (Cycles is a path tracer). Blendity has no GPU dependency, so it implements the classic pipeline on the CPU, in src/render/raster.cpp:
- Vertex stage: transform positions to clip space and light each vertex.
- Clipping: cut triangles against the near plane so the perspective divide is safe.
- Culling: drop back faces, and drop whole objects outside the view frustum.
- Binning: sort triangles into 64x64-pixel screen tiles.
- Rasterization: one thread per tile tests pixels with edge functions, then the depth buffer.
- Object-ID buffer: every pixel records which object drew it. This gives pixel-exact picking and the orange selection outline.
Open the Profiler window to toggle each optimisation and watch the cost change.
> [FoCG] 9.1 Rasterization, 9.2 Operations Before and After Rasterization, 9.4 Culling Primitives for Efficiency
> [GEA2] 11.3 Foundations of 3D Rendering, 11.4 Programming the 3D Graphics Pipeline, 11.5 Pipeline Management
> [GEA1] 4.3 Explicit Parallelism, 4.6 Thread Synchronization Primitives
@ blender/source/blender/draw/intern/draw_manager.cc
@ blender/source/blender/gpu/intern/gpu_select.cc  (Blender's GPU-based selection)
? Why sort triangles into tiles before rasterizing in parallel? | Each tile has its own pixels and depth values, so threads never write the same memory. No locks are needed, and each tile's data stays in the CPU cache.
! window:Profiler | Open the Profiler
)", "renderer"},
    {"Lights and Materials", "Diffuse, specular and ambient", R"(
Blendity's MeshRenderer uses the classic shading model: Lambertian diffuse, a Blinn-Phong highlight, and a sky/ground hemisphere ambient term. Unity's Standard and URP Lit shaders, and Blender's Principled BSDF, are physically based extensions of the same ideas. They add energy conservation, a metallic workflow and microfacet roughness.
| Concept | Unity | Blender
| Sun light | Directional Light | Sun light
| Bulb | Point Light (Range) | Point light (Radius, falloff)
| Base colour | Albedo / Base Map | Principled BSDF > Base Color
| Shininess | Smoothness | Roughness (inverted)
| Ambient | Environment lighting / Skybox | World shader / HDRI
# The equations
- Diffuse = albedo x light x max(0, N . L). Brightness depends on the angle to the light, not the viewer.
- Specular (Blinn-Phong) = light x (N . H)^p, where H is the half vector between the light and view directions.
- Ambient blends sky and ground colours by how much the normal faces up.
> [FoCG] ch. 5 Surface Shading
> [GEA2] 12.3 The Rendering Equation, 12.4 The Shading Equation, 12.5 Lighting with Triangle Rasterization
? Why does a directional light's position not matter, only its rotation? | It models a source infinitely far away (the sun). All rays are parallel, so only the direction affects N . L.
! create:Point Light | Add a Point Light
# Light types and colour temperature
| Type | Blendity | Blender | Unity
| Sun | Directional | Sun | Directional
| Bulb | Point (Range) | Point | Point
| Cone | Spot (Spot Angle, Inner Spot Angle) | Spot (Size, Blend) | Spot
| Panel | Area (Rectangle / Disc, Width, Height) | Area | Area (HDRP / baked)
A spot light lights a cone along its forward axis and fades between the inner and outer angles. An area light is a glowing panel: it lights only the side its arrow points to, from every point of its surface, with the inverse square of the distance from each - the same light a quad with an emissive material of strength pi x Intensity gives, so Width and Height make it give more light, and softer shadows. Its Range is where it fades out, not how it falls. In path-traced renders it is sampled across its whole surface, so its shadows are soft: the larger the panel, the softer they get; the views, lightmaps and probes compute the same light exactly. Real lights have a colour temperature. Tick Use Color Temperature and the colour is tinted like a black body at that many kelvin. The tint runs warm to cool: 1900 K is candlelight, 2700 K a bulb, 5500 K noon sun and 6500 K white, while 10000 K and above is the blue of shade.
@ blender/intern/cycles/kernel/light/spot.h, blender/intern/cycles/kernel/light/area.h
@ blender/intern/cycles/kernel/svm/blackbody.h
! cmd:create Spot Light; set Light.UseColorTemperature 1; set Light.Temperature 2700 | Add a warm spot light above the scene
)", "materials"},
    {"Play Mode and the Game Loop", "Update, physics and why changes revert", R"(
Press Play (Ctrl+P). Blendity copies the scene and starts the game loop. Every frame it updates the components (Rotator, Oscillator, PlayerController) and then steps physics (Rigidbody). Press Stop to restore the copy, so edits made while playing are lost. That matches Unity's behaviour, and it surprises everyone the first time.
Blender has had no game engine since 2.80; the UPBGE fork continues it. The closest built-in idea is animation playback (Space), and rigid body simulations (Bullet) bake over the timeline.
| | Unity | Blender | Blendity
| Run the game | Play (Ctrl+P) | - (UPBGE fork) | Play (Ctrl+P)
| Per-frame code | MonoBehaviour.Update | Drivers / Python handlers | Component::update
| Physics | PhysX Rigidbody | Rigid Body World (Bullet) | Rigidbody component
| Pause / step | Ctrl+Shift+P / Ctrl+Alt+P | - | same as Unity
# Inside the loop
Each frame measures elapsed time, clamps it so one hitch can't break the simulation, and updates objects. Physics runs as 4 smaller sub-steps (semi-implicit Euler): velocity += gravity x dt, then position += velocity x dt, then collision response with restitution.
> [GEA1] 8.2 The Game Loop, 8.5 Measuring and Dealing with Time
> [GEA2] 14.3 The Collision Detection System, 14.4 Rigid Body Dynamics
> [GEA2] 17.6 Updating Game Objects in Real Time
? You move an object during Play mode and press Stop. Where does it go? | Back to where it was before Play. The editor restores the scene copy taken when Play started.
! component:Rigidbody | Add a Rigidbody to the selection
! play | Press Play
)", "play"},
    {"Assets, Scenes and Files", "The Project window and file formats", R"(
Unity projects are folders: every file in Assets/ is an asset, and scenes are text (YAML) files. Blender keeps everything in a single .blend file: meshes, materials, scenes, even UI layout. Other files are linked in or appended.
| Concept | Unity | Blender | Blendity
| Project root | Assets/ folder | the .blend file (+ relative paths) | Assets/ folder
| Scene file | .unity (YAML) | inside .blend | .scene (plain text)
| Import a model | drag into Assets | File > Import | drag onto the window / Assets > Import OBJ
| Shared data | prefabs / assets | linked data-blocks, Asset Browser | one mesh shared by many objects
Blendity's .scene format writes each shared mesh once and has objects reference it. That is how Blender writes data-blocks. Unknown fields are skipped, so older files still load after new fields are added. Blender handles the same problem with "DNA" versioning.
> [GEA1] 7.1 File System, 7.2 The Resource Manager
> [GEA2] 17.3 World Chunk Data Formats, 17.4 Loading and Streaming Game Worlds
@ blender/source/blender/blenloader/intern/writefile.cc
@ blender/source/blender/io/wavefront_obj
! window:Project | Open the Project window
? You export a character the moment you start its Quad Remesh. Which mesh goes in the file? | The remeshed one: the export waits for the remesh (the tray says "Export waits for Quad Remesh") and goes when it lands. The tray's Export Now writes it at once (with the old mesh, and a warning); its Cancel drops the export.
! cmd:create Cube; newtex LearnBricks Bricks; texture Assets/Textures/LearnBricks.ptex; export glb lightmap Exports/Learn Textured.glb | A cube with a procedural texture exported with lightmap UVs: the .glb in the project's Exports folder carries the texture as an image and a second UV set
? You export a level for Unity and its lightmaps smear across the walls. What does Export's Lightmap UVs do about it? | It writes a second UV set laid out for lightmaps - no island overlapping another, a margin between them - which Unity reads as UV2 (and Godot as UV2, Unreal as its lightmap channel), so each texel of light belongs to one place. Procedural, painted and generated maps go as PNGs with the file either way.
# Many at once
The Project, Materials and Textures windows select like the Hierarchy and Unity's Project window: a click selects one, Ctrl+click adds or removes one, Shift+click selects everything from the last click to this one, and Ctrl+A (with the mouse over the list) selects everything shown; a search narrows what "everything" means. Delete (or Backspace) asks once for all of them ("Delete 7 materials?") and sends their files to the Recycle Bin / Trash, where they can be restored. Deleted from the Materials window, a material leaves its slots to the default material (one undo step brings them back); deleted as a file from the Project window, objects keep it as a scene material. Console: `matdelete Bricks, Wood Floor` (names separated by commas).
! cmd:newmat Practice1; newmat Practice2; newmat Practice3; window Materials | Make three materials to practise on (Ctrl+click two, then press Delete over the window)
? Where do deleted assets go? | To the Recycle Bin (Windows) or the Trash, so a mistake can be put back. From the Materials window the slots fall back to the default material (Undo restores them); from the Project window objects keep the material as a scene material.
# Live Link: the scene in Blender or Unity as you work
Open Window > Live Link. Start only if stopped. Starting again interrupts connected bridges. A bridge on this computer receives the scene and follows edits from Blendity. Keep local work outside the linked objects because a fresh sync can replace them. In a test room, move a lamp and undo the move. Check both positions in the destination.
Choose Unity, Unreal, Godot or Blender in the window to inspect its connection. The queue at the top covers all bridges. Reconnect All interrupts every transfer, so use Disconnect and Connect in one bridge to retry just that destination.
| | Export | Live Link
| When | once, to a file | every change, as it happens
| What goes | meshes and materials | objects and their hierarchy, meshes, materials, lights, cameras, poses, Play
| Axes | the file's (glTF: right-handed, Y up) | glTF's too, in metres
@ blender/scripts/addons_core/io_scene_gltf2/blender/imp/blender_gltf.py
@ blender/source/blender/python/intern/bpy_app_timers.cc
? You drag a vertex in Edit Mode with a bridge connected. Does the whole mesh go out again every frame? | No. Only the positions go, as one deform message (12 bytes a vertex). A whole mesh goes only when its faces, UVs or materials change, and it is built on a worker thread, so the frame doesn't wait for it.
? A bridge is slow and falls behind while you drag an object. Does it get every position in between? | No. A newer transform for the same object replaces one still waiting to be sent, so the bridge catches up with where the object is now. At most 60 comparisons a second go out.
? You connect Blender's Blendity add-on and drag a vertex in Blendity. Why does the Blender mesh keep Blendity's own vertices rather than the glTF file's? | The glTF binary splits a vertex wherever its faces' normals or UVs differ; the deform message moves Blendity's vertices. The add-on folds the split vertices back (the _VERT attribute says where each came from), so every moved position has one vertex to land on.
! cmd:livelink start; window Live Link | Start Live Link and open its window
! cmd:livelink peer unity | Inspect Unity without interrupting the other bridges
Select the wall. In the Live Link bake details, Reveal frames it. If you see No destination bake worker connected, use Window > Lighting. Enable Baked Global Illumination, mark the wall Contribute GI and choose Generate Lighting. Unity can import compatible color pages with matching UV2. A native bake runs in the destination. If neither route fits, keep lights live.
! cmd:window Lighting | Open Lighting for a source bake
Open Compare captures in Live Link. Missing means there is no image to compare. Save a reference and a destination render with the same camera, time and exposure. Inspect the door edges and shadows, then save and reopen with Blendity closed. A preview can disappear. See docs/guides/live-link-125.md for each destination.
! cmd:livelink compare report | Log comparison status for the reference and four destinations
? A wall changed after baking. Can you reuse its old page because the preview still looks right? | No. Check the new mesh and UV2, regenerate lighting and verify the saved result offline.
? The queue is empty. Does that prove the destination displayed the new lighting? | No. Check the destination renderer and compare matching captures.
! cmd:livelink status | What has gone out so far (in the Console)
! cmd:livelink stop | Stop it
Bridges connect by themselves: while Live Link listens (it starts with Blendity unless Preferences > Live Link says otherwise) Blendity writes ~/.blendity/livelink.json with its port, and each bridge reads it every 2 seconds until it connects - again after Blendity restarts. Use Preview Bridge Changes in Window > Live Link to check versions and files before choosing Install a Bridge.
? You restart Blendity and its port changes because 40100 is taken. Do the bridges need the new port typed? | No. Blendity writes the port it got into ~/.blendity/livelink.json, and every bridge with Auto Connect on reads that file every 2 seconds while it is not connected.
? Does a bridge's hello let Unity change your Blendity scene? | No. The hello identifies the bridge and can advertise supported features. With no editing session, make the change in Blendity. Blender and Unreal also offer Send to Blendity for snapshots. Check the receiving project first because inbox files import automatically.
! window:Live Link | Open the Live Link window (Install a Bridge is in it)
# Live Link: check Office Ceiling
Work on copies of both projects. Assign the patterned Office Ceiling image only to the ceiling. Check the final pattern and nearby walls, then save and reopen the destination offline.
! window:Live Link | Open Live Link
? The conversion would remove transparency. What do you do? | Cancel and choose a format that preserves it. Check the source copy before reconnecting.
)", "assets"},
    {"Undo, Selection and Memory", "Snapshots and copy-on-write", R"(
Unity records undo per object (Undo.RecordObject). Blender's global undo stores snapshots of the whole file ("memfile undo") and only writes the parts that changed. Edit Mode has its own mesh undo.
Blendity takes a snapshot of the scene graph after each completed action: a gizmo drag, an Inspector edit, an operator. Mesh data is not copied. Snapshots share meshes through reference counting, and a mesh is cloned only when you are about to modify a shared one (copy-on-write). Blender does the same with "implicit sharing", so an undo step costs memory only for what actually changed.
> [GEA1] 6.2 Memory Management, 6.3 Containers
@ blender/source/blender/blenlib/BLI_implicit_sharing.hh
@ blender/source/blender/editors/undo
? Why doesn't moving an object require copying its 1-million-vertex mesh into the undo history? | The snapshot only copies the object (its transform and components). The mesh is shared by pointer and copied only if someone edits it.
? You extrude three faces of a 50k-face mesh. How many times is the mesh copied, and where does the Profiler show what the operator itself cost? | Once: the mesh before the operator is the undo step's own pointer, which nothing writes, and the operator works on one copy of it (task 0165). The Profiler's "Edit Mode: operator / mesh writes / overlap check" row shows the operator's own time - the rest of the frame is the render meshes rebuilt and the views redrawn.
? You extrude three faces and undo. What is selected afterwards? | The three faces you extruded: undo gives back the mesh and the Edit Mode selection it had before the operator, as Blender does; redo gives back the extruded faces' selection (task 0167).
? Select More on a big mesh: which views draw again, and why does the shadow map stay? | Only the Scene view, whose cage shows the selection. A selection operator changes the selection and nothing else - the mesh is not copied, so the shadow map and the Game view see the same mesh and keep their pictures (task 0166). With the views on the card, the card tints the selected faces itself from a bit per triangle.
)", "undo"},
    {"Performance and Stress Testing", "Finding limits and efficiencies", R"(
Every engine has a profiler: Unity's Profiler window, and Blender's statistics overlay and --debug timings. Blendity has a Profiler window and a separate headless program, blendity_stress, that pushes each subsystem until it breaks a time budget. It then writes a report to stress/results/.
- Triangles per frame until the renderer exceeds 16.7 ms (60 FPS)
- GameObject counts, and flat vs deep hierarchies
- Picking: brute-force ray casting vs bounding-box rejection vs the ID buffer
- Subdivision levels until time or memory runs out
- Scene save/load throughput, and undo snapshot cost
- Merge-by-distance: spatial hash vs O(n^2)
- UI cost of a 100,000-row Hierarchy
Each test compares a naive version with the optimised one, so you can see what each technique buys. The findings are in docs/PERFORMANCE.md.
> [GEA1] 2.3 Profiling Tools, 10.8 In-Game Profiling, 4.10 SIMD/Vector Processing
> [FoCG] 12.3 Spatial Data Structures
! window:Profiler | Open the Profiler
! spawn:1000 | Spawn 1,000 spheres and watch the frame time
! cmd:create Cube; budget quest | Rank the scene against VRChat Quest's limits (the Profiler's Budget section shows the same, row by row)
? Your avatar is Very Poor on VRChat PC. How do you find out why, and fix the triangles? | The Profiler's Budget section (or `budget pc`) colours each row by the rank it reaches - the red ones hold the avatar back. Decimate to Good adds a Decimate modifier to every mesh so the triangles fit Good's 70,000; materials and textures are reduced by hand.
# Pass 16 in numbers
Round 411 wrote down a promise - no frame over 50 ms while a job runs, no single operation over 100 ms - and a suite that checks it (`py tools/perf_suite.py`). Before the pass 21 of its 38 responsiveness rows broke it; after rounds 412-419 (renders, bakes, geometry and files on workers; the views on the card; faster file formats; the sweep's list; oneTBB's allocator) 4 do. Docs/PERFORMANCE.md's "Pass 16 in one table" lists them, the open ones, and Unity's editor timed on the same world and avatar.
! cmd:perf status | This frame's parts and the jobs running
? How many of the suite's responsiveness rows broke the budget before Pass 16, and how many after? | 21 of 38 before, 4 after: Edit Mode entry at 500k faces on the CPU, the OBJ and USDA imports' landing frames and one Generate Lighting frame.
# Quality tiers: a small machine
On the CPU, drawing the views costs more as the pixel count rises. Preferences > Performance > Quality tier sets limits for the editor's views. Low sets Viewport Resolution Scale to 67 %, with a 1024 shadow map, lighter Realtime GI and a 60 fps cap. Medium sets the scale to 85 % and High to 100 %. The software rasterizer can draw the 3D picture smaller and scale it up while lines, gizmos and text stay sharp and clicks still pick exactly. F12 renders use the scene's settings. A first run on a machine with 8 threads or fewer, or about 8 GB, starts on Low. CPU Threads sets how many threads Blendity works on, which also lets a big machine feel like a small one.
| Tier | Views | Shadow map | Realtime GI | Frame cap
| Low | 67 % | 1024 | 4 rays | 60
| Medium | 85 % | 2048 | 8 rays | 120
| High | 100 % | the scene's | the scene's | 144
To switch while editing, open the command palette and search for "low viewport quality", "medium viewport quality" or "high viewport quality". Press Enter to apply the selected tier.
Two more tricks keep a small machine smooth. Cached shadows: while one object is dragged, the objects that stay still keep a shadow map of their own and only the moving one is drawn over a copy of it. The sky last: the background is drawn after the surfaces, only where none landed.
! cmd:quality low | Switch to the Low tier (watch the views soften slightly)
! cmd:quality high | Back to High
! cmd:threads 8; quality low | Feel the minimum machine: 8 threads, Low
! cmd:threads 0 | Every thread again
? Why do the overlays stay sharp at 67 %? | Only the 3D picture is drawn smaller; the grid, gizmos, outlines and text are drawn afterwards at the view's full size, on top of the scaled-up picture.
# A laptop with a touch screen
The minimum machine is now a thin laptop: an Intel i7 with 4 cores and 8 threads, 8 GB of memory shared with its Iris Xe graphics, and a 13.3" 1080p touch screen at 150 % (the HP Envy 2-in-1). On a first run like that Blendity starts on Low and says so, with High one click away. Its 4 cores' 8 threads do about the work of 5 full cores, and a laptop holds a lower clock under load than a desktop, so editing frames run at about 35-40 fps there and orbiting at 60. The Low tier's views read shadows with 4 weighted samples instead of 9: a little sharper-edged, a little faster. Iris Xe is given a quarter of the memory for path tracing, so the editor keeps room. On the screen, two fingers over the Scene view navigate in every editor feel: pinch to zoom, drag to pan, twist to turn round the pivot. One finger is the mouse. A pen's pressure sets how much the weight-paint brush adds, as in Blender's tablet support.
? Why does one finger act as the mouse rather than orbiting? | One finger has to pick, drag gizmos and press buttons; the view takes two fingers, so nothing you touch moves the camera by accident.
! cmd:quality low; threads 8 | Feel the laptop: Low and 8 threads (Envy-class machines also run slower per thread)
# Reading a frame
The Profiler's frame breakdown says where the last frame went. Between frames is what the screen sees: the time from one frame's start to the next, cap and waiting included; at a 60 fps cap it should sit near 16.7 ms. Below the views' times come the parts an edit pays for: draw items (gathering what the views draw, building any render mesh that changed), the scene hashes, an Edit Mode drag's writes to the mesh, the overlapping-vertices check, the lighting key and snapping. The mesh rows count what the mesh caches did that frame: copies made for an edit, render meshes built from scratch or moved in place, tangents and edge tables. A big mesh dragged in Edit Mode shows its cost there. blendity_stress --only editor_render drags a 50k-face mesh the same way, and --only present opens a window to time putting frames on screen.
! window:Profiler | Open the Profiler
! cmd:create Sphere; edit vertex | Edit a sphere, then drag a vertex and watch the mesh rows
# Overlaps checked without a stall
In Edit Mode, yellow rings mark vertices lying on top of each other and magenta lines edges lying along each other (Tools > Check: Overlapping Vertices & Edges selects or merges them). Blender has no such check running all the time; Blendity's keeps it from stalling a big mesh. First, it doesn't redo work: an answer is kept by what it checked (the mesh's topology and every position), so an undo, a redo, re-entering Edit Mode or a selection that copied the mesh takes it at once. Then the work is cheap: the check runs on every thread and finds exactly the pairs the old one found, about 15 times faster. After a drag only the vertices that moved and the edges at them are checked again. Past 200,000 vertices the check runs beside the editor: the panel says Checking... and no rings show until the answer for the mesh as it is now arrives.
! cmd:create Sphere; edit vertex | Edit a sphere: the check's time is the Profiler's overlap row
? You undo an extrude on a big mesh. Why are the rings back at once? | The geometry is the same as before the extrude, and the answer for it was kept: nothing is checked again.
? Why does a drag's release cost almost nothing to check? | Only the moved vertices and the edges at them are binned and tested again; every other pair is kept from the last check.
? Why can Between frames be longer than the frame itself? | The loop waits for the next frame's turn under the cap. Blendity's frame pacer keeps that wait from running long (Windows rounds plain waits up to 15.6 ms), so at a 60 fps cap the frames start 16.7 ms apart unless a frame itself takes longer.
)", "performance"},
    {"References", "The papers behind Blendity's features", R"(
Some of Blendity's features come straight from research papers. Each one is listed here with the feature it became and where to find it, so you can read the original next to the code. The code cites the same papers in its comments.
# Modeling
- Taubin smoothing: Inspector > MeshFilter > From Papers, or Mesh > From Papers. Smooths without shrinking the mesh.
> Taubin, G. (1995) A signal processing approach to fair surface design. SIGGRAPH '95.
! cmd:create Sphere; meshop research:surface_noise; meshop research:taubin_smoothing | Add noise to a sphere, then smooth it with Taubin's filter
- Subdivision (Subdivide, the Subdivision Surface modifier).
> Catmull, E. & Clark, J. (1978) Recursively generated B-spline surfaces on arbitrary topological meshes. Computer-Aided Design 10(6).
- UV unwrapping (U > Unwrap): least squares conformal maps, as Blender's unwrapper.
> Lévy, B., Petitjean, S., Ray, N. & Maillot, J. (2002) Least squares conformal maps for automatic texture atlas generation. SIGGRAPH '02.
- Tangent space for normal maps (MikkTSpace, as Blender and most engines).
> Mikkelsen, M. (2008) Simulation of wrinkled surfaces revisited. Master's thesis, University of Copenhagen.
- The Utah Teapot primitive.
> Newell, M. (1975) The utilization of procedure models in digital image synthesis. PhD thesis, University of Utah.
# Rendering
- Realtime GI (Lighting window): voxel columns, the mip-map ray test, one bounce of the sun.
> Thiedemann, S., Henrich, N., Grosch, T. & Müller, S. (2011) Voxel-based global illumination. I3D '11.
> Amanatides, J. & Woo, A. (1987) A fast voxel traversal algorithm for ray tracing. Eurographics '87.
- Rough reflection and glass (the GGX microfacet model) and its sampling in the path tracer.
> Cook, R. & Torrance, K. (1982) A reflectance model for computer graphics. ACM Transactions on Graphics 1(1).
> Walter, B., Marschner, S., Li, H. & Torrance, K. (2007) Microfacet models for refraction through rough surfaces. EGSR '07.
> Heitz, E. (2018) Sampling the GGX distribution of visible normals. Journal of Computer Graphics Techniques 7(4).
> Schlick, C. (1994) An inexpensive BRDF model for physically-based rendering. Computer Graphics Forum 13(3).
- Large area lights in the views (their specular highlight) and image-based lighting's split sum.
> Karis, B. (2013) Real shading in Unreal Engine 4. SIGGRAPH course: Physically Based Shading in Theory and Practice.
- Area lights in Generate Lighting (an exact unshadowed term, shadow rays for the visible share).
> Heitz, E., Hill, S. & McGuire, M. (2018) Combining analytic direct illumination and stochastic shadows. I3D '18.
- Disk-shaped area lights (an even mapping of the square onto the disk) and stratified light samples.
> Shirley, P. & Chiu, K. (1997) A low distortion map between disk and square. Journal of Graphics Tools 2(3).
> Cranley, R. & Patterson, T. (1976) Randomization of number theoretic methods for multiple integration. SIAM Journal on Numerical Analysis 13(6).
- The path tracer's BVH (surface area heuristic) and ray-triangle test.
> Wald, I. (2007) On fast construction of SAH-based bounding volume hierarchies. IEEE Symposium on Interactive Ray Tracing.
> Möller, T. & Trumbore, B. (1997) Fast, minimum storage ray-triangle intersection. Journal of Graphics Tools 2(1).
> Duff, T. et al. (2017) Building an orthonormal basis, revisited. Journal of Computer Graphics Techniques 6(1).
- Path guiding (Render Settings > Path Guiding, through Open PGL's parallax-aware mixtures).
> Ruppert, L., Herholz, S. & Lensch, H. (2020) Robust fitting of parallax-aware mixtures for path guiding. ACM Transactions on Graphics 39(4), SIGGRAPH '20.
- The A-Trous denoiser (when OpenImageDenoise isn't there).
> Dammertz, H., Sewtz, D., Hanika, J. & Lensch, H. (2010) Edge-avoiding À-Trous wavelet transform for fast global illumination filtering. HPG '10.
- The world: the physical sky, its irradiance for diffuse lighting and probes.
> Hosek, L. & Wilkie, A. (2012) An analytic model for full spectral sky-dome radiance. SIGGRAPH '12.
> Ramamoorthi, R. & Hanrahan, P. (2001) An efficient representation for irradiance environment maps. SIGGRAPH '01.
- Light colour temperature (Use Color Temperature on a light).
> Kang, B. et al. (2002) Design of advanced color temperature control system for HDTV applications. Journal of the Korean Physical Society 41(6).
# Textures
- Noise in materials and procedural textures (gradient noise and its fractal sums).
> Perlin, K. (2002) Improving noise. SIGGRAPH '02.
> [FoCG] 11.5 Procedural 3D Textures
)", "references"},
    {"UV Mapping", "Seams, unwrapping and the UV Editor", R"(
A texture is a flat image, but a mesh is a surface in 3D. UV mapping gives every face corner a 2D coordinate (u, v) inside the image. Blender stores UVs per face corner, so two faces that share a vertex can still use different parts of the texture. Unity stores UVs per vertex (Mesh.uv), so the importer splits a vertex wherever its UVs differ. Blendity keeps Blender's per-corner layout and splits only in the render cache.
| Task | Blendity | Blender | Unity
| Open the UV editor | Ctrl+9 / Window > UV Editor | UV Editing workspace | ProBuilder UV Editor (package)
| Mark a seam | select vertices, Mark Seam | Ctrl+E > Mark Seam | ProBuilder only
| Unwrap | U in the UV Editor / Unwrap button | U > Unwrap | done in the DCC tool
| Smart UV Project | Smart UV button | U > Smart UV Project | Generate Lightmap UVs (similar idea)
| Pack islands | Pack button | UV > Pack Islands | Lightmap packing
# Choose a packing method
Use Quick Pack to keep artwork upright. Compact Pack compares several row widths and keeps the largest scale. Press F9 after packing and change Method to compare the results from the same starting UVs.
# Seams and islands
A closed surface such as a sphere can't lie flat without cutting it. Seams are the cuts. Faces connected without crossing a seam form one island, and each island is flattened on its own. A cylinder needs one vertical seam plus the two cap rings: then the side unrolls into a rectangle and the caps become discs.
# How Unwrap works (LSCM)
Blender's default Conformal method is Least Squares Conformal Maps. For each triangle it measures how far the mapping is from a pure rotation plus uniform scale (angle-preserving), then finds the UVs that minimise that error over the whole island, with two vertices pinned. It's one sparse linear system per island. Blendity solves it with conjugate gradients on the assembled normal equations, running on all cores for large islands (the stress test measured a 10x gain over the first version).
> Levy, Petitjean, Ray & Maillot (2002) Least Squares Conformal Maps for Automatic Texture Atlas Generation. SIGGRAPH.
> [FoCG] 11.2 Texture Coordinate Functions, 11.1 Looking Up Texture Values
@ blender/source/blender/geometry/intern/uv_parametrizer.cc
@ blender/source/blender/geometry/intern/uv_pack.cc
@ blender/source/blender/editors/uvedit
# Reading the UV Editor
Turn on Stretch to colour faces by area distortion: blue means the face is too small in UV space, red means too large. Seams are drawn red in both the UV Editor and the Scene view.
? Why can't a sphere be unwrapped without seams? | Its Gaussian curvature isn't zero, so any flat map must stretch or tear it. Seams choose where it tears.
! cmd:select Cylinder; texture uvgrid; window UV Editor | Show the Cylinder's UVs with a UV Grid texture
! cmd:select Cylinder; uv smart | Smart UV Project the Cylinder
# Unwrap by parts
Smart UV Project needs no seams but cuts a curved surface into many small islands; Unwrap makes few islands but only where you marked seams. Part Unwrap cuts by parts, after PartUV (2025): it groups faces into a tree of parts (by direction and place, never across a material slot), then from the whole mesh down takes the fewest charts that keep every chart's stretch under a bound - 1.25 by default: on average a face may be at most a quarter bigger or smaller in UV space than its share. Each chart is flattened by ABF++ (Blender's Angle Based method: the triangles' angles kept as close to the 3D ones as a flat layout allows) where that decides it, else by LSCM, and each part's charts are packed together. `uv report` measures any UV map the same way: charts, seam length, stretch.
> Wang et al. (2025) PartUV: Part-Based UV Unwrapping of 3D Meshes. SIGGRAPH Asia.
> Sheffer, Levy, Mogilnitsky & Bogomyakov (2005) ABF++: Fast and Robust Angle Based Flattening. ACM TOG.
@ blender/source/blender/geometry/intern/uv_parametrizer.cc
? A closed cube becomes at least two charts with Part Unwrap, never one. Why? | A chart is a set of faces with no cut inside it, and a closed surface can't lie flat without a cut: each closed piece needs two charts at least.
? You raise the bound from 1.25 to 2. What do you trade? | Fewer charts and shorter seams for more stretch: a face may then be up to twice or half its fair share of the texture.
? You turn on uv parts semantic. What changes, and why is it off by default? | The part tree comes from PartField's learned features (parts as a person would name them) instead of the geometry, which changes where the search splits. It is off because PartField's weights are NVIDIA's, non-commercial: you install a conversion of your own, and without one the geometric tree is used.
! cmd:select Cylinder; uv parts; window UV Editor | Part Unwrap the Cylinder and look at its charts
! cmd:select Cylinder; uv report | Measure its UV map (charts, seams, stretch) in the Console
# One material at a time
A mesh with several materials usually has a texture for each, and each texture needs its own 0-1 square. The UV Editor's Material picker (or Materials > Edit UVs, or uv material <name>) edits only that material's faces: Unwrap, Pack and the transforms leave the other materials' UVs alone, and those faces are drawn as a faint outline (uv others hide hides them). Blender gets the same by selecting one material's faces in Edit Mode before opening the UV Editor.
? You pack the UVs with only the Trim material chosen. What happens to the Paint material's islands? | Nothing: Pack fills 0-1 with Trim's islands only, and Paint's keep their own layout in their own texture's square.
! cmd:window UV Editor; uv material all | The UV Editor on every material again
)", "uv"},
    {"Materials and Textures", "Principled BSDF behind a Unity Material", R"(
A Unity Material picks a shader (Standard or URP Lit) and fills its slots: Base Map, Metallic, Smoothness, Normal Map, Emission. A Blender material is a node graph, usually one Principled BSDF node with Image Texture nodes plugged in. Blendity shows a Unity-style Material in the Inspector and evaluates Blender's Principled BSDF underneath.
| Blendity field | Blender Principled BSDF | Unity Standard / Lit
| Base Color + Base Map | Base Color (+ Image Texture) | Albedo / Base Map
| Metallic (+ map) | Metallic | Metallic
| Roughness (+ map) | Roughness | 1 - Smoothness
| Specular | IOR Level (0.5 = 4% reflectance) | Specular (Specular setup)
| Normal Map + Strength | Normal Map node | Normal Map + scale
| Emission + Strength | Emission Color / Strength | Emission (HDR colour)
| Tiling / Offset | Mapping node | Tiling / Offset
# Colour spaces
Colour images (base colour, emission) are stored in sRGB and converted to linear light before lighting. Data images (roughness, metallic, normal maps) must not be converted: Blender calls this Non-Color, Unity unticks sRGB in the texture import settings. Blendity marks those slots Non-Color automatically.
# Mipmaps and filtering
Far-away surfaces cover many texels per pixel. Sampling only one texel then flickers (aliasing). Mipmaps store the image at half, quarter, ... resolution. The renderer picks the level from the UV derivatives, and trilinear filtering blends two levels.
> [FoCG] 11.3 Antialiasing Texture Lookups, 11.4 Applications of Texture Mapping, 11.5 Procedural 3D Textures
> [FoCG] 18.2 Color Spaces
> [GEA2] 11.3 Foundations of 3D Rendering (textures, materials)
# Materials as assets
In Unity a material is a file in the Project window that many objects share; change it once and they all change. Blendity works the same way: Assets > Create Material (or a slot's Save as Material Asset) writes a .mat file in Assets/Materials. Drag it onto an object, a face, a Hierarchy row or a slot; drag an image onto a texture field. Blender keeps materials as datablocks that objects link to, which is the same idea inside one .blend file.
@ blender/source/blender/nodes/shader/nodes/node_shader_bsdf_principled.cc
@ blender/intern/cycles/kernel/svm/checker.h, noise.h
# Getting textures in
Drag images onto the window: they're copied to Assets/Textures and, if an object is selected, assigned to its material. Drag an .obj or .fbx and its materials and textures come with it (OBJ uses the .mtl file; FBX is read with ufbx, a library Blender itself bundles).
# Find and assign a material
Open Window > Materials > Online. Choose ambientCG or Poly Haven and search for wood. Search sends your terms to ambientCG. Poly Haven filters its downloaded catalogue locally. Keep private names out of searches. On Poly Haven, choose Inspect Files. Pick an available PNG size and check the transfer size before you choose Download. Keep Source.txt with the maps.
Select a mesh with UVs. Check Slot 0 before you choose Assign to Selection. To change a different slot, drag the material tile to that slot in the Inspector. Undo reverses the assignment and keeps the local files.
Openverse images finds individual pictures. Inspect Files checks the original on Wikimedia Commons. Only matching CC0 PNGs can be saved here. Check the source page before reuse.
# How big is a tile?
In Textures > New try Kiln Brick, Glazed Subway, Awning Canvas, Ripple Silk, Basalt or Rose Quartz. Edit the first layer for the pattern and the second for grain.
A procedural texture knows its real size: Physical Size is the metres one tile covers (bricks 2 m, a wood floor 2 m). A material using it tiles by its inverse, so 2 m is Tiling 0.5: one tile every two metres whatever the object's size, as SketchUp's textures keep their size. Change Physical Size and every material in the scene using that texture follows, in one undo step. A material whose Tiling you set by hand keeps it: Blendity sees that it no longer matches the old size.
? A Bricks texture of Physical Size 2 m is changed to 4 m. What Tiling do the materials using it get? | 0.25: one tile every 4 metres.
! cmd:newtex BigBricks Bricks; create Cube; settex BigBricks PhysicalSize 4 | Make a brick texture and set its tile to 4 m (put it on the Cube from the Textures window to see it)
# What a texture holds while it is made
A procedural texture is evaluated into planes, one number (or three) per texel for each thing a layer can write: height, roughness, the mask the layers above fade by, the albedo, and three more - the cover a leaf card cuts out, Metallic and Emission. At 4096 x 4096 the old way kept all of them for every texel, 738 MB while a surface was being made, even when no layer wrote the last three. Since round 456 (task 0432) the cover, Metallic and Emission planes exist only when a layer writes or reads them (its Writes Metallic / Writes Emission boxes, a card's cover, a Math that reads Metallic): a stack without them holds 402 MB, and a plane nobody made reads as its default - cover 1, metallic 0, emission black. The finished images follow the same rule: a map switched off (Normal Map, Roughness Map, Height Map) or a Metallic or Emission output no layer wrote is one flat colour, so it is made when a material, the Textures window or an export asks for it - the same picture at the same size - and a surface that only gives an albedo holds one image, not six. Nothing you see changes; the memory a big surface needs does.
? A Bricks texture at 4096 x 4096 has no Metallic or Emission layer, and its Normal Map switch is off. Which of its six images does a material using only the albedo cause to be built, and what happens when something asks for the normal? | Only the albedo. The normal is a flat colour, so it is made at the albedo's size - the same picture as before - the first time something asks, and kept after that.
? Why does a plane that no layer wrote have to read as a default instead of simply not being asked for? | Layers further up the stack, the output images and the exports read every plane at every texel. A missing plane answers with what a made-but-untouched one holds (cover 1, metallic 0, emission black), so the picture is the same whether it was allocated or not.
! cmd:newtex LeanBricks Bricks; perf memory | Make a brick texture, then print each subsystem's bytes (a texture's planes count only what its layers write)
# Anime backgrounds: procedural textures
A background painter works in two or three flat tones with a line: the leaves are a lit tone, a shade tone and a dark
rim, the wall one tone with a patch of another and a crack or two, the clouds a white top over a flat blue-grey
underside. The Textures window's generators Leaves, Grass, Plaster, Window Grid, Roof Tiles, Sky Gradient, Clouds,
Rocks and Water draw that way (task 0150), each with its tones as colours, and the presets Anime Leaves, Anime
Grass, Anime Wall, Anime Windows, Anime Roof, Anime Sky, Anime Clouds, Anime Rock and Anime Water set one up with a
sensible tile size. The cards - leaves, grass, clouds - cover only their shapes: with the texture's Alpha From Cover
on, the albedo's alpha is that cover (stacked cards add up; Warp and Tile move it with the colour), and a Cutout
material shows holes between the leaves (a foliage card, a bush of three crossed quads, a cloud over the sky).
`animemat <preset>` on the console does it in one step: a new texture asset and a flat-toned Toon material (a Cutout
for a card) in the selected objects' first material slot; undo takes the material back and leaves the texture file,
as newtex's stays.
! cmd:create Quad; select Quad; animemat Anime Leaves | A leaf card: a Quad with the Anime Leaves texture cut out
! cmd:create Cube; select Cube; animemat Anime Windows | A building block with the Anime Windows texture
! cmd:newtex Sky Anime Sky | An anime sky texture (put it on a backdrop plane from the Textures window)
? Why do the anime generators avoid gradients? | A toon material steps the light into few tones; a texture with few tones keeps the picture flat and drawn, as the painter's would be.
# Terrain: grass on top, dirt on the slopes, snow up high
An axis material (Axis Mode: World) takes a Top, Side and Bottom material by how steep the surface is, projected
without UVs, so a cliff's top is grassy and its face dirt or rock. Axis High adds a material above a height (High
Start, faded over High Blend): snow on the peaks. Axis Noise makes those borders wander instead of following a
clean line, the way real ground does; Noise Scale is how far apart their bumps are.
# The anime look
Anime and cel shading draw light in a few flat tones with hard edges instead of a smooth gradient, a coloured
shadow side, a hard highlight and black lines round the shape. Blender gets it with Shader to RGB and a Color
Ramp (Goo Engine builds it in); Unity with a toon shader. In Blendity set a material's Shading Model to Toon (or
pick the Toon preset): Toon Bands sets how many lit tones, Threshold where light turns to shadow, Shadow Color the
dark side's tint, and a rim light can outline the silhouette from inside. Add an Outline component for the lines:
a slightly larger copy of the mesh, turned inside out, so only its rim shows round the object (the inverted
hull). Both show in the views, F12 renders on the CPU and GPU, and exports. The material's Toon fields sit in a
Toon drop-down of the Inspector (and the Axis Material ones in theirs), opened by its header. Select several
materials in the Materials window (Ctrl-click, Shift for a range) and a change reaches every one of them that has
the field: a Toon Threshold lands on the toon ones and leaves a PBR one alone, Shading Model converts them all; a
dash marks a field whose values differ, and +=0.1 moves each from its own value. The same with several objects
selected in the Scene (their materials in the same slot) or several .mat files in the Project window. Console:
matset ToonThreshold 0.4 on the selection. For the printed-page
look, a camera's Add Filter > Looks > Manga is one effect: greys (with flat Tones if you like), halftone dots, ink
lines and paper; Anime is one too: ink lines, a little saturation and a soft bloom. Each has its own few fields,
and the parts (Halftone, Line Art, Paper...) are still there as effects for stacks of your own. Line Art draws
creases where the surface turns more than an angle, so a cube's edges get lines and a smooth sphere only its
outline.
# Toon styles
Toon Style (the top of a material's Toon group) is a starting point: Classic is the two-tone with a soft rim; Guilty
Gear is Arc System Works' look - a hard two-tone, the key light alone banding the tones, no rim, the highlight only
where its map is painted; Soft Anime has three tones with Light Wrap (the light reaching round the form) and a rim on
the lit side; Painterly four soft tones under the sky's gradient; Manga a hard grey two-tone. Every field stays yours
afterwards. The painted controls come from the same studio practice: a Shadow Bias Map (white keeps a point lit,
black in shadow, grey neutral - under the chin, inside the hair), a Toon Specular Map (where the spot may show), a
Toon Rim Map, a Shade Map (the shadow side's own picture, as VRM's MToon paints it), and a Toon Ramp (the tones as an
image, made by the Textures window's Toon Ramp generator; MMD's toon images land here). Toon Hair Highlight turns the
spot into the band across the hair that anime draws. Toon Key Light Only keeps several lights from banding like a
disco ball: the brightest sun bands, the others fill smoothly. The GPU viewport draws the plain settings; a material
with painted maps or a hair highlight draws on the CPU.
! cmd:select Sphere; material Toon; toonstyle Guilty Gear | Give the Sphere the Guilty Gear toon style
! cmd:select Sphere; material Toon; toonstyle Soft Anime; matset ToonWrap 0.4 | The Soft Anime style with more light wrap
? Several lights on a toon character band its tones into a mess. Which field fixes it? | Toon Key Light Only: the brightest sun bands the tones, the other lights add smooth fill.
! cmd:select Sphere; material Toon; component Outline | Make the Sphere toon-shaded with an outline
! cmd:select Sphere; material Toon; matset ToonThreshold 0.4 | Set the toon threshold on the Sphere's materials from the console
# The 2D look: normals, the face shadow, inner lines, hold frames
A drawn character has no bumps: its face is one tone with a shadow that sweeps across as the light turns. Blendity gets
there four ways (task 0149). Custom normals: a mesh can carry its own shading normals (an FBX or glTF whose normals an
artist edited keeps them; the Smooth Normals modifier averages them over the surface so a nose stops casting its own
shading; the Normal Transfer modifier reads them off a proxy - a sphere round the head, Blender's Data Transfer
trick - which Rigging > Anime Face Normals adds, fitted to the Head group; its Ellipsoid entry fits the head's width, height
and depth, for a tall, narrow anime head). The face shadow map: a Toon material's
Face Shadow Map is read by the key light's angle round the head instead of N.L (HoYo's SDF faces); the Textures
window's Face Shadow generator makes the plain sweep to paint over. Inner lines and hatching: a Line Map multiplies
contour lines into the colour (or only into the shadow tones), a Hatch Map tiles strokes into the shadow. The Outline
component's Thickness Group paints the line's width, Distance Fade thins it far away, Min and Max Pixels keep it
constant on screen. And Hold: an Animation or Sequencer on 2s or 3s changes pose every second or third frame, as hand-drawn
animation is shot. An Animation's camera - or the rig carrying it - moves every frame even when the same clip animates
it, unless Hold the Camera is on (a Sequencer holds everything it plays); renders and the Animation window's Preview
hold the same frames, the ruler marks the frames a new pose is drawn on, and a key set between them goes on the drawn
frame.
! cmd:select Sphere; component SmoothNormalsModifier | Smooth the Sphere's shading normals
! cmd:select Sphere; facenormals | Add a head proxy and a Normal Transfer to the Sphere
! cmd:select Sphere; facenormals ellipsoid | The proxy fitted to the head's width, height and depth (a tall anime head)
! cmd:select Sphere; material Toon; component Outline; set Outline.DistanceFade 0.5 | A toon outline that thins with distance
? Why does a drawn face have one tone while a scanned one has many? | Its shading follows a smooth shape (a ball), not its bumps: smoothed or transferred normals give the model the same.
? What does Hold 2s do to the camera? | Nothing: the characters change pose every other frame, the camera moves every frame - even when the same clip animates it, unless you tick Hold the Camera.
# Baking textures for other programs
Procedural textures, axis materials and Box mapping are computed by Blendity's shaders; another program only understands images on UVs. Object > Bake Textures lays the object out on new UVs (Smart UV Project and Pack Islands, as the lightmapper does) and evaluates its materials at every texel into four images: albedo, roughness, metallic and a normal map. Blender does the same with Cycles' Bake panel, Unity users with Substance's baker. The export option Bake Textures does it on copies for OBJ, FBX and glTF, leaving the scene alone.
? Why can't a Mirror modifier be baked in place? | The images go on the base mesh's UVs, and the mirrored half shares them: it would repeat the base's images. Apply the modifier first, or export with Bake Textures, which bakes what it exports.
? Why is a normal map stored as Non-Color? | Its RGB values are vector components, not colours. Converting them from sRGB would bend every normal.
! cmd:select Sphere; texture colorgrid | Put a Color Grid texture on the Sphere
)", "textures"},
    {"Render Engines", "Rasterized (EEVEE-like) vs Path Traced (Cycles-like)", R"(
Blender has two main engines: EEVEE rasterizes triangles in real time; Cycles traces light paths and converges to a physically based image. Unity's equivalents are the URP/HDRP rasterizer and HDRP's path tracer. Blendity has both, running on the CPU.
| Scene view mode | Blendity | Blender | Unity
| Wireframe | edges only | Wireframe shading | Wireframe draw mode
| Solid | Gouraud, no materials | Solid shading | Shaded (unlit-ish)
| Shaded | deferred PBR + shadows + environment | Material Preview / EEVEE | Shaded (URP)
| (path tracing) | F12, the Render window, a Rendered Camera Preview | Rendered (Cycles) | HDRP Path Tracing
# Deferred shading with a visibility buffer
The rasterizer first stores, per pixel, which object and triangle is visible. A second pass shades each pixel exactly once from that buffer, so overdraw costs nothing in shading. Sun shadows come from a shadow map: the scene's depth seen from the light. A point is in shadow if something sits closer to the light. The 3x3 PCF filter softens the edge.
> [GEA2] 11.4 Programming the 3D Graphics Pipeline, 12.5 Lighting with Triangle Rasterization
# Path tracing
For each pixel, random rays bounce through the scene. At every hit the tracer samples a light directly (next-event estimation) and picks one new direction from the material (GGX for reflections, cosine for diffuse), combining both with multiple importance sampling. Each extra sample reduces noise by 1/sqrt(N). A denoiser filters what's left using albedo, normals and depth.
Rays are tested against a two-level BVH: one tree per unique mesh in object space, shared by every copy, plus a small tree over the objects. Moving an object only rebuilds the small tree, which is how Cycles handles instancing.
> [FoCG] 4 Ray Tracing, 12.3 Spatial Data Structures, 13.3 Monte Carlo Integration, 14.10 Monte Carlo Ray Tracing
> [GEA2] 12.3 The Rendering Equation, 12.6 Lighting with Stochastic Ray Tracing
@ blender/source/blender/draw/engines/eevee
@ blender/intern/cycles/kernel/integrator
@ blender/intern/cycles/bvh
# Final renders
F12 renders the Main Camera at the resolution in the Render window (F11), using the engine chosen there. Save Render writes PNG, JPEG or Radiance HDR to Renders/.
? Why does the path-traced view start noisy and get cleaner? | Each pixel is a Monte Carlo estimate. The error falls as 1/sqrt(samples), so 4x the samples halves the noise.
! cmd:shading shaded | Switch the Scene view to Shaded
! cmd:camerapreview rendered | Path trace the selected camera's preview
! cmd:render; window Render | Render the Main Camera (F12)
# Rendering an animation to video
Render Animation (File menu, the Render window, or Ctrl+F12, Blender's key) renders every frame of the scene's sequence - or, without one, the selected object's clip - through the same render as F12, one frame after another: Renders/<scene>_animation_<time>/0001.png, 0002.png... Numbered images are what film studios keep, because a crash at frame 900 loses one frame, not the whole file. Then Blendity makes an MP4 (H.264) next to the frames with FFmpeg's libraries, the same FFmpeg Blender ships and encodes its movies with, built in. (A build made without Blender's libraries runs an ffmpeg program instead, from the PATH or the console's renderanim ffmpeg, or leaves the frames for Blender's Video Sequencer or DaVinci Resolve.) Each frame takes the render's own settings, so a path-traced animation takes its samples on every frame: the rasterizer is the quick way to check timing first.
? Why render numbered PNGs rather than straight to an MP4? | A video file is useless until it is finished, and its compression is lossy; frames survive a crash, can be re-rendered one at a time and keep full quality for editing.
! cmd:engine raster; renderanim 0 30 24 | Render 31 frames of the scene's sequence (or the selected clip) at 24 fps with the rasterizer
# MoonRay, an optional third engine
MoonRay is DreamWorks' production renderer, made open source in 2023 (Apache-2.0). It is a separate program: Blendity offers to download it the first time you start it, and Edit > Preferences > Renderers installs or removes it any time. MoonRay builds on Linux and macOS only, so on Windows it runs inside WSL, the Linux that Windows can run beside itself. With Render Engine set to MoonRay, F12 writes the scene in MoonRay's own scene language (RDLA): your meshes with their modifiers applied, Principled materials as MoonRay's DwaBaseMaterial, the four light kinds, the world as an environment light and the camera. MoonRay renders it, and Blendity shows the image through its own view transform and exposure. Previews keep using the path tracer. Some things are Blendity's own and aren't sent: toon shading, camera filters, procedural textures and alpha clipping; the log names what was left out. MoonRay's lights fade physically, so a point light that Blendity fades by its Range is matched in brightness at one metre.
! cmd:moonray status | Is MoonRay installed, and where?
! cmd:engine moonray; render; window Render | Render the Main Camera in MoonRay (the path tracer renders it when MoonRay isn't installed)
? Why does Blendity run MoonRay as a separate program instead of building it in? | MoonRay needs a dozen libraries Blender doesn't ship, builds only on Linux and macOS, and is large. As its own program it stays optional: nothing changes for anyone who doesn't download it.
? A point light looks brighter near the floor in MoonRay than in the path tracer. Why? | MoonRay's lights fall off physically, with the square of the distance; Blendity's follow Unity's Range curve. The two are matched at one metre, so closer surfaces get more light in MoonRay.
)", "engines"},
    {"Light, Sky and Tone Mapping", "World settings, HDRIs and view transforms", R"(
Everything not covered by a light comes from the environment: Blender's World, Unity's Lighting window (Environment). Blendity's World settings live in the Render window.
| Source | Blendity | Blender | Unity
| Gradient | Sky / Equator / Ground colours | (a colour ramp on the World) | Environment Lighting: Gradient
| Physical sky | Hosek-Wilkie, follows the sun | Sky Texture (Hosek / Wilkie) | Procedural Skybox
| Image | HDRI (.hdr), drop one with nothing selected | Environment Texture | Skybox/Cubemap or Panoramic
| Flat colour | Color | World colour | Environment Lighting: Color
# Image-based lighting
An HDRI stores real light levels, far above 1.0. Diffuse lighting needs the HDRI blurred over a hemisphere. Blendity projects it onto 9 spherical harmonics, which capture that blur in 27 numbers. Shiny reflections use pre-blurred mip levels chosen by roughness.
In the Lighting window, choose Environment > Source > HDRI. The image picker also offers UV Grid and Color Grid. These generated images travel with the scene. You can also pick an output from a project procedural texture. Editing that texture updates the World, including when a surface finishes evaluating. Adjust Rotation to see how their orientation changes the background and reflections.
# Tone mapping
Scene light is unbounded but a screen shows 0 to 1. A view transform compresses highlights instead of clipping them: Standard clips, Filmic (Blender's former default) rolls off softly, ACES is the film-industry curve Unity also offers in post-processing. Exposure scales light before that, in stops (each +1 doubles brightness).
> [FoCG] 20 Tone Reproduction (20.2 Dynamic Range, 20.9 Sigmoids)
> [FoCG] 5.3 Ambient Illumination
> [GEA2] 12.2 Radiometry and the Theory of Light Transport, 12.7 Post-Processing
> Hosek & Wilkie (2012) An Analytic Model for Full Spectral Sky-Dome Radiance. SIGGRAPH.
@ blender/intern/sky/source/sky_hosek.cpp  (bundled with Blendity in extern/sky)
@ blender/source/blender/imbuf/intern/colormanagement.cc
? Why render in linear light and tone map at the end? | Light adds linearly. Doing the lighting maths in sRGB values gives wrong falloff and blending; the curve is only for display.
! cmd:world sky; shading shaded | Use the physical sky
! cmd:world gradient | Back to the gradient
# The sky's sun lights the scene (Blender 5.3)
The physical sky has a sun, and since round 542 it lights the scene when no Directional Light does, as Blender 5.3's EEVEE now lights from the Sky texture's sun disc. It is one directional light toward the sky's sun, in the same light list the Scene view and the path tracer take, so both show it alike. Its colour is the sun's light after its way through the air: white at noon, dimmer and redder toward the horizon, gone below it, and dimmer in a hazier sky (Turbidity). World > Sky > Sun Lights Scene turns it off - the look before 5.3, the sky's ambient alone - and Sun Intensity scales it, 1 being the clear noon sun the sky's ambient is made for. A Directional Light in the scene is the sun either way: the sky's own is then not added, so there are never two suns.
@ blender/source/blender/draw/engines/eevee/shaders/eevee_lightprobe_sphere_bake.bsl.hh  (sun_extraction)
@ blender/intern/sky/source/sky_multiple_scattering.cpp  (the sun's light through the atmosphere, bundled in extern/sky)
? You delete the scene's Directional Light while the world is the physical sky. Does the scene go dark? | No: the sky's own sun lights it, toward where the sky draws it. With Sun Lights Scene off, only the sky's ambient light remains.
? Your scene has a Directional Light and a Sky world, and you turn Sun Lights Scene off. What changes? | Nothing: the Directional Light is the sun, and the sky adds no sun of its own while one is there.
? Why is the sun redder and weaker near the horizon? | Its light crosses much more air there, and the air scatters blue light away more than red - the same reason sunsets are orange.
! cmd:select Directional Light; delete; world sky; shading shaded | The physical sky alone: delete the Directional Light (Ctrl+Z brings it back) and the sky's sun lights the scene
! cmd:set World.SunLightsScene false | Sun Lights Scene off: the look before Blender 5.3, the sky's ambient alone
! cmd:set World.SunLightsScene true; set World.SunIntensity 2 | The sky's sun back, twice as strong
! cmd:set World.SunElevation 15; set World.SunRotation 90 | Place the sun 15 degrees above the positive X horizon. An enabled Directional Light takes precedence over both angles.
)", "lighting"},
    {"Editing: Develop a Render", "Exposure, white balance, curves and crops without touching the file", R"(
# Developing a picture
A render rarely leaves as it came out: a little more light, a warmer white, a curve that lifts the shadows, a crop. Window > Editing (or the Editing layout) does that last pass inside Blendity. Open the Render window's last render with Render, or any image with Open... (or drop it on the window). Add Adjustment puts a step on the stack; the stack runs top to bottom, and every step can be turned off with its box, moved with ^ and v, or removed. Before / After draws a line across the picture: the source on its left, the result on its right; drag it.
The source is never changed. Save writes the stack as an .edit file beside the image (a few lines of text), and opening that file brings back the picture with every step; Export writes the result as PNG or JPEG, or as EXR / HDR with the light kept. A render opens with its light, not its 8-bit picture, and is shown through the render's own view transform, so nothing is clipped before you grade it.
| Lightroom / Photoshop | Blendity's Editing | Blender
| Basic: Exposure, Contrast | Exposure, Contrast | Compositor: Exposure, Bright/Contrast
| Highlights, Shadows, Whites, Blacks | the same | (none: RGB Curves by hand)
| White Balance: Temp, Tint | Temperature / Tint | Color Balance (white point)
| Presence: Clarity, Dehaze, Vibrance, Saturation | the same | (none)
| Tone Curve, HSL / Color | Tone Curve, HSL | RGB Curves, Hue Correct
| Detail: Sharpening, Noise Reduction | Sharpen, Noise Reduction | Filter, Denoise
| Crop, Straighten, Rotate | Crop / Straighten, Flip / Rotate | (the render's border)
# Why in linear light
Every step works on light, not on 8-bit pixels: +1 of Exposure doubles the light, as opening the lens one stop does, and a white balance scales the light of each colour as a camera's does (a Bradford adaptation, the method colour scientists use). The tone controls - Highlights, Shadows, Whites, Blacks, the Tone Curve and HSL - look at the pixel on the display's scale, where "the bright half" means what you see as bright, as Lightroom's do. The same formulas run in the camera filters' Color Grading and Vignette, so a look means the same in both.
? You raise Exposure by +1. What happens to a pixel's light? | It doubles: one stop. A mid-grey of 0.18 becomes 0.36, on the light's scale rather than the screen's.
? You crop the picture and export it, then open the source image in another program. Is it cropped? | No. The source is never written: the crop is a step in the stack, saved in the .edit file beside the image, and the export is a new file.
? You move the Vignette slider at the bottom of a long stack. Does Blendity redo every step? | No. Each step's result is kept, and a change reruns the stack only from the step that changed - here just the vignette.
? You develop a 4K render in a window 1500 pixels wide. How many pixels does a slider work on? | The window's preview, about 1500 pixels across, as Lightroom's previews: the full 4K picture is worked out when you export, apply it to a texture, or zoom in past the preview.
! cmd:window Editing; develop open render | Open the last render in the Editing tab (render with F12 first)
! cmd:develop preset Film | Apply the Film preset
! cmd:develop split on | Compare before and after
# Masks: one part of the picture
Under each adjustment, Add Mask limits it to part of the picture, as Lightroom's masking panel does: a Linear Gradient (full at its first point, none at its second - a sky darkened toward the top), a Radial Gradient (a face brightened, its edge feathered), a Luminance Range (only the shadows, or only the highlights), a Color Range (only the blues), or a Brush you paint with the mouse or a pen. Parts combine in order: Add takes either, Subtract takes the part away, Intersect keeps only where both are; each can be inverted. Select a part to drag its handles on the picture; Show tints where the adjustment acts in red. Blender's compositor does the same with a mask node into a Mix node's factor.
? A radial mask covers the face, and the adjustment is Exposure +1. What happens to the sky outside the circle? | Nothing: outside the mask the weight is 0, so those pixels come out exactly as they went in.
? You want to brighten the shadows except in the sky. Which parts? | A Luminance Range on the shadows, then a Linear Gradient over the sky set to Subtract.
! cmd:develop mask 0 add radial 0.5 0.45 0.25 0.3 0.5; develop mask show on | Mask the first adjustment to a circle (open a picture and add one first)
# Textures and the camera
Textures window > Edit opens a texture's colour in the Editing tab. Apply to Texture puts the result back as an Image layer on top of the texture's stack, writing only the colour: the bricks or the noise underneath stay procedural, and turning the layer off shows the texture without the edit. Opening it again starts from the colour under the layer, with the same adjustments, so you keep refining one edit instead of stacking edits.
Use as Camera Look gives the Main Camera the stack's look as camera filters, so the Game view and every F12 render carry it while the scene moves: Exposure, Contrast and Saturation exactly, white balance and the Tone Curve closely, Vignette and Sharpen as their own filters. What a camera filter can't do (Highlights, Clarity, HSL, masked steps) is named in the Console and left out. Unity calls this a post-processing volume; Blender, the compositor.
? You apply an edit to a brick texture, then change the bricks' rows. Does the edit stay? | The edit's layer stays on top, but it holds the picture made from the old bricks. Edit the texture again (it opens the new bricks' colour with your adjustments) and Apply.
? Your stack has Exposure, Clarity and a masked Shadows. What does Use as Camera Look give the camera? | A Color Grading with the exposure. Clarity and the masked Shadows are left out and named in the Console.
! cmd:develop look | Give the Main Camera this stack's look
)", "develop"},
    {"Baked and Realtime Lighting", "Lightmaps, light modes, probe volumes and voxel GI", R"(
Light that bounces between surfaces is either baked ahead of time with the path tracer, or computed live by Realtime GI. Baked light costs about 1 ms a frame to show; live GI costs time whenever a view re-renders. The Lighting window (Window > Rendering > Lighting) holds both, as in Unity.
| Piece | Blendity | Unity | Blender
| Static objects | MeshRenderer > Contribute GI | Contribute Global Illumination | (none: Cycles traces everything)
| Light mode | Light > Mode: Realtime, Mixed, Baked (exists only through the bake) | Light > Mode | (none)
| Bake | Lighting > Generate Lighting | Generate Lighting | Bake (Cycles: Render > Bake)
| Moving objects | Probe Volume component | Adaptive Probe Volumes | Light Probe Volume (EEVEE)
| Live bounce | Realtime GI (voxel based) | Realtime GI (Enlighten) | (EEVEE: screen-space GI)
# A scene that doesn't lag
Tick Contribute GI on everything that never moves, make the sun Mixed (or Baked) and press Generate Lighting. A Probe Volume lights moving objects from the bake. Lighting Updates: Manual (the default) keeps the lighting as it was while you move things: press Update Lighting (Ctrl+Shift+L) when you want Realtime GI to catch up, and turn on Preview Lighting for a rough bake each time you stop (like Bakery's Realtime Preview). Automatic follows every change live instead.
# Baked emission: a small lamp without blocks
An emissive object is a light in a bake, not just a bright surface: each texel samples the emitter's surface directly (task 0157), one point a ray, the way the path tracer samples lights, and the hemisphere rays that happen to hit it are weighted down so nothing counts twice. Before, a 10 cm lamp was found only by chance - one hemisphere ray in sixty - and the floor under it came out as a scatter of blocks. Preview Lighting bakes at half the density now, with 32 rays first; a small emitter's glow shows its shape at 80 texels per metre.
? A tiny bright bulb lit the floor in blocks. What changed? | The texel samples the bulb's surface directly instead of waiting for a hemisphere ray to hit it; the two estimates are weighted so the light isn't counted twice.
? The glow under a small lamp looks soft but coarse. Which setting? | Lightmap Resolution: 80 texels per metre shows a small emitter's shape; 40 is Unity's default for the room.
# Check the light reaching the floor
Put a panel over a neutral floor in a dark room. Set Emission, Emission Strength and Emission Map on the panel. Mark both meshes Contribute GI, enable Baked Global Illumination and choose Preview Lighting. Move the panel farther away and compare the patch of light on the floor. Choose Generate Lighting to keep the maps.
# Realtime lightmaps, and why GI can look blocky
Contribute GI objects get realtime lightmaps (Realtime Resolution, 2 texels per metre as in Unity): voxel GI lights them a slice at a time when the lighting changes, so moving the camera traces nothing and they look the same from any distance. Other objects are traced at a quarter (or half) of the screen's pixels and smoothed; zoomed out, an object is only a few of those cells tall, so they can look blocky. Contribute GI or GI Resolution = Half fixes that; a bake has no blocks at all.
> Thiedemann, Henrich, Grosch & Müller (2011) Voxel-based Global Illumination. I3D.
> [GEA2] 12.6 Lighting with Stochastic Ray Tracing
@ blender/source/blender/draw/engines/eevee  (light probes)
? Why can't a moving object have a lightmap? | A lightmap stores light for one place. Once the object moves, the light it stored belongs somewhere else; probes store light in space instead, so anything can read it wherever it goes.
! cmd:window Lighting | Open the Lighting window
! cmd:select Plane; set MeshRenderer.ContributeGI true | Make the Plane static (Contribute GI)
! cmd:bake start | Generate Lighting
! cmd:set Lighting.RealtimeGI true; set Lighting.GIResolution 0 | Realtime GI at Half resolution
! cmd:lighting update | Update Lighting (Ctrl+Shift+L)
! cmd:lighting preview on | Preview Lighting: a rough bake when you stop
# How good is the bake? (measured against Unity)
A Unity scene brings its bake settings with it: the import reads its Lighting Settings asset (texels per metre, samples, bounces, padding) into the Lighting window and names in its notes what Blendity doesn't bake yet (Subtractive and Shadowmask, ambient occlusion, Unity's denoiser). Generate Lighting writes how long each part took to the log. On SideRail, Blendity's own bake missed the comparison's target on three of four views where Unity's lightmaps passed: the baked lamps' pools of light came out dim and chart edges show as thin lines. The filter (Denoise) smooths a quick bake but blurs a long one: at 64 indirect samples it lowers the error from 0.051 to 0.033, at 1024 it raises it from 0.017 to 0.031. Round 423 replaced it with the denoiser of the next section. By the end of Pass 17 (round 434) the same bake lands its light where Unity's does and as bright - within 4 of 255 on average at three of SideRail's four views, in 85 seconds instead of 686 - but its fine detail still differs (the structure score 0.75-0.88 where the target is 0.90): the sections below are what closed the gap, and docs/PERFORMANCE.md lists what is left. Pass 18 (round 446) added the rest of Unity's bake features - glowing materials as lights, charts per UV island with stitched seams, the sky and many lamps sampled by importance, L2 probes, Shadowmask and Subtractive - and shorter, Unity-like directional lightmaps, which raised the floor view's structure score from 0.75 to 0.77; the others stayed where they were, so the remaining gap is not a missing feature. Pass 19 found it (round 459): the lights. SideRail's Unity project asks for linear light intensity, and Blendity had read every Unity light in gamma, so a lamp of intensity 2 shone 4.6. Compared page by page with Unity's lightmaps, the side tunnel carried 4.9 times Unity's light; read right (round 459) it carries 2.3 times, the pages' average difference fell from 20.5 to 10.1, and for the first time every one of the four views is within 4 of 255 on average. The structure score is under the 0.90 target at three of them (0.79-0.84; ahead 0.93), still above Pass 18's (0.77-0.88) but below its 0.88-0.90 just before the fix, so the target is still missed - now on structure, not brightness - and the bounce is still too strong with Unity's own Indirect Multipliers.
? Round 459 brought the average difference under 4 at every view, yet the structure score at three of them fell from its value just before. How can both be true? | The average difference averages brightness over the whole picture, and the correction fixed that average. But it changed the lamps by different factors (an intensity of 2 had shone 4.6, one of 5 had shone 34.5), which moves where light and shadow fall relative to each other, and the structure score reads exactly that. Why it dropped is still open.
? Pass 18 added Shadowmask, yet SideRail's comparison with Unity didn't change at all. Why? | SideRail has no Mixed lights - its lamps are Baked and its sun Realtime - and the Lighting Mode only decides what a bake keeps of Mixed lights.
? Your bake's brightness matches Unity's screenshot but it still looks different up close. Which number says so, and what is usually behind it? | The structure score (SSIM) rather than the average difference (MAE): it compares edges and texture. Behind it are the fine parts of the bake - how strongly directional lightmaps tilt the light, seams between charts, glowing signs - not the overall light level.
? You raised Indirect Samples to 1024 and the bake still looks smeared. What else to try? | Since round 423, nothing: the filter takes only the noisy light and follows the sample count. Before it, turning Denoise off helped a long bake.
! cmd:set Lighting.Denoise false | Turn the filter off for a long bake
# The bake's denoiser: the noisy light only
A bake's light has two parts. The direct light from Baked lights is computed exactly at each texel, and only its shadow edges are sampled. The indirect light - what bounces off walls and comes from the sky, and what glowing objects send - is a sum of random rays, and is noisy. Denoise (on by default) filters the second part only: OIDN's lightmap filter when the build's OIDN has it, otherwise an edge-avoiding filter that blurs within a chart only, never across a sharp crease or between objects, and less the more samples you bake. The direct light gets a light pass that moves its shadow edges by less than a texel. The log's Generate Lighting phases line says which filter ran. Indirect Samples defaults to 512, Unity's default. Preview Lighting always uses the edge-avoiding filter, so the editor never waits on OIDN.
? A quick bake at 64 Indirect Samples looks blotchy, and at 1024 it takes minutes. Where does the filter help most? | At few samples: it takes the room's error from 0.051 to 0.023 at 64 samples, and from 0.017 to 0.017 at 1024 - it no longer blurs a long bake, it just has less noise to remove.
! cmd:set Lighting.IndirectSamples 64; bake | Bake quickly at 64 indirect samples and look at the filter's work
# Soft baked shadows: a light's size
A real bulb isn't a point and the sun isn't a dot, so their shadows are sharp right under what casts them and soften farther away. A Baked light's Baked Shadow Radius (point and spot lights, in metres) and Baked Shadow Angle (directional lights, in degrees) give it that size in the bake, as Unity's fields of the same names do (with Soft Shadows, as in Unity), and a Unity scene brings them with it. The bake sends Direct Samples shadow rays over the light's ball or disc instead of one ray to its centre; the share that gets through is the texel's light. 0 keeps the shadow sharp, and area lights are soft by their own size. A light with No Shadows casts no baked shadow at all.
? A lamp's baked shadow under a table is razor-sharp, and a photo of the room shows it soft. What do you change? | The lamp's Baked Shadow Radius - the bulb's size, a few centimetres for a bare bulb, more for a shade - then Generate Lighting again; raise Direct Samples if the soft edge looks grainy.
! cmd:create Point Light; set Light.Mode 2; set Light.BakedShadowRadius 0.3; bake | Bake a point light with a 30 cm radius
# Shaping a lamp's baked light: see-through surfaces
Baked light goes through a see-through material by its alpha, as Unity's lightmapper lets it through: a Transparent surface of alpha 0.25 passes three quarters of the light, an opaque one none. World makers use this to shape a lamp - a small sphere round the bulb with a see-through texture, light where it's clear and none where it's solid, like an IES profile. Unity can make a texture's alpha from its grey (its import setting Alpha Source: From Gray Scale), and Blendity reads that setting from the texture's Unity .meta, so a profile drawn in black and white works here too. Baked and Mixed point and spot lights fall off in the bake as Unity's built-in pipeline bakes them - 1 / (1 + 25 (d / Range)^2), fading to nothing at Range - so a baked pool of light matches Unity's.
? A lamp sits inside a glass globe and its baked light comes out black. What do you check? | The globe's material: Opaque blocks the bake's light, so set its Surface to Transparent with an alpha below 1 (Glass blocks direct light too: its light comes through paths). With a Unity texture, check its Alpha Source.
! cmd:create Point Light; set Light.Mode 2; set Light.Range 3; bake | Bake a point light with a 3 m Range and see its pool fade as Unity bakes it
# Directional lightmaps: bumps under baked light
A lightmap holds how much light reached each texel, not where it came from - so a normal map's bricks and grooves went flat wherever the light was baked. With Directional Mode (Lighting settings; Directional is the default, as in Unity), the bake also keeps each texel's main light direction on a second page, and the views tilt the baked light by the normal map: a bump facing the light gets more, one facing away less, as Unity's directional lightmaps do. A surface without a normal map looks exactly as without directions. Non-Directional saves the second page's memory when nothing is bumpy.
? Brick walls look flat in the baked corridor but bumpy where a realtime light hits them. What do you check? | Directional Mode in the Lighting settings: on Non-Directional the baked light has no direction for the normal map to catch. Set it to Directional and Generate Lighting again.
! cmd:set Lighting.DirectionalMode 1; bake | Bake with directions
? Why does a floor lit only by bounced light show its bumps less than one under a lamp? | Only the direct light from lamps and the sun gives the baked light a direction, as in Unity: light bounced from everywhere has none, so there is nothing for the bumps to lean toward.
# How strongly the baked light leans: the direction's length
A direction page holds more than which way the light came from: its length says how much the bumps lean. Round 438 matched it to Unity's own direction maps. On SideRail, the share of each texel's light that came from one lamp or the sun had a median of 0.744, while Unity's maps had a median length of 0.117 - Unity keeps a direction short unless one light clearly dominates. Blendity now saves the share raised to the power 7.25 (0.744 becomes 0.117, and 0.949, the 90th percentile, becomes 0.684 against Unity's 0.715). A wall right under a lamp still shows its bricks strongly; a corridor lit half by bounced light shows them faintly, as in Unity, instead of about six times too strongly.
? Two texels: one lit only by a lamp, one where the lamp gives 74 % of the light and bounces the rest. How long are their saved directions? | The first stays at full length (1 raised to any power is 1). The second is 0.744 raised to 7.25, about 0.12 - it leans only a little, as Unity's maps do where a lamp doesn't dominate.
! cmd:set Lighting.DirectionalMode 1; bake | Bake with directions, then compare a bumpy wall under a lamp with one in bounced light
# Refresh one room
Create a Light > Reflection Probe at the capture point and fit its box to the room. Enable Baked Global Illumination and mark at least one mesh Contribute GI. Outside Play, select the enabled probe and choose Refresh This Probe. Inspect the six faces and save the scene. Refresh after moving furniture even if the capture settings still match.
# Preview a flat mirror
Create a Light > Planar Reflection. Rotate the supplied plane 90 degrees about X for a wall mirror. Lower Reflection Strength for a polished floor. Move the camera in a deferred Scene or Game view. Each view previews up to two planes on the CPU. Final renders and Live Link omit this preview pass.
# Reflection probes: rough metal blurs as in Unity
A reflection probe's picture of the room is stored with blurrier copies beside it, one per roughness step. Each copy is the reflection a surface of that roughness would see - a GGX highlight lobe wide, the shape Unity's and Blender's shaders use - not just a smaller image, and Blendity reads them by roughness exactly as Unity does (rough 0.5 picks the fourth copy). So polished metal shows a sharp room, brushed metal a soft one, and the same material looks the same here and in VRChat.
? A polished floor reflects the room sharply but a rough wall's reflection looks blocky. What is it reading? | A blurrier copy of the probe chosen by its roughness. Each copy is a GGX lobe's blur at that roughness; a blocky look means the probe's Resolution is low for the room - raise it on the Reflection Probe and Generate Lighting again.
! cmd:create Cube; component ReflectionProbe; bake | Give an object a reflection probe and bake its blurred copies
# Texels inside geometry, and where the bake runs
Where a box stands in a floor, some of the floor's lightmap texels lie inside the box. Their rays see the inside of the box - back faces - and before round 430 that darkness bled out through the filter as a dark line along the contact. Now, as Unity's Backface Tolerance does, a texel whose rays mostly meet back faces is left out and filled from its neighbours outside. Single-sided geometry (a card, a leaf) seen from behind counts as back faces too - as in Unity, unless its material is Double Sided; lower Backface Tolerance in the Lighting settings if surfaces under such geometry look flat. The Lighting settings' Lightmapper chooses where the bounced light is gathered: the card (GPU) is several times faster; a Unity scene brings the choice it was baked with.
? A crate placed into the floor has a dark outline in the baked light around it. What removes it? | Generate Lighting again: the floor's texels under the crate are now found to be inside geometry and filled from outside, so the line doesn't bleed out.
! cmd:set Lighting.Lightmapper 2; bake | Gather the bounced light on the card
? A shiny floor in a dark corner reflects the brightly lit room behind you. What does Filamented do about it? | Its Exposure Occlusion: reflections fade where the floor's own baked light is darker than that value, since a dark corner can't see the bright room. A Filamented material from Unity keeps it (0.2 by default); raise it to dim reflections in more of the shade.
# Glowing signs in the bake: emitters
An exit sign or a neon strip lights its surroundings in Unity's bake when its material says so. Round 439 made Blendity's bake pick such surfaces as lights: an Unlit material sends its own colour (it shows that colour whatever lights it, so its light counts), and an emissive one its emission, an emission map counting by its average brightness rather than as white. The bake then aims some of each texel's rays straight at them, so a small bright sign lights the floor smoothly instead of in speckles where a random ray happened to hit it - on a test floor under a small sign, the error at 16 samples fell from 0.020 to 0.0003. A Unity material's Global Illumination setting decides whether its emission is baked at all, as in Unity: Baked does, Realtime and None don't.
? A Unity scene's neon sign lights the floor in Blendity's bake but not in Unity's. What is the first thing to check? | The sign material's Global Illumination setting in Unity. Only Baked puts its emission into the lightmaps; Realtime and None leave it out, and Blendity's bake now reads that setting from the material.
! cmd:bake | Bake a scene with a glowing sign or an unlit panel: it lights what is near it
# Seams in the lightmap, and packing it tighter
A lightmap is cut into charts - flat pieces of the surface laid out on the page - and where two charts meet on the model, their texels were baked separately, so the light can step from one side of the seam to the other. Round 440 added Unity's Stitch Seams: wherever a smooth surface is cut, the texels on both sides at the same point are pulled toward each other until the step is gone (on a test sphere it fell from 1.85 % to 0.24 %). A cube's edges are left alone: a hard corner is meant to be lit differently on each side. Each UV island is now also packed on its own across the page, instead of every object taking a whole square, so small islands fill the gaps between big ones.
? A baked sphere shows a thin line where its lightmap chart was cut. What smooths it in the bake, and why does it leave a cube's corners alone? | Stitch Seams, always on in the bake. It blends the texels across seams on smooth surfaces only: a cube's corner is a hard edge whose two faces really are lit differently.
! cmd:bake | Bake, then look along a smooth curved surface for chart seams
# Bright skies and many lamps: where the bake aims its rays
Sending rays in random directions is wasteful when nearly all the light comes from one small place - the sun's patch in an HDRI sky, or the two lamps nearest a texel out of seventy. Round 441 taught the bake to aim. The sky is mapped by brightness, and rays go toward its bright parts more often, each counted for less, so the average stays the same while the noise falls: a floor under a sky with one bright patch had about 40 times less error at 16 samples. With more than 8 lamps, each texel estimates every lamp's light and traces shadow rays to the bright ones, picking the faint ones only now and then and counting them for more when it does - the same light on average from about a fifth of the shadow rays in a 40-lamp hall.
? A bake picks a faint, far lamp only one time in ten. Why is the floor not darker for it? | Each time it is picked, its light counts ten times. On average it adds exactly its share - only a little noise, which the filter smooths.
! cmd:bake | Bake under a sky or HDRI: its bright parts are sampled directly
# Mixed lights: Baked Indirect, Shadowmask, Subtractive
A Mixed light is half realtime, half baked, and the Lighting Mode says which half is which (Unity's setting of the same name, read from a Unity scene). Baked Indirect bakes only its bounced light: the light itself and its shadows stay realtime. Shadowmask also bakes its shadows from the static scene into a mask beside the lightmap - so a lamp's shadow shows even where the views cast no realtime shadow for it - while the light stays realtime and can still be dimmed or recoloured. Subtractive bakes its direct light into the lightmaps too: cheapest to draw, but moving the light or changing its colour needs a new bake; moving objects still get its light in realtime. Blendity's mask holds four lights, Unity's count - a fifth Mixed light is baked as a Baked light.
> docs/tasks/0420-shadowmask-and-subtractive.md: Built
? A Mixed lamp in your world casts no shadow from the furniture in the Scene view. Which Lighting Mode gives it one without making it fully Baked? | Shadowmask: its shadows from the static furniture are baked into a mask, while the lamp's light stays realtime.
? You change a Mixed light's colour after a Subtractive bake and the lightmapped walls keep the old colour. Why? | Subtractive baked that light's direct light into the lightmaps; only moving objects get it in realtime. Bake again, or use Shadowmask or Baked Indirect.
! cmd:set Lighting.LightingMode 1; bake | Shadowmask, then bake: Mixed lights' shadows from static objects go into the mask
# Where the error lives: probes from the lit scene, and the comparison's diagnostics
Unity bakes a reflection probe by photographing the finished, lightmapped room. Blendity used to path-trace the bare geometry instead, so a probe could show a room lit a little differently from the lightmaps around it. Since round 451, when Generate Lighting has just baked lightmaps, each probe looks up what it sees in them: a static surface shows its lightmap times its colour, plus the light of lamps the lightmaps don't hold (Realtime and Mixed ones) and its glow; moving objects and the sky are path-traced as before, and without lightmaps nothing changes. The capture shows a surface's diffuse light and glow only, not its own reflections, so a lightmapped metal surface shows black in the probe. To find which part of a bake misses Unity's picture, the comparison tool (tools/unity_compare.py) now draws a map of where the structure score is low beside each view, renders each view again with one part of Blendity's lighting turned off at a time (realtime lights, baked light, probes, reflections), and compares Blendity's lightmaps with Unity's object by object, worst first.
> docs/tasks/0427-where-the-stations-error-lives.md: Built
? A metal railing reflects a slightly brighter room than the lightmapped walls around it show. What did round 451 change about that? | The reflection probe is now captured from the baked lightmaps, as Unity does it, instead of path-tracing the raw geometry - so the reflected room is the same room the lightmaps light. Generate Lighting again to recapture it.
? The comparison renders a view with reflection probes off and its error against Unity's falls. What does that say? | Blendity's reflections add error at that view: look at the probes' content or their blending first, not the lightmaps.
! cmd:create Cube; component ReflectionProbe; bake | Bake a reflection probe: with lightmaps it is captured from the lit scene
# Indirect Multiplier: how much of a light bounces
A light's Indirect Multiplier (Unity's setting of the same name, read from a Unity scene) says how much of the light a bake bounces. The light's own direct light is unchanged; what the bake's rays find when they hit a lit surface - for the lightmaps, the probes and the Light Volumes alike - is that light times the multiplier. At 0 a Baked sun lights only what it reaches directly and leaves the shade black; at 3 the shade beside a lit wall is three times as bright. Only Baked and Mixed lights are bounced; a Realtime light is not part of a bake. Generate Lighting again after changing it.
> docs/tasks/0428-indirect-multiplier.md: Built
? A Baked lamp lights the floor under it but the room around it stays dark, though its walls are white. Which of its settings would brighten the room without making the floor under it brighter? | Its Indirect Multiplier: it scales only the light the walls and floor bounce, not the lamp's direct light.
? You raise a lamp's Indirect Multiplier and nothing changes in the Scene view. Why? | The multiplier is applied while the bake bounces the light, so the lightmaps and probes keep the old bounce until Generate Lighting runs again.
! cmd:bake | Bake with a light's Indirect Multiplier in the Inspector at 0, then at 3, and compare the shade
# Light intensity: linear or gamma
A Unity project says, in its Graphics settings (Lights Use Linear Intensity), how its lights' Intensity turns into light. Off - Unity's default for the built-in pipeline - colour times intensity is taken in gamma, so a lamp at intensity 2 gives about 4.6 times a lamp at 1; on, it gives exactly 2 times. Since round 459, opening a Unity scene reads the setting from the project's ProjectSettings folder when it is there and lights the scene that way, in the views and in Generate Lighting; a copy holding only the Assets folder keeps the default, and the console's unity lightsgamma off (or on) sets it by hand. A scene you saved before round 459 keeps the setting it was saved with: opening it says in the Console when its project disagrees, and which command lights it as Unity does. SideRail's project lights linearly: taken in gamma its lamps of intensity 2 to 5 shone 2 to 7 times too bright, and its lightmaps held 2 to 5 times Unity's light.
> docs/tasks/0435-lights-linear-intensity.md: Built
? A Unity world's lamps all bake several times brighter in Blendity than in Unity, the brightest lamps most of all. Which project setting would you check first? | Graphics > Lights Use Linear Intensity: with it on, Unity takes a lamp's intensity linearly; taken in gamma instead, an intensity of 5 shines about 34 times a lamp at 1.
! cmd:unity lightsgamma | Show whether this Unity scene's lights take their intensity in gamma or linear
# Probes see the sky
A probe in the open used to hold only the light bounced from geometry, with the sky added at shading time by a flat share of how much sky the probe could see. Since round 453 the bake looks at the sky itself: every ray that leaves the scene adds the world's light in that direction to the probe, so a blue sky overhead and a dark ground below, or an HDRI's bright window, show up in the probe's light, as Unity's probes hold the environment. A probe baked this way takes no second sky share at shading, so the sky is not counted twice; a sky you change afterwards still relights them at once, by the difference from the sky they were baked under; probes from a file saved before round 453 keep the old way until you bake again. With more than eight Baked point and spot lights, each probe also picks among them, as each lightmap texel does, so SideRail's 71 lamps cost a few shadow rays a probe instead of 71.
> docs/tasks/0429-probes-see-the-sky.md: Built
? A character stands in the open under a clear blue sky in a baked scene and looks too neutral. What changed in round 453 for it? | Probes now bake the sky's light in each direction into their light, so the character gets the blue from above and the darker ground from below - bake again to get it.
? Forty lamps in one spot bake the probes in less time than before. Is the result a different light? | No: each probe keeps a lamp with a chance and divides its light by that chance, so the average is the same and only the noise differs.
! cmd:bake | Bake probes under a Gradient world and look at the probes' dots
# Four mask lights and Distance Shadowmask
A Shadowmask bake keeps up to four Mixed lights' shadows from the static scene, one in each channel of a small RGBA picture beside the lightmap - Unity's count; a fifth Mixed light is baked as a Baked light instead. The picture is saved as ShadowMask-N.png, and a package you export carries it as a texture Unity reads as a shadowmask. Distance Shadowmask (Lighting > Shadowmask Mode, with a Shadow Distance) shows the key light's realtime shadow near the camera - moving objects shadow the floor then - and the baked mask beyond the distance, fading over its last tenth. Changing either needs no new bake. Use Unity's Lightmaps also brings in Unity's own masks and which channel each lamp uses.
> docs/tasks/0430-four-mask-lights-and-distance-shadowmask.md: Built
? A ball you move after a Shadowmask bake casts a shadow on the floor next to you but none far down the hall. Which setting explains it, and why does the hall keep the walls' shadows? | Distance Shadowmask with a Shadow Distance: the realtime shadow (the ball's) only reaches that far; beyond it the baked mask, which holds the static walls but never saw the ball.
? Five Mixed lamps in one Shadowmask scene: which shadows are baked, and what happens to the fifth? | The four brightest lamps get a mask channel each; the fifth is baked as a Baked light (its direct light in the lightmaps, no realtime light) - Unity's own fallback.
! cmd:set Lighting.ShadowmaskMode 1 | Switch to Distance Shadowmask; then set Lighting.ShadowDistance 40 and watch the realtime shadow stop 40 metres out
# Remove Ringing and Light Probe Groups
A probe keeps light as three bands of spherical harmonics, which cannot hold a sharp lamp: a bright Point Light beside a probe-lit sphere leaves a dark ring and a faint light spot on the far side of it, where the sum swings below and above the truth. Lighting > Probe Remove Ringing (Unity's Remove Ringing) softens the upper two bands with a window, Hanning or Lanczos (Sloan's Stupid SH Tricks); Probe Ringing Width (3 to 16, default 4) sets how hard. It is a view setting applied when the probes are read - the Scene view, the Game view, renders and the card alike - so changing it needs no bake and a saved bake is untouched; Off is the default and the picture as it was. The price is a little sharpness: at width 4 a lamp's peak on the sphere drops by about a seventh. Unity's own probes (from Use Unity's Lightmaps) are shown as Unity baked them, with no window of ours. Light Probe Groups are now objects: GameObject > Light > Light Probe Group makes one with eight probes at a metre cube's corners; click a probe in the Scene view and drag the gizmo to move it, add or delete probes in the Inspector, or use the points command. A Unity scene's Light Probe Groups come in as these objects. When a scene has one, Generate Lighting bakes at the groups' probes instead of the automatic grid (a Probe Volume component is then ignored) and fills the space between them from their tetrahedra, as Unity does; moving a probe marks the lighting out of date.
> docs/tasks/0431-sh-deringing-and-light-probe-groups.md: Built
? Why does windowing the probes leave the sphere's average brightness unchanged? | The window only scales the upper two bands, which swing around the average; band 0, the average itself, is never scaled, so ringing shrinks but the total light does not move.
? You move a probe of a Light Probe Group and the Scene view still shows the old lighting. Why, and what fixes it? | The lighting was baked at the old probe places; the move marks it out of date, and Generate Lighting bakes at the new ones.
! cmd:create Light Probe Group; set Lighting.ProbeRemoveRinging 2 | Make a group, bake beside a bright Point Light and a sphere without a lightmap, then switch Probe Remove Ringing between Off and Lanczos and watch the dark ring fade
# A Unity material beside Unity's own values
When an imported Unity scene looks shinier or duller than it does in Unity, look at the materials before the lighting. `unity materials` lists what Blendity made of every material the scene wears: where it came from (a Unity .mat, a Blendity .mat, or the scene), its metallic, roughness and specular, and for each map slot the image behind it - `-` when the slot is empty, `missing` when the file is gone. Add `all` for every .mat in the project, and `to "<file>"` to write the list instead of printing it. Unity's Standard shader keeps a material's gloss in a texture: with a metallic-gloss map, metal is the map's red and smoothness its alpha times Smoothness Scale, and the sliders in the file are ignored - so a material that lists Metallic 1, Roughness 0 and no Metallic Map is a chrome mirror, whatever it is in Unity. `tools/unity_materials.py` puts the two side by side for a whole project: each material's metallic and roughness as Unity's shader reads them, the same from Blendity's list, and what is wrong (round 484 measured it on a VRChat world; round 485 fixes what it found). An image can be the fault too: in a script, `unity mapstats decoders "<image>"` reads it with the build's image library and with Blendity's own decoder and prints both - until round 485 a 16-bit PNG came out brighter from the library; now the two agree.
> docs/tasks/0460-siderail-look-measured.md: Built
? A wall's material lists Metallic 1, Roughness 0 and every map slot empty. What will it look like, and what is the first thing to check? | A perfect mirror: all metal, no roughness. Check whether the material's .mat names textures that never got attached - `unity materials` shows the empty slots, and the .mat (or Unity) shows what should be there.
? In Unity a concrete floor's smoothness slider reads 0.5, yet the floor is rough. Why does the slider not say how rough it is? | The material has a metallic-gloss map, so Unity takes the smoothness from the map's alpha (times Smoothness Scale) and ignores the slider.
! cmd:unity materials | List what Blendity made of each material this scene wears: its metallic, roughness and the image behind each map slot
# A Unity material's gloss, and reading materials again
Since round 485 a Unity material keeps what its .mat says in the places round 484 found it lost. A material is read again where its package's import ends, so one the Materials window loaded while the package was still unpacking no longer stays a chrome mirror without maps until Blendity restarts; deleting an imported folder and importing the package again brings its materials back in the same session. The shader keyword decides, as in Unity: a texture left in the Metallic slot without the metallic-gloss keyword is ignored and the sliders count. A smoothness kept in a map's alpha comes in as one number - Roughness = 1 - the alpha's mean times Smoothness Scale - so a worn wall is as rough as Unity shades it on average, though not yet glossier in its polished patches than in its dust: one number a material, until a texture slot can name a channel. The means live in a small table beside each imported package, .unity-stats, written while the package unpacks; for a package imported by an older Blendity the maps are measured in the background when its scene opens (the job tray shows Reading Unity materials' gloss) and the materials follow when it ends. Assets > Reimport Unity Materials (`unity rematerials`) reads every Unity material again from its file at once and says how many changed. When a background gloss measurement finishes, the measured roughness replaces the provisional value. A roughness you changed and other material edits stay. Explicit reimport restores the file's values, as when reopening a project. Unity material files are never written back. A 16-bit PNG now reads the same with or without Blender's libraries. If you baked lighting while a world's materials had no maps, bake again: the lightmaps were lit by those materials, and a bake is not marked out of date by a material's maps.
> docs/tasks/0461-unity-materials-keep-maps-and-gloss.md: Built
? A wall's mask map is polished in its scratches (alpha 0.9) and dusty elsewhere (alpha 0.1), half and half, with Smoothness Scale 1. What roughness does the wall get, and what is lost? | 0.5 everywhere: 1 minus the alpha's mean. The contrast between scratches and dust is lost until a texture slot can name a channel.
? You typed a new Roughness on a Unity material, then chose Reimport Unity Materials. Where did your number go, and why is there nothing to undo? | It was replaced by the value read from the .mat: Blendity never writes a Unity material's file, so reading it again shows the file's values, as a restart would - and reading a file is not an edit.
! cmd:unity rematerials | Read every Unity material again from its file; the Console says how many changed and whether gloss maps are being measured
)", "bake"},
    {"Advanced Modeling Tools", "Edge loops, loop cuts and generative modifiers", R"(
Edge mode (press 2) selects edges. An edge loop is a chain of edges running straight through 4-way vertices, around a cylinder or across a grid. Loops are how modellers add detail: you cut a new loop exactly where a bend needs geometry.
| Tool | Blendity | Blender | ProBuilder
| Select edge loop | double-click an edge | Alt+click | double-click / Select Loop
| Loop cut | Ctrl+R over an edge | Ctrl+R | Insert Edge Loop
| Fill | Alt+F | F | Fill Hole
| Merge at center | Alt+M | M > At Center | Collapse Vertices
| Recalculate normals | Shift+N | Shift+N | Conform Normals
| Proportional editing | O, scroll while dragging | O | (no equivalent)
# How the loop walker decides
At each vertex it continues along the edge that shares no face with the incoming edge, but only if the vertex has exactly 4 edges. A vertex with 3 or 5 edges (a pole) ends the loop. On a boundary it follows the border instead. A loop cut walks the matching ring of quads and splits each one; faces at the ends of the ring receive the new vertices so the mesh stays watertight.
@ blender/source/blender/bmesh/intern/bmesh_walkers_impl.cc  (BMW_EDGELOOP, BMW_EDGERING)
@ blender/source/blender/editors/mesh/editmesh_loopcut.cc
# Generative modifiers
- MirrorModifier: model half, see both. Vertices on the mirror plane are welded.
- ArrayModifier: repeat the mesh with a relative or constant offset.
- SolidifyModifier: give a surface thickness, with rim faces along open edges.
They stack with SubdivisionSurface: Mirror, then Solidify, then Subdivision is a classic hard-surface setup.
@ blender/source/blender/modifiers/intern/MOD_mirror.cc, MOD_array.cc, MOD_solidify_extrude.cc
> [FoCG] 12.1 Triangle Meshes (mesh connectivity), 12.2 Scene Graphs
? Why does an edge loop stop at the top of a UV sphere? | The pole vertex has many edges (one per segment), so there's no single straight continuation.
! cmd:select Plane; edit edge | Edit the Plane in edge mode
! cmd:select Cube; component MirrorModifier | Add a MirrorModifier to the Cube
)", "modeling"},
    {"Libraries and Performance", "Blender's external libraries, and making the CPU go fast", R"(
Blender doesn't write everything itself. It builds on about 40 external libraries: ray tracing, denoising, colour science and image formats. Blendity uses the same prebuilt set when it finds a blender/lib folder next to the project. Without it, every feature falls back to Blendity's own dependency-free code. Type libs in the Console to see which backends are active.
| Library | Used for in Blendity | Used in Blender for | Fallback
| Embree | Path tracer ray casts (2-3x faster) | Cycles CPU BVH | Built-in BVH
| OpenImageDenoise | Denoising path-traced renders (on an NVIDIA or AMD card when there is one) | Cycles denoiser | A-Trous filter
| TBB | Job system (parallel_for) | BLI_task, Cycles threads | Built-in thread pool
| Eigen | LSCM unwrap solver | UV unwrap, IK, deform | Conjugate gradient
| OpenColorIO | AgX / Filmic view transforms | Colour management | Built-in curves
| Manifold | Boolean modifier | Boolean (Manifold solver) | (needs the library)
| OpenPGL | Path guiding (opt-in) | Cycles path guiding | Off
| Jolt | Play-mode rigid bodies | (in the library set) | Built-in physics
| OpenEXR, libpng, libjpeg-turbo, zstd | Images, compressed .scene files | Image I/O, .blend compression | Built-in codecs
@ blender/build_files/build_environment/cmake  (how Blender builds each library)
@ blender/intern/cycles/bvh/embree.cpp, intern/cycles/integrator/denoiser_oidn.cpp, intern/cycles/integrator/guiding.h
@ blender/source/blender/geometry/intern/mesh_boolean_manifold.cc
> [GEA2] 14.2 Collision/Physics Middleware, 14.5 Integrating a Physics Engine into Your Game
# Measure first
Every optimisation in Blendity started with the stress suite (blendity_stress) and the Profiler window. Guesses are often wrong. Blendity's rasterizer looked memory-bound, but regrouping its work changed nothing. Timing each stage showed the real cost: per-vertex lighting for triangles that were then thrown away.
> [GEA1] 2.3 Profiling Tools
> [FoCG] 22.3 Optimization Techniques
# Do less work
The biggest wins skip work rather than speed it up. A triangle whose bounding box holds no pixel centre can never cover a pixel, so it is dropped before it is stored. Vertices are lit only when a surviving triangle needs them. Each triangle's interpolation setup happens once, not once per pixel. Together these made a 21-million-triangle frame about 5x faster.
> [FoCG] 9.4 Culling Primitives for Efficiency, 12.3 Spatial Data Structures
# SIMD: one instruction, many values
Modern CPUs have vector registers: SSE holds 4 floats, AVX2 holds 8. One instruction adds, compares or gathers all lanes at once. Blendity checks the CPU at start-up and picks a kernel, the way Cycles keeps SSE4.1 and AVX2 kernel variants. Its triangle setup rejects 8 triangles per step. Its display encoder converts 8 pixels per step, and an exact lookup table replaces pow() for the sRGB curve: 16x faster on one core, same 8-bit result.
> [GEA1] 4.10 SIMD/Vector Processing, 3.5 Memory Architectures, 3.3 Data, Code and Memory Layout
@ blender/intern/cycles/util/simd.h, blender/source/blender/blenlib/intern/math_color.cc
# Many cores
The job system splits loops across every core: tiles in the rasterizer, rows when shading, pixel blocks in the path tracer. TBB's scheduler steals work from busy threads, so dispatching tens of thousands of small jobs costs about 7x less than a simple thread pool.
> [GEA1] 4.3 Explicit Parallelism, 4.8 Some Rules of Thumb for Concurrency
@ blender/source/blender/blenlib/BLI_task.hh
? Why does the sRGB table give exactly the same bytes as pow()? | Inside each table bucket the curve moves by less than one 8-bit step, so at most one rounding boundary falls inside it. The table stores the bucket's value plus that one threshold.
? Why can a faster algorithm make a scene slower? | Overhead. OpenSubdiv is built for animated meshes and GPUs, and on small one-off subdivisions Blendity's direct Catmull-Clark is about 3x faster. Measure at the sizes you actually use.
! cmd:libs | List the active libraries in the Console
! cmd:select Cube; component DecimateModifier | Add a Decimate modifier (meshoptimizer) to the Cube
)", "libraries"},
    {"Bevel, Bridge and Push Through", "Edge tools, joining faces, and adjusting the last operation", R"(
Blender's edge tools change topology rather than just moving vertices. Each one is an operator: it reads the selection, rebuilds part of the mesh, and leaves the new geometry selected so you can keep working.
| Tool | Blendity | Blender | ProBuilder / Unity
| Bevel | Ctrl+B (edges selected) | Ctrl+B | Bevel
| Bridge | Ctrl+Shift+B (two faces or two holes) | Edge > Bridge Edge Loops | Bridge Edges
| Push/Pull (SketchUp) | P in face mode, then move or type; click to confirm | (Extrude + Boolean) | ProBuilder Extrude
| Push Through | Alt+P (a face) | (a Boolean difference) | (none)
| Connect | J (two vertices of a face) | J | Connect Edges
| Dissolve / Collapse | Ctrl+X / Edge menu | Ctrl+X / Merge > Collapse | Delete Edges / Collapse
# Bevel
A bevel replaces a sharp edge with a strip of faces. Each face beside the edge pulls its corners back along its other edges by the width. The new strip follows a curve through the old corner, with one face per segment. Where several beveled edges meet, a small patch closes the corner.
@ blender/source/blender/bmesh/tools/bmesh_bevel.cc, blender/source/blender/editors/mesh/editmesh_bevel.cc
# Bridge, at any angle
Bridging removes two faces and joins their outlines with a tube. The outlines must be matched vertex to vertex, which is easy when they face each other and hard when they don't. Blendity rotates one outline onto the other's plane, scales both to unit size, and picks the pairing with the smallest total distance. If the counts differ, the shorter outline gets extra vertices on its longest edges. With more segments the tube follows a curve that leaves one face along its normal and arrives at the other. For opposite faces that curve runs straight through the inside (a tunnel); otherwise it arches outside (a handle).
@ blender/source/blender/bmesh/operators/bmo_bridge.cc
> [FoCG] 15.5 Cubics (the Hermite curve the tube follows), 12.1 Triangle Meshes
# Push/Pull (SketchUp)
Push/Pull is a face operation. Select faces in face mode (3), press P, and move the mouse or type a distance; click or press Enter to keep it, Esc or a right-click to cancel. It moves the faces along their normal. For each side of the face it looks at the neighbouring face. If that face lies in the plane the side moves through, the neighbour stretches or shrinks instead of getting a new wall, the way SketchUp merges coplanar faces. That is why pulling the top of a box makes it taller rather than stacking a second box on it. Pushing past the far side switches to Push Through, and pulling onto a face in front lands every vertex on that face's plane, so a tilted face is met at its own angle, and joins the two. Ctrl always adds walls (SketchUp's "new starting face").
It never cuts through the solid. A push stops at the far side, or at anything inside (a tunnel under the face), unless it can make a clean hole. When the faces around it lean over it, like the slanted top of a wedge, walls would come out through them, so the corners slide along those faces instead, as Blender moves a face. A stress test runs it on every face of 26 awkward meshes at hundreds of distances and checks that no result is broken.
# Tools follow the selection mode
In Modeling Tools, the top row changes with your selection. Select an N-gon in Face mode to see Triangulate. Right-click a command in search and add it to Quick Favorites to keep it handy in this layout. Press F3 and type weld to find merge commands. Use the arrow keys to browse, Enter to run a command or Esc to cancel.
Vertex mode (1) offers vertex operations: merge, connect, make face, smooth. Edge mode (2) offers edge operations: bevel, loop cut, bridge, subdivide, dissolve, collapse and seams. Face mode (3) offers face operations: Push/Pull, extrude, inset, push through, bridge, fuse and materials. The Mesh menu, the Inspector and the shortcuts all show only the current mode's list, as ProBuilder and Blender's Vertex / Edge / Face menus do. A shortcut from another mode says which mode it needs.
# Push Through, and extruding onto a face
Push Through casts a ray from each outline vertex along the face's inward normal and finds where it leaves the object. It cuts that projected shape out of the exit face, so a tilted or curved-in back works too, and joins the two openings with a tube. Extruding (or moving) a face until it lies on another face does the matching join: the face it lands on gets an opening, and the prism becomes part of the solid. When the faces are the same shape, their vertices are welded instead.
> [FoCG] 21.5 Constructive Solid Geometry
# Adjust Last Operation
After an operator runs, a panel at the bottom left of the Scene view shows its settings (F9 toggles it). Changing one doesn't stack a second operation. Blendity keeps a copy of the mesh from before the operator, runs it again with the new values, and replaces the same undo step. The panel also moves the result in X, Y, Z or along the normal, the way Blender lets you adjust an extrude afterwards.
@ blender/source/blender/windowmanager/intern/wm_operators.cc  (WM_operator_last_redo)
@ blender/source/blender/editors/undo/ed_undo.cc
> [GEA1] 1.6 Tools and the Asset Pipeline
? You bevel one edge of a cube with 3 segments. How many faces does it have? | 9. The six faces stay, and the edge becomes a strip of 3 faces. The two faces at its ends take the curve's extra vertices instead of growing new faces.
? Why does a hole through a cube change Euler's formula? | V - E + F = 2 - 2g, where g is the number of holes (the genus). A cube with a tunnel has g = 1, so V - E + F = 0.
! cmd:select Cube; edit edge all; editop bevel | Bevel every edge of the Cube
! cmd:select Cube; edit face; fsel facing 0 0 -1; editop inset; editop push_through | Inset the Cube's front face and push it through
)", "bevel"},
    {"Rendering on the GPU", "Vulkan, ray tracing hardware and combined CPU + GPU rendering", R"(
A path tracer does the same small job millions of times: follow one ray, bounce it, add up the light. A GPU runs tens of thousands of these at once, so the same render finishes many times faster. Cycles has a backend for each vendor (CUDA and OptiX for NVIDIA, HIP for AMD, oneAPI for Intel, Metal for Apple). Blendity uses one portable API, Vulkan, which every one of those GPUs supports.
| | Blendity | Blender (Cycles) | Unity (HDRP)
| Choose the GPU | Render Settings > Device: GPU Compute | Render Properties > Device: GPU Compute | DirectX 12 / Vulkan backend
| Pick devices | Render window > Render Devices | Preferences > System > Cycles Render Devices | (one GPU)
| RT cores | Hardware Ray Tracing | OptiX / HIP RT / Embree GPU | DXR ray tracing
| CPU + GPU | tick the CPU under Render Devices | tick the CPU in Preferences | (none)
# One kernel on two kinds of processor
The GPU runs a compute shader that is a line-for-line copy of the CPU path tracer, and both use the same random number sequence for each sample. Sample 37 of a pixel gives the same light path whichever device traces it. That is why CPU and GPU samples can simply be averaged. The shader is compiled from GLSL to SPIR-V by shaderc as soon as you choose GPU Compute. That takes a few seconds once, and the result is cached in ~/.blendity/cache.
@ blender/intern/cycles/device
@ blender/intern/cycles/kernel/integrator
# Ray tracing hardware
Most of a path tracer's time goes into finding which triangle a ray hits first. Recent GPUs have fixed-function units for exactly this: NVIDIA's RT cores, AMD's ray accelerators and Intel's ray tracing units. Through VK_KHR_ray_query Blendity builds the GPU's own acceleration structures, one per unique mesh plus one over the objects, so moving an object only rebuilds the small one. On an RTX 4070 SUPER this is about 7x faster than walking Blendity's BVH in the shader. GPUs without the hardware still work, through the software BVH.
> [FoCG] 12.3 Spatial Data Structures
# The cards work between frames
A path-traced render used to get the card only inside the editor's slice of a frame: 40 ms for F12, 12 ms for the Camera Preview, one submission at a time, each waited for. The card did nothing for the rest of the frame, and the editor froze for the slice. Since task 0161 each card has its own thread that keeps two submissions in flight from one frame to the next, and the editor only polls it for a few milliseconds a frame: the Profiler's "GPU busy over the render" row rises from a fifth to most of the render's time, and moving around the editor while F12 runs stays smooth. Cycles does the same in Blender: its render runs on its own threads and the window's draw only reads the result.
@ blender/intern/cycles/session/session.cpp
? Why did a card report 99 % busy inside its submissions and 21 % busy over the whole render? | Between submissions - the rest of the editor's frame - the card had nothing queued. The busy share inside a submission says nothing about the gaps.
? Two submissions in flight: why not ten? | A third waits for the oldest, so the queue holds at most two chunks of under 50 ms each: the card never idles between them, and a stop or a change of camera waits at most for those two (about 100 ms of work) and the copy of the sums.
? You move one object while the Camera Preview renders on the card. What goes up to the card? | Only the instances (and the top-level acceleration structure rebuilt over the meshes it already holds): the scene's sections are hashed, and a build sends the ones that changed. A new mesh or a changed texture sends the whole scene, its buffers in one submission.
! cmd:engine path; device gpu; render; window Profiler | F12 on the card with the Profiler's GPU rows
# How the views compare with Unity's (round 420)
On the user's SideRail world, the whole world in view, Blendity's frame takes about 10 ms when the card presents it (about 20 when the system does); Unity's editor draws the same Scene view in 10 ms on the median, with long frames now and then, and its Game view in about 5 against Blendity's 10. On the Shinano avatar Unity's views are two to three times faster. Blendity's frame is the whole editor - both views, the UI, the overlays - and the CPU still prepares part of each card frame (round 415's breakdown in the Profiler shows how much).
! cmd:viewport status | Where each view draws now, and what the card approximates
? Why can a Unity view and a Blendity view of the same scene be compared only roughly? | Unity's number is the time between two draws of one view; Blendity's is the whole editor's frame with both views, the UI and the overlays - and the windows' sizes and the framing differ.
# Combined rendering
With several devices ticked, they share one counter of sample numbers. Each device takes the next few samples it hasn't rendered, and fast devices take bigger batches. The CPU stops taking samples once the GPUs would finish the rest sooner, so it never holds up the end of a frame. Every 100 ms the devices' sums are added together for the display. With fast GPUs the CPU adds little, and switching it off can be quicker. It helps more alongside a GPU without ray tracing hardware.
@ blender/intern/cycles/integrator/path_trace.cpp, blender/intern/cycles/integrator/work_balancer.cpp
? Why can the CPU and GPU render the same frame without seams or blotches? | They don't split the image. Each one renders whole samples of every pixel, from the same random sequences, so averaging their sums gives exactly what one device would.
? Why can adding the CPU make a render slower? | One CPU sample can take 30x longer than a GPU sample. If the CPU is still finishing a sample after the GPUs are done, everyone waits. Blendity stops the CPU from taking new samples near the end, but a fast GPU pair still does better alone.
! cmd:engine path; device gpu +cpu; window Render | Switch to path tracing on the GPU, with the CPU helping
! cmd:engine path; device gpu; render; window Render | Render the Main Camera on the GPUs only
# Baking light on every card (round 487)
Generate Lighting sends its bounce-light gather to every graphics card ticked in Preferences > Render devices, as an F12 render does; until round 487 only the first ticked card gathered. The texels go to the cards in batches, and each batch is shared between the cards by the speed each one showed on the batches before, so a fast card takes more. A texel draws the same random directions whichever card gathers it, so the lightmap does not depend on how the batch was shared. A card that is still opening, cannot hold the scene, or fails leaves its share to the others, and with no card left the CPU gathers. The Console and the Lighting window say which cards gathered and their shares. Only the gather is on the cards: the lamps' direct light, the emitters and the filter are still the CPU's, so a second card shortens about half of a bake. Preview Lighting and the light probes keep to one card.
? A bake on two cards took 40 s where one card took 50 s, although the second card is more than half as fast as the first. Why not more? | Only the gather runs on the cards - about half of this bake. The other half (direct light, emitters, the filter) is on the CPU and takes as long as before.
? Why does the lightmap come out the same whether one card or two baked it? | A texel's random directions depend on its place in its batch, not on the card, and both cards run the same kernel on the same scene.
! cmd:device gpu; bake | Generate Lighting on the ticked cards; the Console names the cards and their shares
! cmd:lighting cards one; bake; lighting cards all | Bake once more on the first card only, to see what the others save (the lightmaps are the same)
# A small graphics card
A GTX 1050 Ti has no ray tracing hardware: it traces with Blendity's compute kernel, roughly as fast as a 4-core CPU. Render > Device > GPU + CPU (Auto) uses both, each taking samples as fast as it finishes them, so neither waits for the other. A scene that wouldn't fit in the card's memory goes with its textures a mip level smaller at a time; one that can't fit renders on the CPU, with a message, instead of failing. Each submission to the GPU stays near 100 ms, under the 2 seconds after which Windows resets a GPU that seems stuck.
! cmd:engine path; device auto; window Render | Render on the GPU and the CPU together (Auto)
? Why are GPU submissions kept short? | Windows' driver watchdog (TDR) resets a GPU whose work takes over 2 seconds; a slow card given 64 samples of a big frame at once could pass it.
# The denoiser on the GPU
OpenImageDenoise, Cycles' denoiser, is a neural network that turns a few noisy samples into a clean picture using each pixel's colour, albedo and normal. Blender's libraries ship it with modules for NVIDIA cards (CUDA) and AMD cards (HIP), so Render Settings > Denoise Device on Auto runs it there when there is one. A 1080p frame took 463 ms on a 16-core CPU and 43 ms on an RTX 4070 SUPER. The CPU stays the fallback: without such a card, or after an error, the frame is denoised on the CPU, and the two pictures differ by well under one step of 255. Intel's integrated graphics (Iris Xe) aren't supported by its GPU modules, so a laptop like that denoises on the CPU.
@ blender/intern/cycles/integrator/denoiser_oidn.cpp, blender/intern/cycles/integrator/denoiser_oidn_gpu.cpp
? Why are the GPU's images kept in its own memory rather than shared with the CPU? | Shared ("managed") memory moves across the PCIe bus page by page while the network reads it. A 1080p denoise took 220 ms that way and 15 ms with the images in the card's memory.
! cmd:set Render.DenoiseDevice GPU; engine path; render; window Render | Render the Main Camera and denoise it on the GPU
# The views on the GPU
The Scene view, Game view and Camera Preview can draw their 3D on the GPU too (Preferences > Viewport Device). They use the same formulas as the CPU's views: the same lighting, the same shadow lookups, even the same colour table for AgX and the other OpenColorIO views. So the two pictures agree to within a step of 255. The GPU draws the frame in about a third of a millisecond; reading it back into the editor's canvas takes a few more. Picking and most overlays run on the CPU; the Edit Mode cage's edges and dots are drawn by the card too. Textures are sampled the CPU's way from its own mip chain, so a textured object, a Sky or HDRI world and a toon material look the same on both. Solid shading, Weight Paint, Transparent and Glass materials, axis materials, toon materials with their painted maps, live procedural textures, baked lightmaps, realtime lightmaps, light probes and any number of lights draw on the card too. A camera's filters run over the card's picture - since round 416 (ADR 0110) Bloom, Vignette, Color Grading, Chromatic Aberration and Film Grain run on the card itself when the stack holds only those, so the Game view's picture never comes back to the CPU (a VRChat world's Game view 34 -> 9 ms a frame); any other filter in the stack keeps the whole stack on the CPU, and `viewport status` says so. A lilToon material shades on the card by lilToon's own model since the same round (the 2nd shadow, the border colour, MatCap, the backlight, HSVG and the rest), where it had been a band and a rim before. What the GPU doesn't draw yet - realtime GI's per-pixel light, a retro filter's snapped vertices and texture rules, a live procedural texture seen so close that its texels are bigger than pixels - draws on the CPU, and Preferences tells you why. Since round 415 (ADR 0109) a lightmapped mesh's corners - the triangles' positions and lightmap UVs the baked pass reads - go up to the card once and stay in a block of their own, where before they were rebuilt and sent whole every frame (24 ms a frame on a VRChat world); and a point or spot light whose range can't reach what the view shows is left out of the view's list on both devices, so the per-pixel loops walk fewer lights with the picture unchanged. Since round 414 (ADR 0108) a few things the card can't draw exactly are drawn nearly rather than sending the whole view to the CPU - a see-through toon material (no band edges, no painted maps), a Volume (a tinted shell), the Principled extras (folded into the base and specular), a texture over 2048 a side (its 2048 level) - and `viewport status` and the Profiler list them as "approximated"; F12 keeps the exact formulas.
? Why does an Edit Mode drag on a 50,000-face mesh only send a few bytes to the card each frame? | The drag works out normals only around the faces that moved, and only those vertices and triangles go up: the rest of the mesh on the card is already right.
? Playing a clip of a thousand animated objects got three times faster without the animation getting simpler. What was it doing before? | Remembering, every frame, every animated number of every object - for Record to tell your edits from the clip - even with Record off. Now it remembers only while Record is on (task 0206).
? You orbit around a 500k-face mesh in Edit Mode. What does the card get each frame? | Nothing new: the cage's vertices and Face mode's dots stay on the card and are worked out again only when the mesh, the mode or the selection changes (task 0205). An orbit just draws them again: 6 ms a frame, near Blender's 5.5.
? Why does a Sky world cost the GPU almost nothing extra? | Its picture is one texture the card keeps: the background and the reflections read it, and the diffuse light comes from nine numbers (spherical harmonics) worked out once on the CPU.
! cmd:set World.Source Sky; viewport device gpu | A Sky world, drawn on the GPU
? You back the camera away from a hatched toon character and the hatching turns to moire, the band edges sparkle and the outline goes dotted. What has gone wrong, and since when is it fixed? | The maps were read at full resolution whatever the distance, the band edge fell on whichever side the pixel centre landed, and the outline shell shrank under a pixel. Since task 0164 every map reads at the pixel's level of detail, a band edge is one antialiased pixel, procedurals fade under a pixel, and a new outline keeps at least one pixel.
? You switch Render Settings > GPU Backend to OptiX. Does the picture change, and why isn't it the default? | No: OptiX runs the same integrator as GPU Compute (its GLSL translated to CUDA), so the picture is the same. It isn't the default because it measured three to five times slower: the whole integrator round optixTrace saves what is live at every ray, where Vulkan's ray queries trace inline (task 0170).
? Your friend's PC has an RTX card but no CUDA Toolkit. Does their Blendity have OptiX, and how do they check? | Yes: the OptiX kernel ships as committed PTX and every installer builds it in (task 0169); at run time only NVIDIA's driver is needed. The console's `gpu list` says what the card and driver offer: OptiX's devices, or "no driver" with the reason.
? Why does the GPU read textures from storage buffers instead of using its texture units? | The texture units filter, choose mip levels and decode sRGB in their own slightly different ways. Reading the CPU's own mip chain and filtering it with the CPU's formulas keeps the two pictures within a step of 255.
! cmd:viewport device gpu | Draw the views on the GPU
! cmd:viewport device cpu | Draw the views on the CPU again
# Drawing on the graphics card
With Viewport Device on Auto, the views draw on your graphics card, as Blender's viewport does: the shaded picture, the grid, the wireframes, the selection outline and Edit Mode's cage and dots, all in one go - and on Windows and Linux the card also shows the window, the views' pictures never leaving it. If there is no card, or it fails, the same window draws on the processor instead - the same picture, a little slower - and the Profiler says why. The processor's picture is the reference: every picture the card draws is checked against it.
? Your laptop's graphics driver crashed while you were modelling. What happens to the Scene view? | It draws on the processor from the next frame, the same picture, and the Profiler and Preferences say why; choosing Viewport Device again tries the card again.
? Where do you see which windows the card draws and shows? | Preferences > Viewport Device: a line for each window - "views on the GPU, shown by the card", or "views on the CPU, shown by the system" with the reason (task 0199).
? A friend's PC has no graphics card. Does Blendity warn them every time it starts? | No: Auto says once, the first time, that the views draw on the processor. After that the processor is simply how that machine draws, and Preferences keeps the reason.
? Blender draws a 2560 x 1369 window of 400 spheres in about 5 ms; Blendity's card in about 7.4. Where does the difference go? | Mostly the UI: Blender draws its UI on the card, Blendity's processor draws its UI (about 2 ms). And Blendity's card draws each sphere with a draw call of its own (task 0199).
! cmd:viewport device gpu | Draw the views on the graphics card
! cmd:viewport device cpu | Draw them on the processor
# Blendity against Blender
Every editor feature is timed in Blendity and in Blender 5.2 on the same machine, on scenes both build alike: saving and opening, six file formats, 10,000 objects, Edit Mode's operators on 50,000 and 500,000 faces, modifiers, unwrapping, animation, physics, F12 and memory (docs/PERFORMANCE.md, Pass 15; tools/bench.bat runs it). A row times what you wait for: the operator and the frames that show it. The first table had Blendity behind on 23 rows of 59 - duplicating 10,000 objects worst of all, then exporting files - and ahead on deleting objects, opening many, Subdivision, unwrapping, physics and memory. The next tasks find why each slow row is slow and fix the worst first.
? Why does Blendity's timing of an operator include the frames after it? | Some of the work lands in the next frame - a mesh rebuilt, a picture presented one frame behind - so timing the command alone would hide it. Each frame counts only what it costs beyond an idle one.
? Blendity's Subdivision Surface first looked 2,000 times faster than Blender's. Why wasn't that believed? | Blender was computing the limit surface on a sphere with 256 edges at each pole, a known worst case, while Blendity subdivides one step at a time. With the limit surface off Blender's is 108 ms against Blendity's 8.5: still faster, by 12 times, not 2,000.
? Timing Blender's viewport with a still view gave 4.4 ms for 400 spheres; moving the view by a hair gave 5.0. Why? | With nothing moving, Blender's Workbench and EEVEE stop drawing the scene and show the picture they finished; only the overlays are drawn again. Blendity's timings draw the scene every frame, so Blender's must too: the view is nudged between frames, as an orbit does.
? Blendity was timed against Blender 5.2 on 59 headless rows and 9 window rows. How many trailed before tasks 0204-0211, and how many after? | Headless 27, then 17; in the window 7 of 9, then 1 (Edit Mode on 500k faces). The biggest: duplicating 10,000 objects went from eleven minutes to 70 ms (Blender 1.5 s). docs/tasks/0212 has each cause and fix, and what still trails and why.
? After an update, why did the first GPU view once draw on the processor for half a minute? | Its shaders had changed, and shaderc compiled each one (optimised) before the card could use it; the results are cached after. Since task 0211 the build compiles them into a shaders folder beside the program, so the first view finds them: 0.3 s.
? Opening a scene with a 500k-face mesh once took 474 ms. Timed in parts, parsing its text was the smaller share. Where did the rest go? | Mostly into reading the file: through a stream buffer into a string stream, then copied out. Since task 0210 the file's size is asked first and it is read into the string at once, and the big blocks are parsed on every core: 135 ms. Every importer gained too, OBJ 104 -> 46 ms.
? Exporting a UV sphere once spent most of its time at the two poles. Why there? | Each corner's normal was worked out by flooding across the smooth faces round its vertex. At a pole 256 faces meet, so 256 corners each flooded 256 faces. Since task 0209 each fan of faces is flooded once and its normal given to every corner in it: OBJ export 791 -> 108 ms.
? Inset on a sphere's tiny top faces with a big thickness stops short instead of folding. Why did that once cost 107 ms, and what changed? | To stop short, Inset halves the thickness until nothing folds - 17 tries. Each try rebuilt the whole 50,000-face mesh. Since task 0208 the inset is built once, and each try only moves its new vertices: 26 ms, as Blender takes (which leaves the fold).
? Duplicating 10,000 cubes once took eleven minutes. Why, when each copy is cheap? | Each copy's name was found by trying Cube (1), Cube (2) and so on against every sibling, so the ten-thousandth copy tried ten thousand names against ten thousand siblings. Since task 0207 the names are gathered once and each name remembers where its count got to: 70 ms.
! cmd:stress 1000 Cube | A thousand cubes, to try selecting, duplicating and deleting many objects
? Blendity drew a 500k-face sphere's view in 8.2 ms where Blender took 4.1, though the card's own work was 2 ms. Where did the rest go, and what changed? | Waiting: each frame the Scene view's depth and ids came back for picking and the editor waited for the card (task 0203). Since task 0204 the frame is left running on the card while the editor goes on, and the depth and ids come back only when a click asks: 3.9 ms, ahead of Blender's 5.0.
! cmd:benchscene sphere500k | The 500k-face sphere the viewport is timed on, framed
# The Profiler's GPU block
The Profiler window (Window > Profiler) shows how long a frame spent in the GPU path: the time from handing the card its work to getting the picture back. That is wall time, and most of it can be waiting. The GPU block puts the card's own clock beside it: how long the shadow, g-buffer and lighting passes ran (timestamp queries on the card), how long the copies of the picture out to the CPU and the wait for them took, and "GPU busy in the frame" as a share of the whole frame. While F12 or the Camera Preview is running, two rows show the path tracer's busy and wait time inside its submissions and its busy share over the whole render (F12) or the frame (Camera Preview): the card sits idle between submissions, and that is where the time goes. A card without timestamp queries shows n/a beside the wall time. Blender reads the same GPU timestamps for its own debug timings.
@ blender/source/blender/gpu/opengl/gl_debug.cc
? The frame spent 8 ms in the GPU path and the block says the card was busy for 1 ms. Where did the other 7 go? | The copies of the picture out and the fence after the submission (their own row), and the rest: gathering the objects, uploads, recording. The card was idle for them; that is what tasks 0160-0163 cut.
? Why does the block say n/a on some cards? | Their queue reports no timestamp support, so there is no clock to read. The wall time row is still there.
? A view on the card used to wait for the GPU twice a frame. What were the two waits, and which one is gone? | One fence after the picture's passes, one after the copy of the planes to the CPU. The first is gone: the copy is recorded behind the passes in the same submission, and the one fence after the copy remains (ADR 0051).
! cmd:viewport device gpu; window Profiler | The views on the GPU, the Profiler open
! cmd:bench 3 | bench prints "GPU busy" for the last frame
# Drags that stay quick
While you drag something in the Scene view, the Game view and the Camera Preview keep the picture they had and draw once when you let go, as Blender's sculpt mode updates its other views when the stroke ends. Play always draws every frame. Preferences > Other Views Follow Drags makes them follow every frame instead. On the CPU, the Scene view also draws more cheaply while you drag or orbit: the sun's shadow map at half size with a softer filter. The frame after you stop is exact again, as Blender's viewport is after it lowers its quality while you navigate (Preferences > Simpler While Moving).
@ blender/source/blender/editors/sculpt_paint/mesh/sculpt.cc, blender/source/blender/draw/engines/eevee/eevee_instance.cc
? Why does the Game view seem to lag behind a drag and then jump? | It keeps its last picture during the drag and draws once on release: rendering the scene again for it every frame of a drag is what made drags slow. Turn on Other Views Follow Drags to see it follow.
? Is the picture you see after a drag ever the cheaper one? | No. A picture drawn the cheaper way is never reused: the first frame after you stop draws exactly, and the tests check it pixel for pixel.
! cmd:views follow on | The Game view follows every frame of a drag
! cmd:views follow off | It catches up when you let go (the default)
! cmd:viewport device cpu; views simpler off | Every frame exact on the CPU, even while you move
! cmd:views simpler on | Cheaper shadows while you move (the default)
# Shadows traced by the card (round 543)
On a graphics card with ray tracing, Preferences > Ray-Traced Shadows has the views trace each pixel's shadows from every light with Shadows on, as Blender 5.3's Workbench does, instead of looking them up in the sun's shadow map. The traced shadows are exact at any distance and come from point and spot lights too: the map covers the sun alone and blurs into texels far away. Their edges are hard: a light's size doesn't soften them yet. On a card without ray tracing, or with the views on the CPU, the option is greyed out and says why.
@ blender/source/blender/draw/engines/workbench/workbench_shadow.cc
? A point light stands between two boxes. With the shadow map, which sides of the boxes are dark, and with traced shadows? | With the map, none: only the sun casts a mapped shadow. Traced, the far side of each box is dark.
? You switch the option on and the views look exactly as before. What can you check? | Whether it is greyed out (no ray tracing on this card, or the views on the CPU), and whether the light has Shadows on: only those cast traced shadows.
! cmd:views rtshadows on | Traced shadows in the card's views (where the card can)
! cmd:views rtshadows off | The shadow map again (the default)
# Which feature costs the card time? (round 450)
Pass 18 gave the views three new kinds of light: L2 SH probes, VRChat Light Volumes and Shadowmask / Subtractive lights. Its baseline then read the GPU editor frames 8-18 % slower than before, and no one round was to blame. Round 450 built the stress tool at every round boundary of Pass 18 and timed the same frames on each, three times in turn, with nothing else running; and it added a switch, BLENDITY_VIEW_OFF=sh,lv,mask, that compiles the views' shaders without any of the three. Neither showed a cost: no binary and no switch was consistently slower, and the current build was no slower than Pass 17's end. But the same binary, run five times in one session, spread from 7.0 to 12.1 ms a frame on one row: wall time per frame can't see a difference under about 40 % on this machine, and Pass 18's 8-18 % was inside that. The switch stays, for the next time a frame gets slower, best read with the card's own clock (the Profiler's GPU block).
? How do you tell a real slowdown from noise? | Run the old and new builds in the same session, in turn (A, B, A, B...), several times each, with nothing else running, and compare medians - and run one binary several times as a control, to see how far identical runs spread. A difference inside that spread is not a finding.
? Why compile the feature out instead of turning it off in the scene? | A shader pays for code it never runs too: more registers, fewer pixels in flight. Compiling the code out measures that cost; turning the feature off in the scene only skips the branch.
! cmd:viewport device gpu; window Profiler | The views on the card with the Profiler: start Blendity with BLENDITY_VIEW_OFF=sh,lv,mask to compare
# One call for many (round 448)
The card's passes used to issue one draw call per object: 50,000 cubes sharing one mesh were 50,000 calls a pass, and the driver's work for each added up. Since round 448 neighbouring objects that share a mesh (and the way it is culled) are drawn as one instanced call: the card runs the same mesh once for each of them, and each reads its own colour, material and place. The picture is the same; a hundred cubes are one call, and another mesh between them splits the run in two. The CPU still builds the list of instances every frame - on 50,000 cubes that is now most of the frame, and keeping it is round 458's.
? Why can a different mesh in the middle of a row of cubes cost more calls? | An instanced call draws one mesh many times, so the run of cubes before it, the other mesh and the run after it are three calls.
? Does instancing change what the picture looks like? | No: each instance reads its own colour, material and place - the tests compare the card's picture with the CPU's pixel by pixel.
! cmd:viewport device gpu; benchscene cubes10k | 10,000 cubes sharing one mesh on the card (the Profiler's GPU block shows the frame)
# The overlays that wait for an edit (round 449)
The Scene view's overlays - collider wires, Light Volume boxes, reflection probe marks, wireframes, the selection outline - used to be recorded again every frame, though only an edit changes them while you orbit. Since round 449 they are recorded once and kept: as long as the selection, the view's switches, the bakes and the scene's change counter hold still, the same record is drawn again (the grid and what moves by itself - trails, handles, footprints - are still recorded each frame). The scene is checked for a change nothing announced every 8th frame, as the scene hash is. On 50,000 cubes the overlays went from 15-20 ms to under 3; verify mode records fresh and compares, and counts a difference as a stale picture.
? You orbit a scene and nothing in it changes. Which overlays are recorded again each frame? | Only what moves by itself - the grid, trails, the puppet's handles, footprints; the wireframes, colliders and outline are drawn from the kept record.
? Why is a bake part of the kept record's key? | A landed or cleared bake changes the Light Volume dots and the reflection probe marks, so the record made before it would be stale.
! cmd:viewport device gpu; benchscene cubes10k; overlay grid on | Orbit 10,000 cubes: the overlays cost little while nothing is edited
# Keeping what did not change (round 458)
Two more things the editor used to redo every frame are kept now. The card is sent a list of instances - one entry for each object's colour, material and place - and it was built again on every frame; since round 458 the list is kept while the objects, their materials and the textures hold still, and the card's own ids (its copy of each mesh and image) are asked again each frame, so an image that lands or a mesh sent under another id builds it again. Frames with lightmaps or probes, see-through or volume materials, Edit Mode's face highlight, vertex colours or live procedural textures still build the list each frame; a scene of plain objects is where it shows. And a big import's meshes go up to the card under a per-frame budget (the selected object's first), the view asking for another frame until all are there; a headless screenshot or a render waits for every mesh. Verify mode (BLENDITY_RENDER_CACHE_VERIFY) gathers the instances again each frame and compares them with the kept ones.
? You orbit 50,000 plain cubes. Which work is left each frame? | The camera's: the view matrices, the card's passes and what depends on the eye - the instance list itself is kept.
? Why is the card's id of each texture part of what makes the kept list valid? | The list holds the ids; a texture that landed since, or a mesh sent again under another id, would leave the list pointing at the old ones - so the ids are asked for again, and a changed answer builds the list again.
! cmd:viewport device gpu; benchscene cubes10k; window Profiler | Orbit 10,000 cubes: the Profiler's "instance arrays kept / gathered" row counts the frames that kept their list
)", "gpu"},
    {"Points, Lines, N-gons and Booleans", "Building from a vertex, SketchUp faces, combining solids", R"(
Blender can start a model from a single vertex. Ctrl+E (Blender's E) on a vertex grows an edge: a "wire" or loose edge that no face uses yet. Ctrl+E on that edge grows a face. Blendity keeps those wire edges in the mesh (Mesh::loose_edges), saves them, and lets the Screw modifier sweep them into a solid.
@ blender/source/blender/bmesh/operators/bmo_extrude.cc
# SketchUp's faces
SketchUp has no triangles or quads to think about: a face is any flat polygon, and drawing a line across it splits it in two. Blender can do the same with n-gons. Blendity's N-gon Mode shows a flat region of faces as the one face SketchUp would show: its inner edges hide and one click selects all of it. Merge Coplanar (Blender's Limited Dissolve) makes that one real n-gon. The Knife (K) draws a line between two points on a face's outline and splits it, snapping like SketchUp: endpoints green, midpoints cyan, anywhere on an edge red.
| | SketchUp | Blender | Blendity
| A face | any flat polygon | an n-gon | an n-gon (N-gon Mode hides coplanar edges)
| Split a face | Line tool | Knife (K) | Knife / Line (K)
| Merge flat faces | erase the edge | Limited Dissolve | Merge Coplanar
| Push a face | Push/Pull | Extrude | Push/Pull (P)
@ blender/source/blender/editors/mesh/editmesh_knife.cc
@ blender/source/blender/bmesh/operators/bmo_dissolve.cc
# Combining solids
Join (Ctrl+J) puts several meshes into one object; they still don't touch. A Boolean actually merges them: Union keeps the outside of both, Difference cuts the second out of the first, Intersect keeps only the overlap. The solver needs closed, watertight meshes. Blendity uses Manifold, the same library as Blender's default Boolean solver. Applying it removes the cutters; as a modifier, the cutter becomes a wire outline you can keep moving, and renders leave it out.
@ blender/source/blender/geometry/intern/mesh_boolean_manifold.cc
? Why does a Boolean need closed meshes? | It has to know which side of every face is inside the solid. With a hole in the mesh, "inside" isn't defined.
? You join a cube and a sphere that overlap. How many objects, and do their surfaces merge? | One object, but the two surfaces still pass through each other; only a Boolean Union merges them.
# Drawing onto faces
SketchUp and UModeler build models by drawing: a rectangle drawn on a face splits off a new face you can Push/Pull, a line across a face cuts it in two, and a profile pushed along a path (Follow) makes mouldings and pipes. Blendity's Draw tools do the same, snapping to corners (green), midpoints (cyan), edges (red) and faces (blue). Draw a polyline on the ground for a path, select a face and use Follow; or draw half a vase outline and Spin it. After every shape Blendity tidies what it drew: a new vertex that lands on an existing one welds to it, a corner on another face's edge joins that edge (no T-junction), and the lines you drew before stay where they are. A shape that would leave faces lying on top of each other is refused, the mesh as it was, with the reason in the log.
@ blender/source/blender/editors/mesh/editmesh_bisect.cc
? You draw a rectangle inside the top face of a cube. How many faces does the cube have now, and why? | 10: the top face becomes a ring of 4 faces around the new inner face, because a face here can't have a hole in it.
? You draw a rectangle on a face that has a checker texture and pull it up with Push/Pull. Where do the corners of the new faces get their UVs, and why does the checker stay where it was? | They are read off the face they lie in (barycentric in a triangle, bilinear in a quad, mean-value coordinates in other n-gons), and the walls get Extrude's strip at the face's texel density - nothing is invented, so the squares keep their size.
! cmd:create Shape: Stairs | Create parametric Stairs (change Steps in the Inspector)
! cmd:select Cube; edit face; draw rectangle | Draw a rectangle onto the Cube (click two corners on a face, then press P to Push/Pull it)
! cmd:create Plane; texture uvgrid; edit face; draw rectangle | A checker-textured Plane: draw a rectangle on it, then press P and pull - the squares stay the same size on the walls
! cmd:select Sphere; selectadd Cube; boolean difference modifier | Cut the Sphere out of the Cube as a live Boolean modifier
! cmd:create Shape: Box; edit face; ngon on | A Box in Edit Mode with N-gon Mode on
Click a flat region to select it as one face. Mark its visible outline as sharp and as a UV seam together when the shading break and texture cut should match. Use separate marks when they differ. Turn N-gon Mode off to select individual triangles.
? You draw a circle across the teapot's round body. Where does it go, and what happens if half of it hangs past the teapot's side? | Onto the surface: on a curved patch Draw projects the shape - each point lands where the view sees the surface, and the mesh is cut along it, so the circle's faces lie on the body, selected for Push/Pull. Hanging past the side, part of it misses the surface (or wraps behind what you see), so the projection is refused and the shape is drawn flat as before; the log says why (task 0437).
? View or Closest: which do I want? | View (the default) puts the shape where you see it, as if it were thrown at the surface from the camera - what you drew is what you get on screen. Closest puts each point at the nearest place on the surface, so the shape keeps its size around a bend you look at from the side. Tab switches while you draw; the hint line says which.
! cmd:create Teapot; edit face; drawproject view; draw circle | Draw a circle onto the Teapot's body (click its centre and its rim on the body; Tab before the second click projects to the closest point), then press P
? You draw a rectangle exactly over a corner and half an edge of a face. Does it leave doubled vertices or edges behind, and what happens to the face next door? | No: the new corners that land on existing ones weld to them, the faces flattened onto the old edge are dropped, and the corner in the middle of the neighbour's edge is joined into it - the neighbour gains a vertex there, with the UV in proportion - so no T-junction is left (task 0438).
# Solve Mesh
Meshes that were drawn on, imported or cut with Booleans can carry doubled vertices, a face drawn twice, or T-junctions: a corner that sits on another face's edge without being part of it, so the surface has a crack there. Mesh > Merge & Clean Up > Solve Mesh (editop solve_mesh) cleans the selection, or the whole mesh when nothing is selected: it welds vertices closer than the Weld Distance, joins T-junctions, drops doubled faces (a double-sided card - two faces back to back - goes too, on the whole mesh or when both are selected) and faces flattened onto a line, and merges flat faces - never across a UV seam, a marked seam or a material border. The toast says what it fixed and counts what is still on top of each other. F9 has the Weld Distance (it starts at 1e-4 of the mesh's size) and the Merge Angle, and re-runs it from the mesh as it was.
! cmd:create Cube; edit vertex; editop solve_mesh | Solve Mesh on a Cube (nothing to fix: the toast says so); then F9 for the Weld Distance and the Merge Angle
? You select half of a model and run Solve Mesh. A doubled vertex on the other half is left. Why, and how do you clean everything? | It works inside the selection only, so a seam you split on purpose elsewhere stays split. Deselect everything and run it again: with nothing selected it cleans the whole mesh.
? Solve Mesh finds two flat faces side by side but doesn't merge them into one. What stops it? | Flat faces merge only where the texture is continuous: if the UVs jump across the shared edge (a seam), the edge is marked as a seam or sharp, or the faces use different materials, merging would break the look, so the edge stays (task 0438).
)", "drawing"},
    {"Drawing in Perspective", "SketchBook's guides over the scene, and the model built from the construction lines", R"(
A drawing pad on a desktop, or the pen on a 2-in-1: Blendity draws the way a perspective drawing is constructed, and the construction lines are the model's. Nothing is guessed from the drawing: a solid is made when you ask, from the strokes that fix it, and stays yours to move, cut and pull.
# Rulers and guides
Open Window > Draw. Choose Ink, Erase, Canvas or Layers on the tab. With a pen, the pen's pressure is the width, its eraser end erases, Ctrl keeps a stroke freehand, Esc ends. More > Guides has SketchBook's aids - a ruler, an ellipse with its minor axis shown, three French curves, symmetry (X, Y, XY, radial) and 1-, 2- and 3-point perspective with draggable vanishing points - each snapping the stroke. When the pen lifts the stroke is corrected to what it meant: split at its corners, each piece a line, an arc, an ellipse or a smooth curve, pulled vertical, horizontal or onto a vanishing line, its ends joined to other strokes'. An arch is two lines and an arc that meet. Per layer: none, light, full (sketch correct).
| Guide | What a stroke does
| Ruler | Runs along its edge from wherever the pen touches
| Ellipse | Lies on it (line its minor axis up with a vanishing direction: a circle in that plane)
| French curve | Follows the template
| Symmetry | Its mirror or turns are drawn with it
| Perspective | Snaps to the line through the nearest vanishing point
! cmd:camera 35 -25 6; window Draw; draw source scene; sketchguide perspective 3 | Sketch on, with a 3-point perspective guide (orbit: the points follow the camera)
! cmd:sketchguide ellipse | The ellipse guide (drag its handles)
! cmd:sketchguide off; sketchguide symmetry radial 8 | Radial symmetry, eight ways
? You draw an arch with the pen - two uprights and a curve over them - and the lines come out wobbly. What does Blendity make of it when the pen lifts? | With the layer's corrections on, the stroke is split at its two corners and each piece is fitted: two straight lines and a circular arc that meet at the corners. A near-vertical line is made vertical; a line toward a vanishing point lies on its line. Ctrl keeps a stroke freehand, and so does a layer set to Freehand: the pen isn't pulled to the vanishing lines then (tasks 0223, round 318).
# The guide is the camera
The 3-point guide's points are the world axes' vanishing points as the camera sees them: orbit and they move. Drag a point and the camera turns to the nearest view that puts it there (the field of view too); a point no camera can reach leaves the camera alone. sketchguide follow off keeps a flat guide, as SketchBook's. In a front, side or top view an axis vanishes at infinity: its point is far out and the fan is parallel.
? With a 3-point perspective guide on, you orbit the Scene view. What happens to the guide's three points, and what happens when you drag one? | They move: they are the world axes' vanishing points as the camera sees them. Dragging one turns the camera to the nearest view that puts the point there (the field of view too), and the points settle on that camera's; a point no camera can reach leaves the camera alone (task 0224).
# Canvases in the scene
A canvas can be the picture plane or a plane in the scene: the ground (sketchcanvas ground), a face of a mesh under the pen (sketchcanvas face), or an axis plane through a point (sketchcanvas plane x|y|z). A stroke drawn on it is corrected in the plane's own metres - a half circle drawn in perspective is a true arc there - and sits in the scene from every camera. A line along the plane's axis becomes a construction line the Draw tools snap to; a line along a construction line lies on it. The active canvas shows its axes and a grid.
! cmd:window Draw; draw source scene; sketchcanvas ground | Draw on the ground (its grid shows)
! cmd:sketchcanvas plane z 0 0 0 | Draw on a wall through the origin, facing Z
! cmd:sketchcanvas view | Back to the picture plane
# Solids from the construction
More > Build > Build from Sketch (sketchbuild) makes solids from the strokes that fix them, 3-Sweep's way: a box from three lines meeting at a corner (two on the ground, an upright on a wall); a cylinder from two circles on parallel planes, a cone from a circle and a line from its centre; a sweep from two circles and a stroke between their centres; a face from a closed outline, pulled by a line along its normal through Push/Pull. Boxes and cylinders are F9 operators: Length X / Y / Z, Base Radius, Top Radius, Height and Sides are there to correct what the hand got nearly right.
! cmd:camera 35 -30 6; sketch on; sketchcanvas ground; sketchline 0 0 0 1.5 0 0; sketchline 0 0 0 0 0 1; sketchcanvas plane z 0 0 0; sketchline 0 0 0 0 0.8 0; sketchbuild box | A box from three construction lines at a corner (F9 for its lengths)
! cmd:sketch on; sketchcanvas ground; sketchcircle 2.5 0 0 0.5; sketchcanvas plane y 0 1 0; sketchcircle 2.5 1 0 0.4; sketchbuild cylinder | A cylinder from two circles, tapering (F9 for the radii and height)
! cmd:sketch on; sketchcanvas ground; sketchcircle -2 0 0 0.5; sketchcanvas plane z -2 0 0; sketchline -2 0 0 -2 1.2 0; sketchbuild cone | A cone from a circle and a line up from its centre
? You have drawn two ellipses on the ground canvas and on a plane a metre above it. How do you get a cylinder, and what if it should taper? | More > Build > Build from Sketch > Cylinder (two circles): the ellipses are circles in their planes, and the cylinder stands on the lower one's normal between them. Different radii make it taper - a frustum - and F9 has Base Radius, Top Radius, Height and Sides to adjust afterwards. A circle and a line up from its centre make a cone (task 0225).
# The drawing over the model
A picture-plane layer remembers the camera it was first drawn in and fades as you orbit away (all of it within 5 degrees, none past 30); More > Build > Sketch over the Model > Back to the Layer's View returns there. The last picture-plane stroke can be projected onto the face under it (a line on the surface), and a stroke on a face traced into a knife cut across the face - a closed outline is imprinted as a face inside - or into a curve object. While sketching, the selected meshes' edges show as a thin overlay to draw against; the ruler takes the edge under a point, the ellipse guide a circular face's picture.
! cmd:sketch overlay off | The edges overlay off
! cmd:sketch overlay on | ... and on
? You drew a panel line across a face of the model on the picture plane. How does it become part of the model? | More > Build > Sketch over the Model > Project the Stroke onto the Face puts it on the face's plane (a line on the surface), then Trace into a Cut makes it a knife cut across the face - or Trace into a Curve makes it a curve object. The drawing's own layer fades as you orbit away from the view it was drawn in; Back to the Layer's View returns there (task 0226).
# Lifting a scaffold
A whole scaffold drawn on the picture plane under the 3-point guide - a box, a cylinder beside it, their lines - lifts in one command (sketchlift): lines meeting at their ends share a point, a line drawn toward a vanishing point runs along that axis, and the depths are solved from that with the junction nearest the middle at the pivot distance. The result is a Scaffold wire object to build from, never a mesh. Lines toward no vanishing point, and parts tied to nothing, land where the gauge puts them.
? You drew a whole box-and-cylinder scaffold on the picture plane under the 3-point guide. How does it get into the scene? | sketchlift: lines meeting at their ends share a point, a line drawn toward a vanishing point runs along that axis, and the depths are solved from that with the junction nearest the middle at the pivot distance - a Scaffold wire object to build from with the Draw tools (task 0227).
)", "perspective"},
    {"Customizing the Editor", "The Wheel, panels anywhere, a shortcut for anything, UI files", R"(
Unity gives you layouts; Blender gives you workspaces and a keymap editor. Blendity has both and three more handles: the Wheel, docking into any window (or a second screen), and a UI file that saves the whole arrangement.
# The Wheel
Hold the pen's button (or press Tab over a view) and one radial menu opens with the tools, brushes and sizes of the mode you are in - the same ring in Edit Mode, Sculpt Mode and Paint Mode, so your hand learns one gesture.
! cmd:wheel | Open the Wheel
# Panels anywhere
Drag any tab onto another window to dock it, or past the editor's edge to float it where you let go (a second screen beside a drawing pad). A layout saves where everything is; the Layout dropdown's Save keeps yours.
! layout:Texturing | Try the Texturing layout
! layout:Stylized | Try the Stylized layout
# A shortcut for anything
Right-click a menu item: Assign Shortcut... takes the next key you press. From the console: shortcut <chord> <command>.
! cmd:shortcut list | List the shortcuts
# Guidance and spacing
In Edit > Preferences, try Brief tooltips, Status hints, Viewport labels and Roomier rows. Changes appear immediately and follow you across projects. Brief tips keep the opening explanation of ordinary help. Disabled controls still explain why. The question mark still opens Learn when hints are off. Viewport labels controls the extra Persp or Iso text in the Scene toolbar. You can still click the view gizmo to switch projection. Roomier rows adds space without changing UI Scale.
! cmd:preferences | Open Preferences and try Roomier rows. Reset Guidance restores these four defaults.
? How do I borrow a layout and keep my shortcuts and tools? | In Preferences, enter the UI file path and choose Load Layout Only. It takes just the main window arrangement. Load imports the complete UI configuration, including shortcuts and tools.
# UI files and modules
Preferences > UI file writes the layouts, shortcuts and panels to one file to share or restore; Window > Modules hides the windows you do not use, and each stage's layout shows its own tools first.
> [GEA1] ch. 10 Tools for Debugging and Development - the tools pipeline; the editor is the first tool
@ source/blender/windowmanager (Blender's workspaces, screens and keymaps)
? Where is the keymap editor? | Any menu item: right-click > Assign Shortcut..., or shortcut <chord> <command> in the console. Preferences > UI file saves the result with your layouts.
? A warning flashed over the Scene view and went. Where did it go? | It was a toast: three seconds over the view, longer while your pointer is on it. The Console keeps every line (the toast's text opens it), and when the warning knows its remedy the toast carries a Fix button that runs the command. A button you cannot press is dim; hover it and the tooltip says why.
? I started a bake and went on working. How do I know when it is done, or stop it? | The status bar's right slot shows every running job - its progress, the time it has run and an estimate left - with a Cancel; when it finishes a toast says so with the time. In the console, jobs lists them and jobs cancel stops one.
? I switched the keymap to Blender's, but the menus still say Ctrl+D. | They do not any more: every shortcut in a menu or a tooltip is read from the keymap preset you chose, so under Blender's the Edit menu says Shift+D. A label with no key means your preset does not bind that action; right-click the item to assign one.
? I went back five steps too many with Ctrl+Z. How do I see where I am? | Window > History lists every step with the current one marked; click any row to jump there, forward or back. The status bar's "Last:" opens it too.
? My pen has no wheel: how do I set Bevel's segments? | While the modal runs, ] and [ do what the wheel does; afterwards the field in Adjust Last Operation. Ctrl snaps a drag to the increment chosen beside the magnet, and in Push/Pull keeps the original face: the status bar's hint says what Ctrl does in the tool you are in.
? Where do I set the sky and the fog - Lighting or Render? | The Lighting window's Environment section is the one place; the Render window has an Open Lighting button where the second copy used to be. Every device choice (views, GI, render, denoiser) is read in the Render window's Render Devices section, where Auto is defined once.
? I paint with a pen: how do I pan the render, or take a point off a tone curve? | Drag the render image with the pen (a left drag pans; the wheel or a pinch zooms, a double tap fits). On a tone curve, Alt+click removes a point, as right-click does. Assign to Selection is a button in the Materials toolbar, and Export Textures... in the Textures toolbar packs the set for glTF, Unity, HDRP or Unreal.
? How do I set a key without reaching for the Animation window? | Your preset's Set Key chord (Shift+K under Unity and Unreal, Shift+I under Blender, S under Maya) keys every track at the playhead; , and . (Up and Down under Blender) step between keys; Ctrl+Shift+K toggles Record, and the Scene view wears a red frame and a RECORD badge while it is on. The palette lists all of them.
? I painted too much weight on the arm: do I switch brushes to take it back? | No: with the Add brush, hold Ctrl or turn the pen over - the eraser end subtracts, as in Paint and Sculpt. To bind a mesh to a skeleton, select the mesh alone and pick the skeleton from the Skin section's dropdown; Ctrl+clicking a bone in the Hierarchy still works.
? I typed a long console command and want it back. | Up in the command field recalls the commands you typed this session, Down goes forward (past the newest the field is empty). A command the console does not know is answered with the nearest ones it does: type meshmap and it offers meshmaps.
? I come from Photoshop and Substance Painter. Which keys do I keep? | Answer Photoshop & Substance in the welcome (Help > Welcome asks again) or pick the Adobe preset in Edit > Preferences > Keymap: B enters Paint Mode, E toggles the eraser, V is the Move tool, [ and ] step the brush size - and [ ] step every brush in every preset. Hard to read? Preferences > Theme > High Contrast.
? Is there evidence these changes make Blendity easier? | Model estimates, not yet a study: the keystroke-level model puts 19 frequent actions at 80.9 s before the pass and 54.65 s after, no menu shows a wrong shortcut, every tool mode has a hint, and the walkthroughs' failing steps fell from 24 to 7. The think-aloud study with artists is written (docs/hci/study-protocol.md) but has not been run.
? I added a sphere and it needs more segments. Do I delete it and start again? | No: the Adjust Last panel at the bottom left of the Scene view (F9) changes the sphere's radius, segments and rings, and the change stays the one undo step that added it. Unwrap's margin, Smart UV's angle and a drawn circle's segments work the same way.
? I export my rigged character for Unity and it arrives stiff. | Export to FBX or glTF (.glb): a mesh with a Skin modifier goes at rest with its skeleton, its weights and its rig's clip (the export option Armatures and Animation), its shape keys as blend shapes. OBJ, STL, PLY and USD write the mesh as posed.
! cmd:create Cube; create Armature; export fbx all Exports/Learn Rig.fbx | A cube bound to an armature (automatic weights) exported to FBX: Unity, Blender and Unreal read its skeleton and weights
? Can I make a surface without the Console? | Yes: GameObject > New Surface (or the Textures window's New > Surface on the Selected Object). A layer's menu gives the mask presets, Group with the Layer Below and Save as Smart Material; Bake Mesh Maps... opens a dialog with the size and samples.
)", "customize"},
    {"Sculpting", "Brushes, masks, polygroups, and four ways to add resolution", R"(
Sculpting is modelling by touch: a brush moves the vertices under it, falling off to the edge of its disc. ZBrush's pillars are here - brushes, masks, polygroups, Dynamic Subdivision, DynaMesh, ZRemesher (QuadriFlow) and Sculptris Pro (Dyntopo).
# Try it
! cmd:select Sphere | Select the Sphere
! cmd:sculpt on | Sculpt Mode on
! cmd:sculpt brush clay | The Clay brush - drag over the sphere
! cmd:sculpt symmetry x | Mirror X: both sides at once
# Masks and polygroups
Ctrl paints a mask that a brush cannot move; Ctrl+I inverts it; polygroups split the mesh into parts you can hide (H) and work on alone.
! cmd:sculpt mask clear | Clear the mask
# Resolution
- Dynamic Subdivision: a Catmull-Clark preview you sculpt through; the base mesh stays light.
- DynaMesh: the shell retopologized evenly from its winding number - two blobs merged into one skin.
- Quad Remesh: QuadriFlow's clean quads at a target count, sharp edges kept, on a worker.
- Dyntopo: the mesh tessellated under the brush as it moves - detail where you put it.
! cmd:sculpt dynamesh 64 | DynaMesh at 64
The pipeline order: sculpt > remesh > unwrap > bake mesh maps > paint. A remesh after painting throws the paint's UVs away.
> [FoCG] ch. 12 Data Structures for Graphics - the half-edge and the triangle mesh the brushes walk
> [GEA2] ch. 10 The Rendering Engine - why a game wants the retopologized quads, not the sculpt
@ source/blender/editors/sculpt_paint (Blender's sculpt mode, Dyntopo and the remeshers)
? Why remesh before painting? | The paint lives in the UVs' texels; a remesh makes a new mesh with new UVs, so the paint would have nothing to sit on. Sculpt, remesh, unwrap, bake, then paint.
)", "sculpt"},
    {"Painting the Surface", "Mesh maps, the layer stack, the brush, smart materials, export", R"(
Substance Painter's pipeline: bake the mesh maps, build a stack whose masks read them, paint on top, drop smart materials on, export the texture set as the engine wants it.
# Try it
! cmd:select Sphere | Select the Sphere
! cmd:meshmaps 256 8 | Bake the mesh maps (a worker: the status line tells)
! cmd:surface new Demo | A surface on the object
! cmd:surface add Fill | A Fill layer
! cmd:surface mask preset 1 edgewear | An edge-wear mask reading the curvature
! cmd:smat apply Worn Steel | A smart material on top
! cmd:paint on | Paint Mode: drag over the sphere
# What the pieces are
- Mesh maps: normal, position, curvature, occlusion, thickness, baked into the UVs - the generators' input.
- The stack: Fill and Group layers, each with a mask stack (Mesh Map through levels, Noise, Blur, Levels, Anchor); editing a layer redoes only what is above it, inside the edited rectangle.
- The brush: colour, roughness, metallic, height and emission by projection; a stroke one light undo step of the tiles it touched.
- Smart materials: a saved group whose generators read whatever maps the surface has.
! cmd:export textures gltf Exports/Demo | Export the texture set (glTF packing)
> [FoCG] ch. 11 Texture Mapping - UV space, texel footprints and why a seam needs dilation
> [GEA2] ch. 10.6 Materials, textures and shaders in the rendering pipeline
@ source/blender/editors/sculpt_paint/paint_image_proj.cc (Blender's Project Paint)
? The paint shows on the wrong side of a thin plate. | It should not: every texel is projected through the camera and depth-tested against what the view shows, so the far side is left alone. If it does, the plate is thinner than the depth tolerance - zoom in and paint again.
)", "paint"},
    {"The Hand-painted Look", "Light painted into the texture, a brush that behaves like paint", R"(
Blizzard's and Riot's textures carry their light in the colour: a value pass first, the light baked or painted, then brushwork on top, and a shader that does not relight it.
# Try it
! cmd:select Sphere | Select the Sphere
! cmd:surface new Painted | A surface
! cmd:meshmaps 256 8 | Bake its mesh maps
! cmd:paint bakelight | The light baked into a Multiply layer (the scene's sun as the key)
! cmd:paint on | Paint Mode
! cmd:paint brush bristle | A bristle tip
! cmd:paint wet 0.5 | Wet mixing: strokes blend as paint
# The pieces
- Bake Lighting: the maps' occlusion and a key direction into an Image layer you paint over; Bake Gradient the top-down value pass.
- Tips: Round, Flat (turns with your drag), Bristle (streaks); Jitter and grain for life; Smudge and Blend.
- Filters: Posterize for flat tones, Edge Shade for the edge highlight, Cavity for the crevices.
- The Hand-painted shading model: the texture as painted in every renderer, a rim and a painted highlight in the CPU raster; glTF writes it unlit.
> [FoCG] ch. 5 Linear Algebra and ch. 18 Color - value, hue and why the light can be premultiplied into the texture
> [GEA2] ch. 10.1 Foundations of Depth-Buffered Triangle Rasterization - the unlit path
@ source/blender/editors/sculpt_paint (Blender's texture paint brushes)
? Why does the engine wash out my painted light? | A lit material adds its own light on top. Set the material's Shading Model to Hand-painted: it shows the texture as it is, and the glTF carries KHR_materials_unlit so the engine does the same.
)", "hand-painted"},
    {"Stylized Environments", "Strokes as geometry, foliage and scatter, a painted sky and fog", R"(
A Ghibli-styled scene is cards with painted alphas whose normals are faked so a bush reads as one volume, props scattered by hand, a painted sky and fog carrying the palette.
# Try it
! cmd:layout Stylized | The Stylized layout
! cmd:strokeobj on | The Strokes tool: click a surface for a card, drag with Ribbon for a strip
! cmd:strokeobj canopyfill 1 200 0 2 0 | A canopy of 200 cards round (0, 2, 0)
! cmd:strokeobj grass 40 0.25 1 | Grass on the ground under the pointer
! cmd:scatter Sphere | Scatter spheres: dab on the ground
! cmd:set world.Fog 1 | Fog on
# The pieces
- A Stroke object is one mesh rebuilt from its cards and ribbons, with custom normals: Own, Surface, or Canopy (away from a centre).
- Scatter places children sharing the source's mesh by density; a Paint layer's coverage keeps them off a path; merge joins them for export.
- The World's Sun Disc, Horizon Band and Fog are the same in the Scene view, the GPU view and renders.
> [FoCG] ch. 15 Curves - the ribbon's strip along a path; ch. 11 Texture Mapping - the alpha-cut card
> [GEA2] ch. 10.4 Visual Effects and Overlays - particle and card systems, fog as a post effect
@ source/blender/editors/gpencil (Blender's Grease Pencil strokes)
? Why fake the normals on foliage cards? | Each card is flat, so lit on its own it reads as a flat sprite; pointing every card's normal away from the bush's centre makes the light fall over the bush as over one sphere - the trick every hand-painted game uses.
)", "stylized"},
    {"Drawing like SketchBook", "The Draw tab as a sketchbook: one toolbar, a canvas you turn, brushes and the puck", R"(
The Draw tab works the way SketchBook Pro does: the drawing fills the tab, one slim toolbar runs along the top, the canvas zooms, pans, turns and flips under the pen, and the brushes float beside it with the puck for their size and opacity. The strokes stay lines - Lift and Build from Sketch still work on them.
# The canvas
The wheel zooms about the pointer; a middle-drag or Space held with a drag pans; Shift with either turns the canvas (Ctrl: 15 degree steps); two fingers pinch, pan and twist; Home, a double middle-click or the zoom button fits. More > Flip Canvas mirrors it, to see the drawing fresh. Tab hides the toolbar and the palette (Tab or Esc brings them back). More > Source > Paper draws on blank paper instead of the scene.
! cmd:layout Drawing; window Draw | The Drawing layout, the Draw tab in front
! cmd:draw view zoom 2; draw view turn 30 | Zoomed in and turned (Home fits again)
! cmd:draw source paper | Blank paper
! cmd:draw view fit; draw source scene | Back to the scene, fitted
? You want to draw a small detail of a face, with your hand at its natural angle. What do you do, and what happens to the strokes you drew before? | Zoom in with the wheel over the detail, then Shift+middle-drag (or Shift+Space+drag) to turn the canvas to suit the hand; Home fits it again. Nothing moves in the drawing: the zoom, turn and flip are the pad's view, and the strokes keep their places on the picture.
# Brushes and the puck
The toolbar's Brush shows the palette: Pencil, Pen, Inker, Felt Pen, Marker, Airbrush, the Eraser and the Stroke Eraser. Drag the puck sideways for the size and up or down for the opacity; double-click a tile for Brush Properties (edge, what the pressure drives, the smallest width, steadiness). A see-through stroke is composited once, so it doesn't darken where it crosses itself. The Eraser cuts what it crosses - a line erased in the middle becomes two - and the Stroke Eraser takes strokes whole. Over the pad: B the last brush, E the Eraser, [ ] the size, Shift+[ ] the opacity, B held and dragged the puck at the pen.
! cmd:layout Drawing; window Draw; sketch brush Marker | The Marker: half see-through, pressure on its opacity
! cmd:sketch brush Airbrush | The Airbrush: wide, soft and faint
! cmd:sketch brush Eraser | The Eraser: drag it across a line to cut it
? You shade with the Marker and the overlapping parts of one stroke come out darker in other apps. Here? And how do you rub out only the middle of a line? | A Marker stroke is drawn into its own picture and composited once, so it has one tone where it crosses itself (two strokes do build up, as markers do). The Eraser cuts: drag it across the middle and the two ends stay as two strokes; the pen's eraser end does the same.
# The Wheel on the pad
Space tapped over the pad, or the pen held still on it for half a second, opens the Wheel's draw set - the Pencil, Inker, Marker and Eraser, the Ruler, Fit and Hide Tools, and More - SketchBook's marking menu in Blendity's Wheel. Its slices are yours to change (Preferences > Wheel).
? You want your references beside the drawing while you draw. How, and where do they live? | The Board (Window > Board, or the Drawing with References layout, which puts it beside the pad): drop images from the system, paste a screenshot with Ctrl+V or drag them from the Project window; move, scale and turn them by their handles. It keeps itself in Assets/Boards a second after each change and opens again next time; images from outside the project are copied into Assets/Textures/References.
? Your pen display has a dial. How do you make it zoom the canvas - or change the brush's size instead? | Leave the dial on its default key pair (Ctrl- / Ctrl+): over the pad it zooms about the pen. Or set it to the mouse wheel in the tablet's driver and pick More > Wheel / Dial > Brush Size (or Turn the Canvas, or Brush Opacity); Ctrl with it still zooms. The express keys' Photoshop shortcuts work too: B, E, [ ], Ctrl+0 to fit, Space held to pan.
? With the pen in hand and no keyboard, how do you switch to the Eraser and back? | Hold the pen still on the pad for half a second: the Wheel opens with the Eraser on it; flick toward it and lift. Do the same for the brush you were drawing with.
)", "sketch"},
    {"Papers", "Drawing on pages of your own, not in the scene", R"(
The Draw tab's Paper source is a page of its own: a paper, kept in Assets/Papers. What you draw there isn't in the scene - the Scene and Game views show nothing of it and take no pen while the pad is on Paper, and a paper's perspective guide never turns a camera. Keep as many papers as you like; each has its own undo and saves itself a second after a change.
# Papers
More > Source > Paper opens the paper you used last (or a new one). More > Paper makes a New Paper, opens another, duplicates or deletes one (to the system's trash). The pad shows the paper's name, with * until it is saved. Ctrl+Z over the pad or the Layers window undoes on the paper, not in the scene.
! cmd:layout Drawing; window Draw; draw source paper | The pad on Paper
! cmd:paper new Practice | A new paper named Practice
! cmd:paper list | Your papers, in the Console
! cmd:draw source scene | Back to the scene's own sketch
? You sketch a character on Paper, then switch the source to the Scene Camera. Where did the sketch go, and what happens to the strokes you had drawn over the scene before? | The sketch is still on its paper (Assets/Papers), shown again when the source is Paper and that paper is open; the scene's own sketch, drawn on the camera before, is back as it was - a paper never changes it.
? You turn on a 2-point perspective guide on a paper and drag its vanishing points. Does the Scene view's camera move? | No: a paper has no camera. Its guide is its own and stays where you put it; the scene's guide and the Scene camera are left alone. On a camera source the guide follows the camera, as before.
? Why are Place in 3D, Build and Lift greyed out on Paper? | A paper isn't in the scene - there is no camera or depth for its strokes. Switch the source to a camera to draw in the scene and build from the strokes.
# Papers on the board, and the board exported
A reference board can hold your papers beside your images: Boards > New Paper Here or Add Paper, or More > Paper > Pin to the Board. The board shows the drawing and keeps it up to date; double-click it to draw on it again. Boards > Export... writes the board, the selection or the view as a PNG, a JPEG or a one-page PDF, in the background and at full sharpness.
! cmd:layout Drawing with References | The pad and the board side by side
! cmd:board newpaper | A new paper on the board
? You keep a character's references and three sketches of it. How do you get them in one place, and send the whole sheet to a friend? | Put the images and the papers on one board (Boards > Add Paper, or New Paper Here, or drag a .paper from the Project window); each paper shows its drawing. Then Boards > Export... > Format: PDF (or PNG) > Export...: one picture of the whole board, written in the background.
)", "papers"},
    {"Blender's Shader Nodes in the Textures Window", "The texture stack with Blender's node ideas: presets by theme, Mapping", R"(
A Blendity texture is a stack of layers, not a node graph: each layer is what one or a few of Blender's shader nodes do, in the order they are stacked. A generator is a texture node (Noise, Voronoi, Wave, Checker, Brick, Gradient), a filter a converter (Color Ramp, Levels, Hue / Saturation, Invert), and a layer's Blend is a Mix node's mode.
# Presets by theme
New lists the presets by theme: Basics, Architecture, Floors & Wood, Nature, Sky & Weather, Metal & Fabric and Stone. The anime ones sit with their subject.
! cmd:window Textures | The Textures window
! cmd:newtex Marble Marble | A Marble texture, from the Stone theme
# Mapping
Every pattern generator has Blender's Mapping node folded after its fields: Map Offset moves the pattern, Map Rotation turns it, Map Scale repeats it across the tile. Seamless keeps whole repeats and quarter turns, so the tile still meets itself when it repeats on a wall.
! cmd:settex Marble L0MapScaleU 2; settex Marble L0MapScaleV 2 | The marble's pattern twice across the tile, both ways
# Perlin Noise and Blender's other texture nodes
Perlin Noise is a layer of its own: Ken Perlin's gradient noise, with Detail for finer octaves and Turbulence for sharp creases (veins, fire). Noise has Blender's Musgrave types under Type, Voronoi its features (F1, F2, Distance to Edge...) and distances, Wave rings and saw or triangle profiles; Magic, White Noise and Gabor are generators too. All of them repeat without a seam.
! cmd:newtex Clouds2 Perlin Noise | A Perlin Noise texture
! cmd:settex Clouds2 L0Turbulence 1 | Turbulence: the noise folded into creases
# Converters: ColorRamp, Map Range, Math, RGB Curves
Blender's converter nodes are filters here. The Color Ramp is a gradient bar: click it to add a stop, drag a stop to move it, drag it off the bar to remove it; Constant gives hard bands. Map Range, Clamp and Math work on one plane - the height, roughness, metallic, mask or the albedo - Math with a value or another plane. RGB Curves bends each colour channel; Separate Channel puts one into the mask for the layers above.
! cmd:texlayer Clouds2 add Color Ramp | A Color Ramp on Clouds2's noise
! cmd:settex Clouds2 L1Stops 0 0.1 0.1 0.1, 0.45 0.45 0.45 0.5, 0.6 0.85 0.85 0.9 | Three stops: dark, middle, light
! cmd:settex Clouds2 L1Interpolation Constant | Constant: hard bands, a toon look
# Mix modes and the Principled extras
A layer's Blend has Blender's Mix modes - Darken, Lighten, Difference, Soft Light, Linear Light, and Hue, Saturation, Color and Value in HSV. A PBR material's folded Principled group adds Subsurface (skin, wax, leaves), Sheen (cloth), Coat (lacquer, car paint) and Anisotropic (brushed metal, hair).
! cmd:newtex MixDemo Noise; texlayer MixDemo add Checker; settex MixDemo L1Blend Soft Light | A Checker over a noise in Soft Light
! cmd:select Sphere; matset Coat 1; matset CoatRoughness 0.03 | The sphere's material lacquered: Coat 1, a sharp highlight on top
? A red car needs its glossy clear-coat highlight over a softer paint, and a velvet chair a soft glow at its edges. Which fields? | The car's material: Coat 1, Coat Roughness low (0.03), over a base with Roughness 0.4 - the coat's sharp highlight sits on the paint's soft one. The chair's: Sheen 1 (Sheen Tint a lighter colour of the fabric) - the glow at grazing angles.
? In Blender you would run a Noise Texture into a ColorRamp set to Constant to get three hard tones. Here? | Add a Color Ramp layer above the noise; click the bar where you want a third tone (a stop of the ramp's colour there), pick each stop's colour under the bar, and set Interpolation to Constant. Input: Height reads the noise below.
? You want cracked dry mud: dark lines where cells meet, lighter in the middle of each. Which layer and settings? | A Voronoi layer with Feature: Distance to Edge - 0 on the borders between cells (Edge Color there), rising toward each cell's middle (Color); Cells sets how many. For tiles with straighter sides use F1 with Distance: Manhattan (diamonds) or Chebyshev (squares) - Distance to Edge always measures straight, as Blender's does.
? In Blender you would put a Mapping node between Texture Coordinate and a Noise Texture to make the noise twice as fine and turned. Where is that here, and why might Scale 1.5 come out as 2? | In the Noise layer's Mapping group: Map Scale U and V 2, Map Rotation as you like. With Seamless on, the scale is a whole number of repeats (and the turn a quarter turn), so the tile's edges still meet - 1.5 would leave a seam where the tile repeats. Turn Seamless off for a one-off picture.
)", "nodes"},
    {"Fog with a Volume Material", "Surface Type Volume (Fog): a mesh's inside as fog, Blender's Principled Volume", R"(
In Blender, fog is a Principled Volume plugged into a material's Volume output: the mesh bounds a medium that light scatters in. In Blendity it is a Surface Type: **Volume (Fog)** hides the mesh's surface and fills its inside. A box around a room is a foggy room; a sphere is a cloud. The mesh must be closed - a fog on a mesh with holes says so above its fields.
# The fields
Fog Density is how thick it is per metre: 1 dims what is 1 m behind it to about a third, 0.1 is a light haze. Fog Color is the light it scatters (white mist, brown smoke). Fog Anisotropy above 0 sends light forward, so the fog glows toward the sun and shows shafts; Fog Emission makes it glow by itself; Fog Density Noise breaks it into wisps.
! cmd:select Cube; material Fog | The Cube made fog with the Fog preset: its surface gone, its inside a haze
! cmd:matset FogDensity 1.5; matset FogAnisotropy 0.6 | Thicker, and scattering forward: brighter toward the sun
# Which renderer shows what
F12 with Path Tracing draws the fog truly: light scattered inside it, its soft shadows, shafts through a window. The views show its thickness only - how much it hides of what is behind. GPU path tracing and the GPU views don't have volumes yet; a scene with fog is drawn on the CPU and the status says why. The presets Fog, Smoke and Mist are a quick start.
? You want light shafts from a window into a dusty room. What do you make, and how do you see the shafts? | A box filling the room with a Volume (Fog) material: a low Fog Density (0.05-0.2), Fog Anisotropy around 0.6 so the light scatters forward, and a sun through the window. The shafts are lighting, so render with Path Tracing (F12) - the views show only the haze.
? Above your fog's fields: "This mesh is open", with 4 open edges. What went wrong and what do you do? | The fog is on an open mesh - a Plane, or a box with a face deleted - so a ray that enters never meets the far side. Use a closed mesh: Make Faces (Close Holes) in the Tools window fills the holes, and Select Non-Manifold finds them.
? Blender lets one material have both a glass surface and smoke inside. How do you do that here? | With two meshes: the glass shell with a Glass material, and a slightly smaller copy inside it with a Volume (Fog) material such as the Smoke preset. A material here is either a surface or a fog.
)", "volume"},
    {"Working Faster with Textures and Materials", "Reset to Default, Add Layer's search, the preview up to a layer", R"(
The Textures and Materials windows have a few habits from Blender and Substance that save time.
# Reset to Default
Right-click a field's name (Scale, Roughness, Fog Density...) and pick Reset to Default: it goes back to the value a new layer of that type, or a new material, starts with - Blender's Backspace over a field.
! cmd:window Textures | The Textures window
! cmd:newtex Practice Noise; settex Practice L0Scale 12 | A noise texture with its Scale pushed to 12: right-click Scale's name to reset it
# Finding a layer
Add Layer starts with a search: type part of a name ("noi", "ramp", "curve") and only those stay. Without a search the layers sit under Blender's node groups - Texture, Pattern, Color, Converter, Filter, Mask & Wear.
# Seeing one layer's part
Alt+click a layer's name - or its menu's Preview Up to Here - and the preview shows the stack only up to that layer, with a line over it saying so; Alt+click it again for all. A layer that changes nothing says why at the end of its row - Opacity 0, or no Writes switch on.
# Materials of a kind
The Materials window's Of Type... makes a material from a preset, grouped: Basic, Glass, Metal, Stylized and Volume (fog, smoke, mist). A texture tile that no material uses yet says "not used".
? You pushed a Voronoi's Randomness to 1 and its Cells to 40 and don't remember what they were. How do you get them back without undoing everything since? | Right-click each field's name and choose Reset to Default: each goes back to a new Voronoi's value, the other edits stay.
? A stack of six layers looks wrong and you suspect the third. How do you see what the stack looks like up to it? | Alt+click the third layer's name: the preview shows the first three only (a line over it says "Up to ..."). Alt+click it again to see all six.
? A Levels layer is on but nothing changes, and its row says "Writes nothing". What now? | Every Writes switch of it is off, so it changes no output: open the layer and tick Writes Albedo, Writes Roughness or whichever it should change.
)", "texture-tools"},
    {"Flatten to the Camera (the 2D Look)", "Camera Flatten: depth squashed toward the camera, shaded as modelled", R"(
Anime games such as Guilty Gear Xrd look drawn partly because their characters are flattened toward the camera: the depth along the view is squashed about a point in the body or the head, so perspective no longer swells the nose or a hand reaching toward you. The picture is the shape an artist would draw, and the lighting stays as modelled.
# Camera Flatten
Add Component > Rendering > Camera Flatten. Amount is how much of the depth goes (0.5-0.7 is usual; 1 is a flat card). Pivot is what stays put: the middle of the object (and the meshes below it), its origin, or an object or a bone - drag the head bone from the Hierarchy onto Pivot Object, or pick it with the circle at the field's right, so the face keeps its place. Direction toward the camera follows the line from the eye to the pivot; View Axis uses the view's forward.
! cmd:select Sphere; flatten 0.6 | The Sphere flattened toward the camera: look at it in the Game view
! cmd:flatten pivot origin | About its origin instead of its bounds' middle
! cmd:flatten pivot object Cube | About another object (the Cube): what you'd drop on Pivot Object
! cmd:flatten lens 85 | The Sphere drawn through an 85 mm lens of its own while the camera keeps its own (Mode: Focal Length)
! cmd:flatten lens off; flatten -0.5 | Below 0 the depth is stretched instead: forced perspective, a punch swelling at the camera
# Where it shows
The Game view, F12 and Camera Preview show the flattened shape; the Scene view keeps the true one, so you model as usual. On a character's root it reaches every mesh below; a child with its own Camera Flatten (a separate face mesh) uses that. `flatten preset anime` puts 0.6 about the head bone on the selected root.
? Your character's nose looks too long when the camera is close, as a wide lens would draw it. What do you add, and where? | Camera Flatten on the character's root, the head bone dragged onto Pivot Object, Amount about 0.6: the depth toward the camera is squashed about the head, so the near parts no longer swell. The Scene view still shows the true model.
? With Amount at 1 the lighting still looks round. Why isn't it flat too? | Only where things are drawn changes: the shading reads the true shape's normals, so the light and the toon bands stay as modelled - that is what keeps the 2D look from looking like a cardboard cut-out.
? A character punches at the camera and the fist should swell as in a drawn action shot. What do you set? | A Camera Flatten on the arm (or the fist's mesh) with Amount below 0 - -0.5 keeps half again the depth toward the camera - or Mode Focal Length with a short lens such as 14 mm; the Scene view keeps the true arm.
? The face and the body are one skinned mesh and you want the face flatter than the body. Can you? | Not with one mesh: a Camera Flatten reaches whole meshes. Split the face into its own mesh object below the root and give it its own Camera Flatten with a higher Amount - a child's own one wins.
)", "flatten"},
    {"Shapes by the Camera's Angle", "View Angle Shapes: shape keys that come in as the camera turns, as a 2D artist corrects each view", R"(
A drawn character is corrected for every view: in profile the mouth slides to the side of the face, from below the chin shortens, the hair's silhouette changes. Guilty Gear Xrd does it in 3D with shape keys that come in by the camera's angle - View Angle Shapes does the same.
# A row a correction
Add Component > Rendering > View Angle Shapes on the head mesh (or the character's root). Each row names a shape key and an angle - Yaw 0 is the reference's front, 90 its right, Pitch 90 above - with a Range at full weight and a Falloff to fade out. Mirror also fires it from the other side, on the _L / _R key when the mesh has one.
! cmd:select Cube; viewshape add Side 90 0 20 25 1 | A row on the Cube: its "Side" key from the right (the Cube needs a shape key of that name to show it)
! cmd:viewshape list | The rows, in the console
# The reference
Reference is the object the angle is measured from: drag the head bone here, so the angle follows the head when it turns. Empty: the object itself. The Inspector's line under the rows says where the Game camera is and what the rows give there; Add Row at the Game Camera's Angle starts a row from the view you are looking through.
# Where it shows
The Game view, Camera Preview and F12 show it; the Scene view keeps the model as it is, so you model and sculpt the corrections as plain shape keys. The view's weights add to the key's own, so an animated expression still plays.
? In profile your character's mouth sits on the cheek as a 3D model would show it, not at the edge as drawn. What do you make? | A shape key sliding the mouth to the face's edge, and a View Angle Shapes row for it at Yaw 90 (Mirror on for the other side), the head bone as the Reference.
? The correction pops in suddenly as the camera turns. What do you change? | The row's Falloff: the degrees over which it fades out past its Range - larger is smoother.
? You see the corrected mouth in the Game view but not in the Scene view. Is that a bug? | No: the Scene view keeps the model as it is, so you can edit it; the camera views - the Game view, Camera Preview, F12 - show the corrections.
# A lattice facing the camera
For a correction no shape key covers - a jaw that reads too narrow in one shot - put a Lattice round the head, tick Align to Camera and give the head a Lattice modifier naming it. In the camera views the box turns to face the camera, so its X points move the silhouette left and right on screen and its Y points up and down, whatever way the camera looks; the Scene view keeps the model, and the box's own rotation doesn't count (its place and size do) - edit the points watching the Game view. Key the points to keep the correction to one shot.
! cmd:create Lattice; set Lattice.AlignToCamera 1 | A Lattice facing the camera in the camera views
? With Align to Camera on, why doesn't the lattice change anything in the Scene view? | It shapes what the camera sees: out of the camera views it moves nothing, so the model you edit stays true.
)", "shapes"},
    {"Animating Any Property", "Insert Keyframe on any field, materials and visibility, Record and Add Property", R"(
Almost everything in the Inspector can be animated: the Transform, a light's intensity and colour, a camera's focus, a modifier's amount, a material slot's Base Color, Roughness or Emission, shape keys, and whether the object is shown (Active).
# Try a motion on your character
Open Window > Animation > Motion Library and choose Walking Loop. Start on the neutral skeleton, then select a character and choose Selected Rig. Hover over the target name to check the bone map. If a wrist moves the wrong hand, return to Animation, correct Puppet > Handle Bones and try again.
Drag the frame slider to scrub. Toggle With Travel to walk in place. Save New Clip writes a separate file under Assets/Animations. Repeat with Friendly Wave on the same character. Cancel Audition leaves the scene and saved clips alone.
# Wave while walking
In Window > Sequencer, drag the walk and wave onto separate tracks. Set Object on both bars to the same uniquely named character. Select the wave bar and choose Motion Layer > Upper Body. Scrub through the overlap and watch the feet follow the walk.
Set Fade In and Fade Out in sequence frames. Lower Layer Weight for a smaller wave. For individual joints, select Custom Mask and reopen Motion Layer to choose Custom Bones. Both clips need all three rotation axes on each affected bone. Bake New Clip saves the combined motion before IK and leaves the original clips intact.
# Keying a field
With a clip on the object's root (the Animation window's clip menu makes one), right-click a field's name and pick Insert Keyframe - or press I over it, as in Blender. A diamond after the name marks a field that is animated; it is filled on a frame that has a key.
! cmd:select Sphere; anim new SphereLook | A clip on the Sphere
! cmd:anim key . "Material 0.Roughness" 0 0 0.2; anim key . "Material 0.Roughness" 0 30 0.9 | Its material goes from glossy at frame 0 to rough at frame 30
# Record
With Record on, whatever you change in the Inspector is keyed at the playhead - not only what is already animated. Each change is one undo step.
# Add Property
The Animation window's Add Property lists everything by group - Object, Transform, each component, each material slot - with a search at the top: type "rough" or "color".
? You want a lamp to flicker: its Intensity going up and down over two seconds. How? | Select the lamp (or its root), make a clip in the Animation window, then at a few frames right-click Intensity in the Light component and Insert Keyframe after setting a value - or turn Record on and just drag Intensity at each frame.
? A door should vanish at frame 40 and come back at 80. Which property? | Active (Add Property > Object > Active, on the door - not on the clip's root itself): key it on (1) before, off (0) at 40 and on at 80; its keys are Constant, so it switches rather than fades.
? You animated the roughness of a material and another object changed too. Why? | The two share the material asset: an animated material is the material itself. Give the object its own (the slot's New Material) before animating it.
)", "animation"},
    {"The Books and the References", "Two PDFs, one reference list, and what the licence means", R"(
Blendity has two books, written once (round 409), in the repository's docs/ folder and attached to every release on GitHub (not inside an installed Blendity): Blendity-Architecture.pdf, how the software works - its layers, one frame and one edit, the scene and the renderers, the bridges, the agentic development lifecycle with its diagrams and artifacts, how it is built, tested and released - and Blendity-User-Guide.pdf, the editor stage by stage for an artist coming from Unity, Blender, Maya, 3ds Max, SketchUp, Unreal or Adobe's tools. Each release attaches both. The manual (docs/MANUAL.md), the architecture notes and this tab stay the living record: where they and the books disagree, the files are newer.
# One reference list, generated
Every paper, book, manual, standard and library used anywhere in Blendity is in the books' References chapter, by kind, with the pages where it is cited. The list is not typed twice: tools/make_books.py reads the "> " and "@ " lines of these lessons, research/FEATURES.md and licenses/README.md, merges them with a hand-written list and writes refs.bib; three index tables tie the code (Index A), the documents (Index B) and these lessons (Index C) to their references. A check fails when an entry is never cited or a citation has no entry, so the list cannot drift.
| Where it is cited | What it is
| A lesson's "> " line | a book's chapter, a paper, a manual page
| A lesson's "@ " line | the Blender source file the piece mirrors
| research/FEATURES.md | the paper a feature was built from, its source file and its test
| licenses/README.md | every library with its version and licence
| CREDITS.md | the people and products whose work Blendity follows
# What the licence means
The source is GPL-2.0-or-later, the same as Blender's; the executables are GPL-3.0-or-later, because they combine that source with Apache-2.0 libraries (Embree, OpenImageDenoise, MikkTSpace, the sky evaluation ported from Cycles) and Apache-2.0 combines with GPL version 3, not version 2 alone - Blender's own situation. Code copied from Blender's tree keeps its licence in licenses/; code ported from it keeps the origin's notice in its header (src/render/sky.cpp); ideas read from other programs (lilToon's lighting formulas, the CATS plugin's tools, Cascadeur's physics) are credited, with no code in the tree. The scenes, meshes, textures and renders you make are yours: the GPL covers the program, not its output.
# Written with an AI, under a person's review
Emiliano Manalo directs Blendity. Anthropic's Claude Code assisted through 1.0.0 and OpenAI Codex assisted from 1.1.0 through 1.2.3, including code, tests and manuals. Copyright belongs to Emiliano Manalo and contributors. Commit trailers credit the development tools. Optional AI Inbetweening downloads a model and runs it locally. Blendity collects no usage telemetry. Preferences > Updates controls daily version checks. Even with those off, missing libraries and MoonRay can trigger separate GitHub availability checks before download. Choose Never ask in each offer to stop its reminders. Collaboration shares permitted project data with peers. Git pushes transfer commits and author details to the remote. See docs/AI_DISCLOSURE.md and docs/PRIVACY.md.
> [GEA1] 1.6 Tools and the Asset Pipeline - why an editor documents its pipeline and its sources
? A paper you read became a feature. Where must its citation go so the books pick it up? | In a lesson's "> " line or research/FEATURES.md's row (and in the code's comment for the reader): tools/make_books.py --bib reads the lesson lines and the tracker into refs.bib, and --check fails until a chapter or an index cites the new entry.
? Why are the executables GPL-3.0-or-later when the source says GPL-2.0-or-later? | The executables combine the source with Apache-2.0 libraries and the Cycles sky port, and Apache-2.0 is compatible with GPL 3 but not with GPL 2 alone; the "or later" clause lets the combination go out under version 3, as Blender's binaries do.
? You modelled and rendered a product shot in Blendity. Who owns the render? | You do. The GPL covers the program, not what it makes.
! cmd:manual | Open the manual (the books are in the repository's docs/ and on the Releases page)
! lesson:18 | The References lesson: the papers behind the features
! cmd:libs | Which of Blender's libraries this build uses, each with its licence in licenses/README.md
)", "books"},
    {"Where the Time Goes", "The frame, the jobs, the badge, and the suite that measures them", R"(
Blendity promises one thing about speed before any other (ADR 0105, round 411): while a job runs - a bake, a render, a remesh, an import - no editor frame takes more than 50 milliseconds, and the views keep their last picture. An operation that can't be split (a Boolean, a save) may take one frame of at most 100 milliseconds; anything longer runs on a worker, listed in the job tray with its progress, time left and Cancel. Unity's editor makes the same promise with its background importers and progress bars; Blender shows a job's progress in its status bar.
# Reading the frame
The Profiler window (Window > Profiler) draws the last 240 frames with 60 and 30 fps lines, and breaks the frame into the Scene view, the Game view, the shadow map, the UI and presenting; its GPU block says which view the card drew and why one fell back to the CPU. `perf status` in the Console prints the same in one line: the last frame, the mean of the last 60, the worst of the last 240, the parts, the running jobs, and where the views draw.
| Part | What it is
| Scene view | the 3D picture: hashing (did anything change?), gathering (the draw items), the rasterizer or the card
| Game view | the camera's picture, with its filters (bloom, vignette, grading) over it
| GPU views: the CPU's share | round 415: what the editor does around the card's passes - the instances gathered, the baked corners (sent once since round 415), the see-through triangles sorted, the render call; the Profiler's GPU block and `--windowed-check` list them
| Deferred | work run at the frame's end: an import's busy step, a dialog opening - counted in the frame since round 411
| UI, present | the panels and text; the picture handed to the window
# The CPU badge
The Scene view's bar shows a CPU badge whenever the views draw on the CPU although the card was wanted - because no GPU could be opened, or because this view holds something the card can't draw yet (a toon axis material, a live procedural texture seen close up, a Camera Flatten, a retro filter's rasterizer stage). Hover it for the reason; `viewport status` prints it; Edit > Preferences > Viewport Device chooses. Before round 411 the badge showed only when the card was absent, and a refused view hid in the Profiler. Since round 414 (ADR 0108) a see-through toon material, a Volume, the Principled extras and a texture over 2048 a side no longer refuse the view: the card draws them nearly and the status says "approximated: ..." - no badge, since the view is on the card - and the Profiler's GPU block lists each view's approximations and counts the objects. A VRChat world's Scene view, which one transparent lilToon material had sent to the CPU, stays on the card.
# The allocator
Every object, mesh copy and undo step is memory asked for and given back, millions of times a minute. Since round 419 (ADR 0112) the Windows build with Blender's libraries hands that to oneTBB's allocator, the one Blender itself uses: most operations in the suite run 10-50 % faster, an undo of 10,000 objects in 34 ms instead of 47. The dependency-free build keeps the system's allocator. `libs` names the one this build has; developers can build with Tracy (`BLENDITY_TRACY=1`) to see each frame's parts in Tracy's viewer.
! cmd:libs | The libraries in this build, and its allocator on the "Memory:" line
? Why isn't the faster allocator in the dependency-free build? | That build is the one with nothing but Blendity's own code and the system: anything else comes with Blender's libraries, which you choose to install.
# Every operation, ranked
`blendity_stress --only operations` runs every console verb, every keymap action and every window on three scenes - the starter scene, a Unity-world stand-in and 10,000 cubes - each in a fresh editor, and ranks them by the longest frame around them. Round 418 worked through its list: the Materials window reads its files and shades its previews on every core, the Modeling Tools window's scatter list no longer grows with the square of the objects, a material is found by its file's name, a screenshot is written on a worker, and the meshes a big Separate or an import makes are prepared for drawing on every core.
! cmd:perf status | Where this frame's time went
? What does the sweep measure for each operation? | The operation's own time, the frame after it and the longest of the three frames that follow, in a fresh editor on each of three scenes; anything over 50 ms is on the list.
# What the scene file holds
A .scene file is text: objects, components, materials and small meshes as lines you can read and diff. Since round 417 (ADR 0111) a mesh of 4096 vertices and corners or more goes in as one binary chunk - its arrays as they are in memory, inside the text - because formatting and parsing a 500k-face mesh as decimal numbers cost more than everything else in a save or an open (76 MB of text against 32 MB of data). The rest of the file is unchanged, a scene without a big mesh is byte-identical to before, and Scene > Compress still compresses the whole file. A file saved with such a mesh opens in this build or newer. The exporters (OBJ, PLY, STL) and importers (PLY, OBJ) write and read on every core since the same round; an OBJ lists one normal and one UV per distinct value at a vertex, as Blender's does.
! cmd:benchscene sphere50k | A 50k-face sphere: a mesh this size goes into the scene file as one chunk when you save
! cmd:perf status | The frame's parts - the Profiler window shows the same over time
? Why is a big mesh binary when the rest of the scene file is text? | Formatting and parsing half a million vertices as decimal numbers cost more than everything else in a save or an open, and the text was three times the data; the objects, components and materials stay text because people read and diff those.
# Measuring with marks
A script's stopwatch: `perf mark <name>` prints the time since the last mark, the frames in it and the longest frame - so a headless run (`Blendity --headless-screenshot out.png --cmd "open world.unity" --cmd "perf wait" --cmd "perf mark open"`) reports each step; `perf wait` steps frames until no job, render or bake runs, since a script's lines run with no frame between them. tools/bench_world.py runs a whole VRChat pipeline that way on a real project - import, open, Unity's numbers and lightmaps, a bake, F12, the exports - and the views' frames through --windowed-check.
# On a worker
Since round 412 (ADR 0106) a render and a bake never run inside the frame. F12 takes a snapshot of the scene in the frame it starts - the meshes held, the materials copied, the lights, the world and the shadow map copied - and a worker draws or samples from it alone, so you can keep orbiting, selecting and editing while the Render window fills in; the rasterized picture is the same, pixel for pixel, as the one the main thread drew before. Generate Lighting is one job through four phases (the lightmaps, the probe volume, the Light Volumes, the Reflection Probes) with its progress in the tray; Bake Textures the same; Render Animation writes its frames behind the renders. The tray's Cancel (or Stop in the Render window) stops any of them at its next slice and keeps what is safe to keep: a stopped render shows the samples it had, denoised; a cancelled bake keeps the reflection probes and volumes it finished and your old lightmaps.
| Job | What the main thread still does | What the worker does
| F12 rasterized | the snapshot (one short frame) | the deferred pass, depth of field, the filters, the supersample, the two passes of a transparent render
| F12 path traced | the snapshot | the scene build, every sample pass, the picture after each pass, the denoise
| Generate Lighting | gathers the scene's copies, the probes' box, the volumes' grids, the probes' places | the layout, the texels, the filter and dilation, the probe volume, the volumes, the six faces of each reflection probe
| Bake Textures | copies the mesh and its materials | the texels, the padding, the four PNGs
| Subdivide, DynaMesh | copies the mesh | the operator; the result lands as one step (round 413)
| a slow modifier stack (a Decimate on a big mesh) | copies the object | the stack; the old mesh shows until it lands - the tray says "Evaluating"
| Save | clones the scene (copy-on-write) | the text and the file
| Open, Import | nothing until it lands | the parse and the textures; the swap or the objects in the landing frame
| Export | copies the items, holds the meshes | the texture bakes and the writer
`jobs` in the Console lists what runs; `jobs cancel <name>` stops one. The Profiler's GPU block still shows a traced render's devices and times from what the worker publishes.
# The suite
blendity_stress --only responsiveness runs every heavy operation headless with the views open and records the longest frame while it ran; --only operations is the inventory sweep: every console verb (one real invocation each), every keymap action and every window on three scenes, ranked by the frame they cost; --only world_like is the Unity-world stand-in (`benchscene worldlike`: 600 parts, 70 lights, 300 textures, see-through toon, glass, fog, the camera's filters). tools/perf_suite.py runs them, compares every row with stress/results/baseline.md and writes docs/PERFORMANCE.md's Pass 16 tables. A measurement is never a unit test's assert (ADR 0056): a slow machine is a note in a row, not a red build.
> [GEA1] 2.3 Profiling Tools, 10.8 In-Game Profiling - a frame's budget and where it goes
> [GEA1] 4.3 Explicit Parallelism, 4.8 Some Rules of Thumb for Concurrency - work off the frame on workers
? A bake is running and the editor stutters at 10 fps. Which promise is broken, and where do you read the number? | ADR 0105's: no frame over 50 ms while a job runs. The Profiler's graph (Window > Profiler) or `perf status` shows the worst frame; the responsiveness stress rows name the operation.
? The Scene view's bar shows CPU although you have a GPU. What does the tooltip tell you? | Why this view is on the CPU: either no GPU could be opened, or something in view the card can't draw yet (the reason named, e.g. a toon axis material); `viewport status` prints the same.
? `viewport status` says "approximated: a see-through toon material without its band edges and painted maps". Is the view on the CPU, and will F12 show the same? | No - the view is on the card (round 414, ADR 0108): that material is drawn nearly rather than refusing the whole view. F12 is exact: it uses the CPU's formulas, so the render shows the band edges and the maps.
? You want the time an import takes, step by step, from a script. Which command? | `perf mark <name>` after each step: it prints the milliseconds, the frames and the longest frame since the last mark.
? The Profiler's GPU block says the card's passes take 1 ms but the GPU path 30. Where does the rest go, and which line tells you? | On the CPU, around the passes: the line "GPU views: the CPU's share" - the instances, the corners, the see-through triangles, the render call - splits it (round 415). Before that round a lightmapped world's corners were rebuilt and sent every frame - 24 of those 30 ms; they stay on the card now.
? You add a Decimate modifier to a 500,000-face mesh. What do you see in the next frame, and why? | The mesh as it was, and "Evaluating <object>" in the tray (round 413, ADR 0107): a stack predicted slow is evaluated on a worker from a copy of the object; the result is adopted when it lands and the views draw it then.
? You press F12 on a big scene and keep orbiting the Scene view while it renders. Where is the render being made, and what happens if you edit a mesh meanwhile? | On a worker, from a snapshot taken in the frame the render started (round 412, ADR 0106): the meshes are held, so an edit writes a copy and the render keeps the shape it started from; the picture lands in the Render window when the worker is done.
! cmd:render | Render on a worker: the tray lists it while the editor stays responsive
! cmd:jobs | List the jobs running and what each can be told
! cmd:perf status | Print the last frame's parts, the jobs and where the views draw
! cmd:viewport status | Where the views draw, and whether the CPU badge shows
! cmd:window Profiler | Open the Profiler
# Pass 17's quick wins: work moved off the frame or split across cores
Some waits were one job done one piece at a time. An exported Unity package is now compressed a megabyte block per core (zlib with Blender's libraries, joined into one stream as pigz joins them): SideRail's package 18.7 s to 3.2 s. The Budget reads a texture's size and whether it can hold alpha from its file's header instead of decoding it, and only decodes when Unity's own settings depend on its texels. An import copies its model and textures into Assets on its worker, so the frame it lands in only makes the objects: an OBJ's 69 ms frame to 7 ms. Generate Lighting decodes its materials' image files on every core before it freezes them for the worker: SideRail's starting frame 6 s to under a second.
? Exporting a Unity package used to take 20 seconds on a world and now takes 3. What changed, and is the file any different for Unity? | The compression runs on every core, a block a core, the blocks joined into one stream (pigz's scheme); the package is still one ordinary gzip stream Unity reads as before, a little smaller (zlib's dynamic Huffman codes).
! cmd:budget pc | Count the scene against VRChat's PC limits (texture sizes from the files' headers)
# A soak: what thirty minutes of random input finds
A short test passes where a long one fails: the soak (round 433) runs the editor fuzz for as many minutes as BLENDITY_FUZZ_MINUTES says - random clicks, drags, wheel turns and keys across the whole window - and prints the process's memory each minute, with the undo history's share. Its first run crashed twice, on bugs no shorter test had reached: a scroll area dragged to a negative height with nothing in it divided by zero, and the status bar's Undo read the last step's name after the click had undone it - the stack was empty by then. A debug build's failed assertion now breaks into the crash handler, so the report shows the stack where it failed. Thirty minutes later, fixed: no crash in 194,633 frames, and the memory rose once, to 1.3 GB, and then stayed flat for 26 minutes - not a leak. The soak's columns rule out the usual suspects: the scene, the undo history and the texture cache were all small.
? A soak's memory climbs from 240 MB to 1.3 GB in four minutes and then stays there for twenty-six. A leak? | Not a steady one - a leak keeps climbing. A rise then a plateau is something held while it is open, or a cache at its cap; the soak's line names the scene's, the undo history's and the texture cache's bytes beside the working set, so you can rule each out.
? A fuzz crashes in a release build with a divide by zero, but the line it names makes no sense. What do you run next? | The same fuzz (same seed) in a debug build: its checks catch the real fault earlier - here an empty vector's back() - and the assertion hook prints the stack where it failed.
! cmd:benchscene cubes50k | Build 50,000 cubes to measure a big scene
! cmd:perf status | Print the last frame's parts and the jobs
# A change counter: knowing nothing changed without looking
Every view asks each frame whether the scene changed since its last picture, and until round 435 the only way to answer was to look: hash every object - its transform, its materials, its modifiers, its light - and compare. Shinano's views spent a millisecond a frame on that; 50,000 cubes four. Now every path an edit goes through - a move, an object made or deleted, a component added, a mesh or a material changed, an Inspector field, `set`, a clip - adds one to a single counter, and while the counter holds still the views keep the last hash instead of walking the scene. A counter is only as good as the paths that bump it, so it is checked rather than trusted: every eighth frame the scene is walked anyway, and a walk that disagrees with the kept hash is a writer the counter missed - counted in the Profiler's "Scene hashes kept / missed" row, and drawn at once. While the scene changes on its own (Play, a playing clip, a stroke, Live Link) every frame walks.
? A view keeps its hash while a change counter holds still. A script writes a light's colour straight into the field, past every setter. What does the user see? | The old colour for at most seven frames: the eighth frame's check walks the scene, finds a hash that disagrees, counts a miss and draws the new one. The fix is a bump where that writer writes - not a stale picture for good.
? Why does the counter make the scene hash cheaper on frames where you only orbit the camera? | The camera isn't part of the scene's hash (the view key adds it separately), so orbiting moves no counter: the scene's hash is kept and only the view's own key changes.
! cmd:benchscene cubes50k | Build 50,000 cubes, then open the Profiler and watch "Scene hashes kept / missed"
! cmd:perf status | Print the last frame's parts
# Walks that skip: an idle frame at 50,000 objects
An editor does small chores every frame: rebuild a procedural shape whose settings changed, fit a collider whose Fit to Mesh was ticked, keep a camera's focus on its target, find the objects that show an icon. Each chore is a walk over every object, and each walk is cheap - until the scene has 50,000 objects, when four of them took 22 ms of a frame in which nothing at all had changed. With the change counter (the lesson before) each walk remembers the counter it last ran at and skips while it holds still; like the scene hash, it walks anyway every eighth frame, so a change the counter missed is late, never lost. The views' draw items are kept the same way: turning the camera around an unchanged scene gathers nothing. Per-window timing - each docked window's own time, in the Profiler's frame and the windowed check - is what showed where the idle frame went.
? Four chores each walk every object every frame. Why does a scene of 50 objects never show it, and 50,000 does? | The cost grows with the objects, not with what changed: 50 objects make each walk microseconds; 50,000 make each several milliseconds, every frame, even when nothing is edited.
? A kept list of draw items holds pointers to meshes. What goes wrong if an edit replaces a mesh without moving the counter, and how long can it last? | The kept item points at the replaced (possibly freed) mesh until something moves the counter or the every-eighth-frame check walks the scene and finds the hash changed - at most seven frames in a window, every frame headless.
! cmd:benchscene cubes50k | Build 50,000 cubes; the idle frame is what the Profiler shows with nothing touched
# Finding a frozen frame: which part was it?
A frame that freezes the editor for 700 ms is easy to see and hard to place. Round 433 saw one while SideRail path-traced and blamed the render; round 437 made `perf mark` name the parts of the longest frame since the last mark - the longest 577.7 ms, of it the Scene view 573.9 and the GPU path 568.5 - and the blame moved: warmed up, a path-traced render never froze a frame for more than 34 ms. The long frame was the first one after opening the scene, when the views decode every texture and send every mesh and texture to the card at once. Two fixes followed from knowing that: F12 now loads the textures it needs on a worker before it starts (a cold start went from 861 ms to 47), and a scene opened on a worker decodes its textures there. Measure where the frame went before deciding what to fix - the suspect in the log is often the bystander.
? A render's log line says the longest frame was 698 ms. Why is that not enough to blame the render? | It says when, not what: the frame could hold the render's start, a view's first upload, a toast, anything that ran that frame. The frame's parts (Scene view, GPU path, render start, UI...) say which.
? Decoding a scene's textures inside its import, instead of in the first frame after it, was tried and kept out. Why? | The import itself holds the main thread: the textures made it 773 -> 1,624 ms. The worst frame went from 1.76 s to 1.62 s - the stall moved instead of going away. Decoding off the main thread (an open's worker, F12's worker) is what removes it.
! cmd:perf reset | Start a mark; do something; then `perf mark` names its longest frame's parts
! cmd:jobs async on | A headless script's jobs on workers, as the window runs them
# Who holds the memory? Count it by subsystem
A soak that ends at 1.3 GB says the editor is big, not who made it big. Round 445 gave every cache a byte count and made `perf memory` print them next to what the process holds: the scene, the undo history, the texture cache, the renderers' scratch, the views' planes and pictures, the shadow maps, the lightmaps, the path tracers, the procedural textures - and the bytes no account names. The soak's report prints the same line every minute and on every frame that grows the process by 20 MB. The holder was none of the usual suspects: a 4096 x 4096 procedural surface evaluated on a worker held 738 MB of planes while it ran, and the finished images (six of them with their mips, 448 MB) sat in a cache that had no limit. That cache now has a budget, and drops the least recently used images that only it holds. Count first; the guess (the undo history, the textures) was wrong.
? A soak's memory is flat after minute 4 at 1.3 GB. Why is that not yet a leak, and what would make you call it one? | A leak keeps growing with the work; flat means something holds a fixed amount - here a cache with no limit and the images of the biggest surface. It is a leak if the number keeps rising while the scene and its caches stay the same size.
? The cache now drops only images that nothing else holds. Why not simply drop the oldest? | An image a material shades with is in use: dropping it from the cache would not free it, and the next frame would evaluate it again. Only an image the cache alone holds frees memory when dropped and costs nothing until something asks.
! cmd:perf memory | One line: each subsystem's bytes, the process's working set, and what no account names
# A bake's noise, measured
How noisy is a bake? Round 463 answers with one number and no reference: bake the scene twice with different random samples (`lighting seed 1` before the second bake; the layout is the same, so the texels line up), save both with `lighting save`, and run `lighting noise <folder A> <folder B>`. Grain is one bake's noise per texel, relative to its light: half the difference between the two bakes, as a share of their mean. Blotch is the same after the difference is averaged over each texel's 7 x 7 neighbours in its own chart - the slow noise a filter leaves behind, which is what reads as blotches on a wall. The numbers come for all the pages, for each page and for the five objects with the most blotch, and are written as noise.json inside the second folder. They measure what is left after the denoiser, so they compare filters too; they cannot see bias, because a bias both bakes share cancels in the difference - that stays the job of a long reference and of the comparison with Unity. The seed is a measurement setting: it isn't saved, and a bake at another seed doesn't make the lighting out of date. `lighting seed 0` brings back the normal bake, bit for bit.
? Two bakes of one scene at the same seed give grain 0 and blotch 0. Is the bake noise-free? | No: the same samples give the same texels, so the difference is zero whatever the noise. Noise shows only between different seeds.
? A wall's blotch is high but its grain is low. What does the wall look like, and what would fix it? | Smooth, large patches of brighter and darker light rather than speckle: the filter removed the per-texel noise but left the slow part. More samples lower both; a filter that averages over wider areas (as OIDN's does) lowers the blotch.
? Both seeds share a wrong light level on a wall, so grain and blotch read 0.01. Does 0.01 mean the wall is right? | No: noise is measured from the difference of two bakes, and what both share cancels. Brightness is checked against a long reference or against Unity's own lightmaps.
! cmd:lighting seed 0; bake | 1. Bake at seed 0, and wait for the bake to finish (the tray says when) before the next step
! cmd:lighting save NoiseA overwrite | 2. Save that bake as folder NoiseA (only after the bake has finished)
! cmd:lighting seed 1; bake | 3. Bake again at seed 1, and wait for it to finish
! cmd:lighting save NoiseB overwrite | 4. Save this bake as folder NoiseB (only after the bake has finished)
! cmd:lighting noise NoiseA NoiseB; lighting seed 0 | 5. Print the grain and blotch of the two bakes (noise.json and a picture of the worst objects land in NoiseB), and go back to the normal seed
Where the noise comes from (round 464): a texel lit by many small lamps sends emitter samples toward them, and until now it chose each sample's lamp by its share of the whole scene's light - a lamp at the far end of a tunnel, or facing away, drew as many samples as the one beside the texel. A light tree groups the emissive triangles by place and facing and picks down the tree by what each group can give this texel (its power, distance and facing), so the samples go where the light is. Both ways are unbiased: the mean is the same, the noise is less. `lighting tree off` bakes the old way for comparison.
? A tunnel has 40 lamps; a texel sits next to one. With the light tree, which lamps get its emitter samples? | Mostly the near lamp and the ones facing it: the tree weighs each group by its power over the squared distance and by how it faces the texel. Far and back-facing lamps still get a few samples (never none while they could light it), so the result stays unbiased.
? Does the light tree know that a lamp is behind a wall? | No: it sees positions, power and facing, not walls. A lamp around a corner still draws samples if it faces the texel; the shadow ray finds the wall.
! cmd:lighting tree off; bake | 6. Bake with emitters picked by power alone (the old way), wait for it, then save and measure as in steps 2-5
! cmd:lighting tree on | 7. Back to the light tree (the default)
Spreading the samples (round 465): plain random numbers clump. A texel's 512 directions land thick in one patch of the hemisphere and leave a gap in another, so the average wobbles more than it must. The bake now draws a texel's samples from an Owen-scrambled Sobol sequence (Burley 2020): the first 2^k points fill the square so that every cell of area 2^-k holds exactly one, and a count that is no power of two is still evenly spread. Each texel scrambles the sequence with its own seed (so neighbours don't repeat one pattern, and `lighting seed` still gives independent samples), and the texel's gather, emitters, sky and soft shadows each take their own stream so they don't correlate. Deeper bounces keep plain random numbers. It is unbiased like the random way: the mean is the same, the noise is less. `lighting sampler random` bakes the old way for comparison.
? Sobol's first 256 points put exactly 4 in each cell of an 8 x 8 grid, and random numbers do not. Does that make the sobol bake darker or brighter? | Neither: both are unbiased, so over many bakes they average to the same light. Sobol's points vary less from the even share, so a single bake lands nearer that average - less noise, the same level.
? Why does each texel scramble the sequence with its own seed instead of every texel using the same points? | Identical points in neighbouring texels would repeat one pattern of error across the wall - a fixed structure the filter cannot tell from detail. A different scramble per texel turns it into unstructured noise the filter removes.
! cmd:lighting sampler random; bake | 8. Bake with plain random numbers, wait for it, then save and measure as in steps 2-5 and compare with the sobol bake's grain
! cmd:lighting sampler sobol | 9. Back to Sobol (the default)
The filter (round 466) is told how noisy each texel is. While baking, every texel keeps the spread of its own samples - the gather's rays, the emitter and sky samples, the lights it kept by chance - and the filter averages a texel with its chart neighbours only as far as their difference could be that noise: a noisy dark corner is smoothed, a contact shadow or a sharp sun shadow (no noise at all: one ray decided it) stays as it is. A firefly - a texel far brighter than its neighbours, by about as much as its own noise allows - is brought down; a lamp's steady glow is bright too, but far above its noise, and stays. `lighting denoiser atrous` bakes with the old filter for comparison.
? A sun shadow's edge on a courtyard floor: why does the new filter keep it sharp where the old one blurred it? | The shadow ray decided each texel's sun light exactly (fully lit or not), so its measured noise is zero; the filter only mixes texels whose difference could be noise, and here none could. The old filter blurred all the direct light by one texel whatever its noise.
? A texel is ten times brighter than its neighbours. When is it brought down, and when does it stay? | It is brought down when that excess is within a few of its own measured deviations - a lucky ray that found a bright lamp. It stays when the excess is far above its noise - a steady glow that every sample saw.
! cmd:lighting denoiser atrous; bake | 10. Bake with the old A-Trous filter, wait for it, then save and measure as in steps 2-5
! cmd:lighting denoiser variance | 11. Back to the filter guided by measured noise (the default)
Many lamps (round 484): with more than eight Baked point and spot lights, a texel does not send shadow rays to all of them. It estimates each lamp's light without shadows and keeps each with a chance that grows with its share - about eight lamps a texel - counting a kept lamp's light that many times more, so the average is right. The price is noise of its own kind: a texel that happened to keep ten lamps is brighter than its neighbour that kept six, and more samples do not thin it, because each texel decides only once. `lighting pick off` bakes with every lamp at every texel (slower, none of that noise), `lighting pick 16` keeps about sixteen; the log says how many lamps a texel kept by chance and dropped. Measuring the same scene both ways, as in steps 1-5, says how much of its blotch the picking makes.
? A hall has 72 Baked lamps and its bake is blotchy. You raise the indirect samples from 512 to 2048 and the blotches stay. Why? | The blotches come from which lamps each texel kept by chance, and a texel decides that once however many samples it takes. More samples thin the bounced light's noise, not this one; `lighting pick off` shows the bake without it.
? `lighting pick off` makes a bake cleaner. Why is it not simply the default? | Every texel would send shadow rays to every lamp - 72 instead of about 8 - and most of them toward lamps that give it almost nothing. The picking spends the rays where the light is; the fix is to pick with less noise, not to stop picking.
! cmd:lighting pick off; bake | 12. Bake with every Baked lamp at every texel, wait for it, then save and measure as in steps 2-5
! cmd:lighting pick on | 13. Back to about eight lamps a texel (the default)
Specks (round 486): a speck is a small round spot that one bake has and the next has not. A texel's gather sends its rays over the whole hemisphere; when only two or three of a thousand meet a small bright patch, the texel's light is those few rays, and whether it got two or four is luck. The filter should spread such a texel into its neighbours, and it did not: since round 465 it took a Sobol-sampled texel's noise for an eighth of what its samples measured (at 1024 samples), which is right for light that fills the hemisphere - evenly spread samples do average better than their spread says - and wrong for light a few rays carry, which even spreading does not help. So the lucky texel passed for steady light and stayed. The bake now asks each texel how many of its samples carry its light - its light squared over its samples' measured noise - and trusts the even spreading only as far as that count goes: a texel lit by a handful of rays is read at its samples' own noise and smoothed, a texel lit from everywhere is read as before and keeps its detail. `lighting variancescale on` bakes the old reading for comparison, `off` takes the samples' own noise everywhere (it blurs detail in dim places); the gathered light is the same whatever the word.
? Two texels are equally bright. One is lit by the sky through a wide window, the other by three rays that found a small lamp. Which one may the filter smooth more, and why? | The second: three rays is luck - another bake would give it one or six - so its neighbours' average is a better answer than its own. The first got its light from hundreds of samples that agree; its own value is good and smoothing it would only lose detail.
? Round 484 measured a world whose bake had more specks at 2048 samples than at 1024. How can more samples make a bake worse? | The samples did not: the filter's trust in them did. It scaled the measured noise down with the sample count, so at 2048 samples a texel lit by two lucky rays looked even steadier than at 1024 and was left alone. The scale is right only for light that many samples share.
! cmd:lighting variancescale on; bake | 14. Bake with rounds 465 to 485's reading of the noise, wait for it, then save and measure as in steps 2-5
! cmd:lighting variancescale auto | 15. Back to the reading by the samples that carry the light (the default)
)", "profiling"},
    {"Blockout: pieces that build one mesh", "Boxes, cylinders and spheres that add or cut, and one mesh that follows them", R"(
A Blockout is a room, a wall, a building made the way a level designer blocks one out: not by editing a mesh but by placing pieces - boxes, cylinders, spheres - that add to the shape or cut from it. The Blockout object carries the result, one closed mesh; the pieces are the objects below it and the only thing you edit. Move, turn, scale or resize a piece, switch it off, delete it, drag it under another parent: the mesh is made again from the pieces, on a worker, so the editor never waits for it.
# Try it
! cmd:blockout new | A Blockout with one 2 m box: GameObject > Blockout > New Blockout (the piece "Box" is selected)
! cmd:blockout add cylinder subtract 0.5 3 | A cylinder of radius 0.5 that cuts a hole through the box (Subtract)
! cmd:blockout info | What was built: pieces used, faces, the path taken, the time
! cmd:blockout set cell 0.05 | A finer grid for the field path (a build without Blender's libraries meshes every cluster by it)
# The pieces
- Add joins a piece to the mesh; Subtract cuts it out of everything added, whatever the order they sit in.
- A piece has no mesh of its own: it shows as a wire when it or its Blockout is selected (orange: Add, yellow: Subtract). Click the result in the Scene view and the piece that made that face is selected.
- Pieces keep their transforms: a turned parent turns its pieces; the Blockout moved, turned or scaled as a whole moves the mesh without a rebuild.
- Edit Mode is refused on a Blockout: its mesh is rebuilt from its pieces, so a hand edit would be lost. Move or resize the pieces instead.
- The Inspector's status lines say how the last build went: pieces used and skipped (with why), faces, the path (exact or field), and any places the field path could not resolve - lower Field Cell for those.
? A Blockout has a box and a cylinder cutting a hole. You drag the cylinder with the Move gizmo. Does the Scene view's mesh follow every frame of the drag? | It follows as builds land: each frame the pieces change, the mesh is asked for again on a worker, the build that is running finishes and is shown, then the newest state is built - so the mesh is one build behind the piece, never half done. The wire of the piece follows the cursor at once.
? Why does Edit Mode refuse a Blockout instead of turning it into an ordinary mesh? | The pieces are the document and the mesh is derived from them: converting would drop the pieces, and any edit made to the mesh would be overwritten by the next rebuild. Move or resize the pieces; a later round adds Bake to Mesh for when you want an ordinary mesh.
@ source/blender/modifiers/intern/MOD_boolean.cc (Blender's Boolean modifier with a Collection of operands)
)", "blockout"},
    {"Rooms: air, walls, doors and windows", "A piece that is a room, rooms that merge or keep their walls, openings and Intersect", R"(
A room is a Blockout piece whose shape is its air - what you walk in - and which brings its own walls, floor and ceiling. Put two rooms so their air overlaps and they become one connected space: the wall between them is gone exactly where the air is shared. Doors and windows are cuts with a sill and a head height that sit on a wall. Everything is still derived: change a thickness or move a room and the mesh is made again.
# Try it
! cmd:blockout new | A Blockout to build in
! cmd:blockout add room box 4 3 4 | A room with 4 x 3 x 4 m of air: its walls, floor and ceiling make the closed shell around it (the Blockout's Default Wall Thickness, 0.2 m, fills all three)
! cmd:blockout set wall 0.3 | A thicker wall for the selected room (also floor and ceiling; Open Top leaves the ceiling out)
! cmd:blockout add room box 4 3 4 | A second room, put at the same place: the two airs overlap completely, so the walls between are gone
! cmd:blockout add door | A door in the first wall of the selected room (point at a wall in the Scene view first to put it there instead)
! cmd:blockout add window 1.2 1.5 0.9 | A window 1.2 m wide, from a sill at 0.9 m up to 1.5 m
! cmd:blockout add box intersect 3 10 10 | An Intersect piece keeps only what is inside it: the whole building is cut to this box
! cmd:blockout set walls keep | The selected room keeps all its walls even inside another room (Walls: Keep walls)
# Rooms
For a turning staircase, choose L stairs. Drag the run, width and landing handles, then change the turn direction in the Inspector. Use a Portico for rows of posts with a roof or a Pergola for spaced rafters.
- Merge with neighbours (the default): every room's air clears the walls of the rooms it overlaps. Keep walls: only the room's own air clears its walls, so it stands as a closed box inside a bigger room.
- Add pieces stay solid inside a room - a column from floor to ceiling is one piece with both. A room cannot be carved out of a solid Add block; a Subtract piece does that.
- A room's Operation is ignored (greyed in the Inspector, its help says why). A room with no thickness at all only clears the rooms it overlaps, and the status line says so.
- A door or window is a box that cuts through the wall it stands in, sized by Width, Head (top) and Sill (bottom) above the floor line it stands on, as deep as the wall plus 0.1 m either side. Moving it afterwards is moving any piece.
- A room draws its air and, fainter, its shell; an Intersect piece draws violet. Thickness is measured square to the room's own sides in the Blockout's space, so a scaled or turned room keeps the wall that was set.
? Two rooms overlap by half. One is Merge, one is Keep. Which walls are where the airs overlap? | The Keep room's walls stay where its own air is clear of them, and inside the other room it keeps all six; the Merge room's walls are cleared by both airs. So the Keep room stands as a closed box inside the Merge room's space, and the Merge room's own walls are open into it only where the Keep room's air is not.
? You add a column (an Add box) from floor to ceiling in a room. Is it cut away with the room's air? | No. The air removes room walls only, so the column stays and is one solid with the floor and the ceiling; there is no face where it meets them.
? A door's Sill is 0 and its Head 2.1. What does the wall look like? | A door-shaped opening from the floor up: two jambs and a head, with no step. A window with a sill leaves wall below it, so it has four faces and no hole in the wall's faces.
@ source/blender/modifiers/intern/MOD_boolean.cc (Union, Difference and Intersect: what a room's walls and an Intersect piece are built from)
)", "rooms"},
    {"Dragging rooms out", "Handles on a piece's faces, snapping to the other pieces, the Room tool, and F9", R"(
Typing sizes is exact but slow. A selected Blockout piece shows a small square on each face: pull one and that face moves while the opposite face stays where it was, the way a box is stretched in SketchUp or UModeler. The Room tool goes further: you drag the footprint of a room on the ground or on a face, move the mouse up for its height, click, and the room is there - with its walls, floor and ceiling, in the active Blockout.
# Try it
! cmd:blockout new | A Blockout with its one 2 m box selected: six squares sit on its faces
! cmd:blockout handle +x 1 | The same as pulling the +X handle 1 m outward: the box is 3 m wide and its other face has not moved (Undo is one step)
! cmd:blockout room 6 0 10 4 3 | What the Room tool's two drags make: a room 4 m wide and 4 m deep, 3 m high, standing on the ground (the Blockout of the selected piece takes it)
! cmd:blockout handle wall 0.1 | The room's extra handle sits outside its nearest wall: pulling it changes the wall's thickness and nothing else
! cmd:tool room | The Draw Piece tool (Shift+R, the Draw Piece switch in Modeling Tools > Create > Blockout, the menu): drag a rectangle, then click for the height; Esc leaves
# Handles
- A box has six, a cylinder its top, bottom and side, a sphere one on its surface; a room's faces move its air and one more handle, outside the nearest wall, moves the wall; a door or window has both ends (the width), the head and the sill.
- Shift pulls both opposite faces about the centre. Ctrl turns snapping off. Esc or the right button puts the piece back exactly. One drag is one Undo step; the mesh follows the drag a build behind.
- A face lands on the grid step (the toolbar's), and within a few pixels of another piece's face or corner it lands flush: the two faces become one plane in the result, with no face between them.
# Scaling
- The Scale tool and S on a piece change its own numbers - Width, Height, Depth, Radius and the like - along its own axes. Scaling the Blockout, a folder or a parent piece scales the pieces below it the same way: their places move about the pivot and their numbers grow. A turned piece under a scale in one direction grows along each of its own axes by how much that axis grew, so it is never sheared. A room keeps its wall thickness and a Blend radius its size in metres. Numbers stop at 10000 m. The object's own Scale field stays as it was - 1 1 1 if it was never scaled. A mesh piece, a mesh object or a baked Blockout that holds pieces is the exception: its Scale is its geometry's, so it grows and the pieces below it follow.
- A Scale a scene already holds is not touched by scaling: a Blockout or folder with an uneven Scale keeps shearing its turned pieces until you use Apply Scale to Pieces, while a piece's old Scale is folded into its numbers at the first time the piece is scaled (or by Apply Scale to Size). Apply Scale to Pieces on a Blockout also grows a room's wall, floor and ceiling and the Texture Scale by the Blockout's own scale, so the world looks as it did. A scene saved before may hold an uneven Scale on a Blockout, a folder or a piece. The Blockout's status then says "scaled unevenly: turned pieces are sheared" with Apply Scale to Pieces (`blockout applyscale`); a piece with a Scale has Apply Scale to Size in its Inspector (`blockout applyscale size`). A Scale typed into the Inspector or set by the console's `scale` stays literal, and an uneven scale on an object above the Blockout is not the Blockout's to change: the status names it.
# Try it
! cmd:blockout applyscale | Moves the scale of every Blockout (or of the selected ones) and of the folders and parent pieces in them into the pieces; nothing selected takes every Blockout, a selection with no Blockout and no piece does nothing and says so
? You scale a Blockout 2 times along X and look at its Scale field. What does it say, and what happened to the box turned 30 degrees inside? | 1 1 1 - the Scale tool and S write the pieces' numbers instead: the box moved about the pivot and grew along each of its own axes by how much that axis grew, so it is wider but not sheared. Only a Scale the scene already held stays until Apply Scale to Pieces.
# The Room tool
- First drag: a rectangle on the ground or on any face (the Round Room shape drags a circle from its centre). Then move the mouse for the height, or type it, and click. The room's floor top is on the surface, turned to it. The tool stays on for the next room.
- The Shape dropdown chooses what is drawn: Room, Round Room (a circle from its centre) or Outline Room; Box, Cylinder or Outline as a plain solid; Wedge, Stairs or Arch. A solid pulled out adds and pushed into a face subtracts; hold Shift while you pull to get the other one - the label beside the mouse says which it will be. A room has the wall thickness field and no operation. Adjust Last Operation (F9) changes the width, depth, height, thicknesses and operation of the piece just made, from where it started.
? You drag a box's +X handle 1 m outward while holding Shift. How does the box change? | Both opposite faces move: the box grows 2 m in X about its centre and its position stays, where an ordinary drag grows it 1 m and shifts the position by half a metre so the other face stays.
? Why does dragging a handle on a piece scaled 2 times in X change its size by half the distance the face travels? | A handle moves the face under the mouse in the world; the size is in the piece's own units, which are twice as long here, so the size changes by the distance divided by the scale.
? Two boxes stand side by side with a 2 cm gap. You drag the facing handle toward the other box. What happens near the other face? | Within a few pixels it snaps onto the other face's plane, so the two faces are flush and the result has no face between them. Holding Ctrl turns that off.
)", "room-drag"},
    {"Ramps, stairs, arches and odd-shaped rooms", "Wedge, stairs, arch, an outline pulled up, any mesh as a piece, and the Draw Piece tool's Outline shapes", R"(
A piece is not only a box, a cylinder or a sphere. A wedge is a ramp, stairs are a flight of steps, an arch is a ring cut into blocks, an outline is any closed figure in the floor plan pulled up into a wall of matter - an L-shaped room, a corridor with a bend - and any closed mesh of the scene can be a piece too. Each is an Add, a Subtract or an Intersect piece; a wedge and an outline can also be a room, with walls of an even thickness all the way round.
# Try it
! cmd:blockout new | A Blockout with its one 2 m box
! cmd:blockout add wedge 2 1 4 | A ramp 2 m wide, 1 m tall at its -Z end and 4 m long, sloping down towards +Z
! cmd:blockout add stairs 2 2 4 8 | A flight of 8 steps climbing 2 m over 4 m towards +Z (Fill Under in the Inspector turns it into a flight with a slab under the treads)
! cmd:blockout add arch 1.5 1 180 0.5 | An arch standing in the XY plane: outer radius 1.5 m, inner 1 m, a half circle, 0.5 m deep
! cmd:blockout turn | The selected wedge, stairs or arch a quarter turn round the surface's normal (the Inspector's Turn 90 button, and F9's Turn row for one just drawn); a wedge's or stairs' footprint stays, its two sizes swapping
! cmd:blockout add room outline 3 | A room whose air is an outline pulled up 3 m: select it and run blockout outline 0 0 6 0 6 2 2 2 2 6 0 6 for an L
! cmd:blockout outline 0 0 6 0 6 2 2 2 2 6 0 6 | The corners of the selected outline as x z pairs: an L-shaped room whose wall is as thick at the corner turned inward as at every other
! cmd:blockout roomopt polyline on | The Outline Room shape (the same as `blockout roomopt polyline on`): click the corners on the ground or a face, close on the first corner or Enter, then pull the height
# Handles and the Polyline
- An outline shows a handle on each corner and a + between two: drag a corner in the surface's plane (the grid, or another piece's corner when near, Ctrl turns snapping off), click a + to add a corner there. One drag is one Undo step and Esc puts the outline back.
- The Draw Piece tool with Wedge, Stairs or Arch shows the piece itself while you draw, and R turns it a quarter (see "Drawing pieces on faces").
- The Draw Piece tool with an Outline shape: click the first corner, then the others; click the first corner again or press Enter to close, Backspace takes the last corner back, Esc leaves nothing. Then move the mouse for the height, or type it, and click.
# Any mesh as a piece
- `blockout add mesh Torus` makes a piece from the object named Torus (or the selected one when no name is given): its evaluated mesh, placed by the piece's own transform. The object is no longer drawn, collided with, baked or exported while a piece uses it, and is again when the piece is deleted or switched off; editing the mesh rebuilds the Blockout.
- A closed mesh is exact on the exact path, and one made of several closed shells pushed into each other (two cubes joined as one object) is united first; an open one is skipped there and named in the Inspector, and the field path still gives a closed result. A Blockout cannot use itself or one of its own pieces.
? Two parts of an outline's cut lie in one plane, for instance the top of an L. How many faces does the top have in the result? | One: faces of a piece's parts that lie in one plane are one face, so the top of an L is one region, not one for each convex part.
? Why are stairs, an arch and a concave outline refused as Intersect pieces? | Intersect keeps what is inside every Intersect piece, which needs one convex shape; these are several convex solids, so the status names the piece and says why.
? A mesh piece's object is selected in the Hierarchy but not drawn. Where is it? | It is the Blockout's piece: the mesh is part of the Blockout's result while the piece is on, and shows as the piece's wire when it is selected; deleting or disabling the piece draws it again.
)", "stairs"},
    {"Drawing pieces on faces", "A Subtract box, a ramp, stairs or an arch drawn straight onto a face of a Blockout", R"(
The Draw Piece (Room) tool (Shift+R, or Modeling Tools > Create > Blockout) draws a footprint on the ground or on any face and pulls it into a piece. Drawn on a face of a Blockout, the piece becomes a piece of that Blockout - whatever is selected - so a pocket, a window recess or a buttress is made where you look at it, as with SketchUp's rectangle and Push/Pull.
# Piece and Operation
- Shape: Room, Round Room, Outline Room, Box, Cylinder, Outline, Wedge, Stairs or Arch (one dropdown in Modeling Tools). A wedge and stairs rise away from where the drag began, along the rectangle's longer side (a wedge is tallest at the far end); an arch spans the longer side with its feet on the edge where the drag began, bulging toward where you dragged; it lies in the surface and is pushed in or pulled out.
- You see the piece before you make it: while you drag the footprint it is drawn faintly with a provisional height, and while you pull the height it is drawn at its true height in the colour of what it will do (Add orange, Subtract yellow, Intersect violet), with an arrow on the footprint for the way it rises. Press R during either to turn it a quarter round the surface's normal (four ways); the next piece of that shape starts the way you left it. Afterwards F9's Turn row and the Inspector's Turn 90 button (console: `blockout turn`) do the same - a wedge or stairs stays in its rectangle, its two sizes swapping as it turns; an arch turned spans the other way over the same centre, its box turning with it.
- Operation is automatic: pushed into the face the solid cuts (Subtract), pulled out it adds; in a Blockout with nothing in it yet it adds either way. Hold Shift while you pull the height and you get the other one (Add becomes Subtract and the reverse). Afterwards F9 changes it - Add, Subtract or Intersect, as words. The console can fix one for good (`blockout roomopt operation intersect`): the panel then shows "Operation: Intersect (fixed) - click to clear". A room has no operation.
- A wedge or stairs pushed into a face is turned over: you get a ramp or a stairwell going down into the face, open at it.
- While you move the mouse for the height the label beside it says what the piece will do - Add, Subtract or Intersect - and what Shift would make instead. Type a number for an exact depth; a negative one goes into the face.
# Try it
! cmd:blockout draw box add at 0 0 0 normal 0 1 0 size 2 2 2 | 1. A 2 m box drawn on the ground from the origin (x, y and z from 0 to 2), in the selected Blockout or a new one
! cmd:blockout draw box auto at 0.5 2 0.5 normal 0 1 0 size 1 1 -0.5 | 2. A 1 m square drawn on the box's top and pushed in half a metre: Auto makes it a Subtract piece - a pocket - of that Blockout
! cmd:blockout draw cylinder auto at 1.75 2 1.75 normal 0 1 0 size 0.2 0 1 | 3. A circle of radius 0.2 m drawn on the top's corner and pulled up 1 m: Auto adds a column
! cmd:blockout draw arch subtract at 0.5 0.2 2 normal 0 0 1 size 1 -1 -2 | 4. An arch 1 m wide drawn on the +Z side, its feet 0.2 m up, dragged upward and pushed 2 m through: an arched opening
! cmd:blockout draw stairs add at 2 0 0 normal 0 1 0 size 1 2 1 | 5. Stairs on the ground against the box's +X side, climbing 1 m along Z
! cmd:tool room | 6. The tool itself: drag a rectangle on a face of the box, then move the mouse into the face and click
# From the console
- `blockout draw room|box|cylinder|wedge|stairs|arch add|subtract|intersect|auto at <x y z> normal <x y z> size <du dz height>` makes what the tool's two drags make on that surface point: du and dz are the rectangle's sides from the point (a cylinder: du is its radius), the height is along the normal and negative into the face.
- `blockout roomopt piece room|solid|wedge|stairs|arch`, `circle` / `polyline on|off` and `operation auto|add|subtract|intersect` set the Shape dropdown and the fixed operation.
? Nothing of the wall's Blockout is selected - another Blockout's piece is. You draw a rectangle on the wall and push it in. Which Blockout gets the piece? | The wall's: a piece drawn on a face of a Blockout belongs to that Blockout. Only a footprint drawn on the ground or on a mesh that is no Blockout goes to the selected Blockout, or to a new one.
? With Operation on Auto you draw a rectangle on a wall and pull it out by mistake. What do you get, and how do you make it a pocket? | An Add box standing on the wall. Undo and push in instead, or press F9 and set Operation to Subtract - or hold Shift while you pull, which makes the other operation from the start.
? You drag a rectangle 4 m by 2 m for Stairs and they climb the wrong way. What are the two ways to fix it? | While drawing, press R: each press turns the direction a quarter round the surface's normal, and the next stairs start that way. Afterwards, F9's Turn row or the Inspector's Turn 90 button turns the stairs in their footprint (a 4 by 2 flight becomes 2 by 4 in the same box).
? Why does a cutting arch come out filled while an arch that adds is a ring? | A Subtract arch is meant as an arched opening, so its inner radius is 0 and everything under the curve is cut; an arch that adds is the ring of blocks itself. The Inspector's Inner Radius changes either afterwards.
? You chose Wedge in the Shape dropdown and then Cylinder. What does the tool draw now? | A cylinder: a shape names its footprint - a wedge, stairs and an arch are drawn over a rectangle, a cylinder from a circle - so the last choice is the one drawn.
)", "piece-draw"},
    {"Rounding joins: the Blend radius", "A piece's Blend Radius melts it into what it touches: a rounded fillet or a rounded rim", R"(
Joins in a Blockout are crisp by default. Give a piece a Blend Radius and it melts into what it touches, like a metaball made of primitives: everything the blend does not reach stays exactly what it was - flat walls, square corners, the same vertices - and only the join is rounded.
# What the radius does
- An Add piece gets a rounded fillet all along the join with what it stands on or meets; a Subtract piece gets a rounded rim round its cut. The radius is in metres in the Blockout's space (set it in the Inspector, with the handle on the piece, or from the console).
- Two blended pieces that meet blend with the larger of their radii. Intersect pieces, rooms and mesh pieces are not blended.
- Blend Detail on the Blockout (Low, Medium, High) is how finely the rounded part is meshed: a third, a sixth or a twelfth of the radius. Finer is rounder and costs more; only the blend's own region is meshed finer, not the whole building.
- The blend's grid is never finer than a thirty-second of the Blockout's Field Cell. A radius below that is built unblended, and the Blockout's status says so ("Blend radius below a thirty-second of Field Cell: built unblended"): raise the radius or lower Field Cell.
# Try it
! cmd:blockout draw box add at 0 0 0 normal 0 1 0 size 3 3 1 | 1. A slab-like box from the origin (x and z from 0 to 3, 1 m high), in the selected Blockout or a new one
! cmd:blockout draw cylinder add at 1.5 1 1.5 normal 0 1 0 size 0.4 0 2 | 2. A column of radius 0.4 m standing on the slab's top, 2 m high: a crisp join
! cmd:blockout set blend 0.2 | 3. A Blend Radius of 0.2 m on the selected column: the join with the slab is a rounded fillet
! cmd:blockout set detail low | 4. Blend Detail Low: the fillet is meshed in thirds of the radius, coarser and quicker (High, twelfths, is rounder and costs several times more)
! cmd:blockout draw cylinder subtract at 0.6 1 0.6 normal 0 1 0 size 0.3 0 -1 | 5. A hole of radius 0.3 m cut down through the slab
! cmd:blockout set blend 0.1 | 6. A Blend Radius of 0.1 m on the hole: its rim is rounded
# From the console
- `blockout set blend <metres>` sets the Blend Radius of the selected pieces that take one (boxes, cylinders and spheres that add or subtract); `blockout set detail low|medium|high` sets the Blockout's Blend Detail; `blockout handle blend <metres>` moves the piece's blend handle that far.
? You give a piece a Blend Radius and look at a flat wall of the building far from it. What has changed there? | Nothing: the blend is meshed in a box of its own round the blended piece and stitched to the rest, so a face away from the box has the same corners as before. (A flat face that runs through the box is cut along it into two faces of one plane.)
? Field Cell is 0.1 m, you set a Blend Radius of 2 mm and the join stays sharp. Why? | The blend's grid is never finer than a thirty-second of Field Cell - 3 mm here - and a radius below that is no blend: the piece is built unblended and the status says so. Raise the radius or lower Field Cell; the Blend Detail does not change this.
? Why does a room's wall not round into its floor with a Blend Radius? | Rooms and Intersect pieces are not blended: the Blend Radius belongs to the Add and Subtract box, cylinder and sphere pieces, so a room has no such field.
)", "blend-radius"},
    {"Materials, baking and export of a Blockout", "A material for each class of face, textures at one real-world size, Bake to Mesh and Unbake, lightmaps and export", R"(
A Blockout's faces take their materials by what they are - a floor, a wall, a ceiling, the outside of a shell, a cut - and its textures run at one real-world size over every piece, so they do not slide when a piece moves. When the shape is right, Bake to Mesh turns the Blockout into an ordinary mesh you can edit, and Unbake brings the pieces back.
# A material for each class of face
- The Blockout has a Floor, Walls, Ceiling, Outside, Cut and Solid Material (a .mat from the project; empty is the default material). A room's inside gives Floor, Walls and Ceiling; the outer face of its shell is Outside; the faces a Subtract piece cut (a door's or window's reveal, a pocket's sides) are Cut; a plain Add piece that is no room gives Solid.
- A piece has the same fields as overrides for the classes it makes (empty: the Blockout's), so one room can have another floor. A face made of several pieces' faces in one plane takes the material of the first of them.
- The mesh's material slots are made again with every build: the Blockout's six first, then the pieces' overrides in the pieces' order - each material once, the ones no face uses left out - and the renderer's Materials follow in the same step. Once a Blockout has class materials its renderer's material list is written at every build: a material set by hand on the renderer is replaced (an older scene's hand-set material stays until a class material is set).
# Textures at a real-world scale
- Texture Scale on the Blockout is the metres one texture tile covers: every face is projected on its own plane (a turned wall and a ramp's slope too), so a texture has one size on every wall and its pattern runs on across pieces that meet in a plane. The directions U and V grow in are the Cube primitive's on each face, so a texture reads the same way on a Blockout wall as on a cube beside it.
- A face that kept its corners when another piece moved keeps its coordinates to the last bit. A piece's Texture Offset (in tiles) and Texture Rotation (degrees) shift and turn the texture on its own faces only.
- A turned wall's pattern agrees with a neighbour in the same plane only to rounding; on planes square to the axes it agrees exactly.
- Flat faces are flat and blended joins and round shapes shade smooth: the mesh's Auto Smooth angle is 40 degrees. A mesh piece's faces are shaded flat.
# Bake to Mesh and Unbake
- Bake to Mesh (the Blockout's Inspector, Mesh > Bake Blockout to Mesh, `blockout bake`) keeps the mesh, its materials and its UVs, takes the Blockout component off, and moves the pieces - their own transforms untouched - under one disabled child named "Blockout Pieces". The object is then an ordinary mesh: Edit Mode, sculpting and modifiers work. A small BlockoutBaked component remembers the settings. The UVs it keeps tile one texture over every face: to Paint it or to bake maps with unique texels, unwrap it first.
- Unbake (the baked object's Inspector, Mesh > Unbake Blockout, `blockout unbake`) brings the component back with its settings, takes the pieces out from under the disabled child and builds the mesh from them again. If the baked mesh was edited since, Unbake asks first because the edits are lost; `blockout unbake force` skips the question. Each is one Undo step.
# Lightmaps and export
- Generate Lighting bakes a live Blockout as it stands - no Bake to Mesh needed (a new Blockout has Contribute GI on). Its lightmap UVs are the bake's own, made for the lightmap; the tiling texture UVs are not used for it. Moving a piece, or changing a material or the Texture Scale, puts its lightmap out of date: bake again. A saved scene keeps the lightmap.
- Bake Textures, Mesh Maps and Paint are refused on a live Blockout, which is rebuilt from its pieces and would lose what they write: Bake to Mesh first, then use them on the mesh.
- Export (OBJ, FBX and GLB) writes a Blockout as one mesh with its material slots and UVs. The pieces and the disabled "Blockout Pieces" child are not written. (The Unity package export only repacks an imported package's folder: it does not write a Blockout.)
# Try it
! cmd:blockout draw room auto at 0 0 0 normal 0 1 0 size 4 4 2.6 | 1. A room 4 m by 4 m and 2.6 m high, in a new Blockout
! cmd:newmat Brick | 2. A material asset named Brick in Assets/Materials
! cmd:blockout set material walls Brick | 3. The room is selected, so this is its own Walls Material: its inside walls take Brick (its floor and ceiling stay the default material); with the Blockout selected it would be the Blockout's, for every room
! cmd:blockout set texscale 0.5 | 4. Texture Scale 0.5: a texture tile covers half a metre on every face
! cmd:blockout bake | 5. Bake to Mesh: an ordinary mesh with the same materials and UVs, the pieces under the disabled "Blockout Pieces"
! cmd:blockout unbake | 6. Unbake: the Blockout is back, built from its pieces
# From the console
- `blockout set material floor|walls|ceiling|outside|cut|solid <material or none>` sets the Blockout's material for a class - or, with pieces selected, their own; `blockout set texscale <metres>`; `blockout bake`; `blockout unbake [force]`.
? You move a room 3 m along X in a Blockout with a textured wall in another room. What happens to the other room's texture? | Nothing: a face that kept its corners keeps its texture coordinates bit for bit, because they depend only on the face's own positions, the Texture Scale and its piece's offset.
? You Bake to Mesh, edit the faces in Edit Mode and then run blockout unbake. What happens? | It asks first: the mesh was edited since the bake and Unbake builds it again from the pieces, so the edits are lost. Cancel keeps the baked mesh; blockout unbake force skips the question.
? Two rooms stand side by side and one door's piece has its own Cut Material. Which faces change? | Only the faces that door cut: a piece's override changes its own faces, and the Blockout's Cut Material still covers every other cut.
)", "blockout-materials"},
    {"Snapping and joining Blockouts", "Lay one Blockout's wall flush against another's, and join the ones that touch into a single mesh", R"(
Two Blockouts are two objects with two meshes, so their walls are not merged where they meet. Moving one against the other snaps its faces and corners to the other's, and when they touch the Inspector offers Join Blockouts: the pieces of both live under one Blockout, each in the place it stood in the world, and the walls they share become one wall.
# Try it
! cmd:blockout draw room auto at 0 0 0 normal 0 1 0 size 4 4 2.6 | 1. A room 4 m by 4 m and 2.6 m high, in a new Blockout (its shell reaches 0.2 m past the air)
! cmd:blockout new; position 3.2 1.3 0 | 2. A second Blockout with a 2 m box: position puts the selected box at that place in the world - against the room's outer wall at x = 2.2. The Inspector of either Blockout now says "touches" and offers Join Blockouts
! cmd:blockout join | 3. Join Blockouts: the box's Blockout is the selected one, so the room's pieces move under it, each in the same place in the world, and the room's object is gone - one mesh, one Undo step
# Snapping between Blockouts
- Drag a Blockout with the Move gizmo's X, Y or Z arrow (or press G and lock an axis): a corner of its result lands in the plane of another Blockout's corner when it comes within a few pixels (a mark shows where, with the gizmo), as a piece snaps to the other pieces of its own Blockout. Ctrl turns it off (the grid's step takes over). A drag in a plane or in the view (no axis) takes no Blockout snap at all.
- A piece moved with the gizmo or with G and an axis key, and a face handle dragged, also snap to the other Blockouts' faces and corners, after the ones of their own Blockout.
# Join Blockouts
- The button is in the Blockout's Inspector (shown only when its result touches or overlaps another's - a wall, floor, ceiling or Add piece of one meeting one of the other; a Blockout standing in a room's air or made of cutters alone does not touch), in Mesh > Join Blockouts and in the console as `blockout join [name, name ...]` (names are separated by commas, because a name has spaces - Blockout (1) is one). With names, those Blockouts join the active one; with two or more selected, the others join the active one; with one selected, everything that touches it joins, and what touches that.
- A Blockout that was scaled has its scale taken into its pieces' numbers first (as Apply Scale to Pieces does); then the scale of the Blockout they join (and of what is above it) is taken into each piece's numbers, so the pieces keep their world boxes and a room's wall, floor and ceiling and a Blend radius keep their world size. Only when the Blockout they join is scaled unevenly is a piece that is turned against it sheared, as that Blockout's own turned pieces are - the status says so, as round 496's does.
- Settings that differ - Field Cell, Blend Detail, Texture Scale, the class materials - take the active Blockout's; a piece that had no material of its own gets its old Blockout's as its own. Where the two Blockouts' outer faces lie in one plane, though, the joined mesh has one face, which has one material - the active Blockout's - so those faces can change. (And where the old Blockout used the default material and the active one does not, the piece takes the active one's.)
- The Blockout that is joined in is deleted with its modifiers and other components; the active Blockout's modifiers (a Mirror, an Array) now apply to the pieces that came in. The pieces that came in come after the active Blockout's own in the build: their Subtract pieces and rooms' air cut the active Blockout where they overlap it.
- A baked Blockout is refused: Unbake first.
? You press Join Blockouts and the second Blockout was turned 30 degrees. Do its pieces move? | No: each piece keeps its place in the world - its numbers and its turn are written for the new parent, so the pieces' boxes are where they were. What can change is what the build makes where the pieces overlap: the other Blockout's Subtract pieces and room air now come after the active one's pieces and cut it.
? Why does a Blockout dragged next to another stop at a wall without Ctrl, and slide past with it? | The snap puts a corner in the other's plane when it is within a few pixels; Ctrl turns that snap off for the drag (the grid's step takes over).
? Two Blockouts stand a metre apart. What does blockout join do? | With both selected it joins them anyway and says they do not touch; with only one selected it refuses, because no Blockout touches it.
)", "blockout-snap"},
    {"Modifiers on a Blockout", "Bevel a whole building, mirror half a plan, array a bay: a modifier stack that follows the pieces", R"(
A Blockout takes modifiers like any mesh object, and they stay live: the pieces build the mesh, the modifiers run over what the pieces built, and when a piece moves both happen again - on background workers, so a drag does not wait for them. You still edit only the pieces; the modifiers are what is drawn, lit, collided with and exported.
# Try it
! cmd:blockout draw room auto at 0 0 0 normal 0 1 0 size 4 4 2.6 | 1. A room 4 m by 4 m and 2.6 m high, in a new Blockout
! cmd:select Blockout; component BevelModifier; set BevelModifier.Width 0.05 | 2. Bevel the whole building: every sharp edge of the result gets a 5 cm chamfer (Inspector > Modifiers > Add Modifier > Bevel)
! cmd:blockout add box 1 1 1 | 3. Another piece: the bevel runs again over the new result on its own
! cmd:select Blockout; component MirrorModifier | 4. Mirror half a plan: the result is doubled across the Blockout's local X plane - build one wing, see both
! cmd:select Blockout; component ArrayModifier; set ArrayModifier.Count 3 | 5. Array a bay: three copies of the mirrored, bevelled result in a row
! cmd:blockout bake | 6. Bake to Mesh: an ordinary mesh with the same three modifiers still on it - now Apply works
# What follows the pieces
- The stack's input is the mesh the pieces make. Every time a build lands - a piece moved, resized, switched off - the stack runs again on a worker and the result is shown when it is ready; until then the last result stays up, so a drag shows the modified mesh a step behind the piece's wire and never the bare mesh in between.
- Every modifier that takes a mesh works: Bevel, Mirror, Array, Solidify, Subdivision Surface, Displace, Decimate, Triangulate, Weld and the rest of the Add Modifier menu. A modifier that reads another object (a Boolean, a Curve) runs on the main thread, as it does on any object.
- The Scene and Game views, Generate Lighting, colliders, Play and the OBJ / FBX / GLB exports all use the modified mesh. Saving keeps the stack; the file holds the pieces and the modifiers, not their result.
- Material slots and UVs go through the stack as any mesh's do: a mirrored wall keeps its Walls Material and its texture.
# Apply, Bake to Mesh and picking
- Apply and Apply All are refused on a Blockout - its mesh is made again from the pieces, so what Apply wrote would be gone at the next rebuild. The refusal offers Bake to Mesh; the baked object keeps the stack, live over the baked mesh, and Apply works there. Unbake keeps the stack too.
- The handles, the outlines and the Draw Piece tool keep working on the pieces whatever the stack does. A click on a face selects the piece that made it while the modifiers only move points (Displace, Smooth, Cast) - the drawn, moved face is the one that counts; with a modifier that changes the faces (Bevel, Mirror, Array, Subdivision) a click selects the Blockout and the status says why - pick the piece in the Hierarchy or by its outline.
- To change one piece before it joins the Blockout, select it and use its own Modifiers section. See "Modifiers on a piece".
? A Blockout has a Mirror modifier and you drag a door along a wall. What do the two halves show during the drag? | Both follow the door together, one step behind its wire: each build of the pieces lands, the Mirror runs over it on a worker, and the mirrored result replaces the last one - the unmirrored mesh is never shown in between.
? You press Apply on the Bevel of a live Blockout. What happens, and how do you make the bevel permanent? | It is refused: the mesh is rebuilt from the pieces, so an applied bevel would vanish at the next rebuild. The message offers Bake to Mesh - the baked object is an ordinary mesh with the Bevel still on it, and Apply works there.
? With a Subdivision Surface on a Blockout you click a wall in the Scene view. What is selected? | The Blockout, and the status says the modifiers change the faces: the drawn faces are no longer the pieces' own, so no piece can be named from them. Select the piece in the Hierarchy or click its outline; its handles still work.
)", "blockout-modifiers"},
    {"Modifiers on a piece", "Bevel just the arches, an Array of ten columns from one, a Mirror on one wing: a stack on a single Blockout piece", R"(
A Blockout piece can carry modifiers of its own. They run on that piece's shape - before it is added to or cut from the rest - so one column can be bevelled, repeated or mirrored while every other piece stays exact. Select the piece and use its Inspector's Modifiers section, as on any object.

# Try it
! cmd:blockout new | 1. A Blockout with its 2 m box selected
! cmd:component BevelModifier; set BevelModifier.Width 0.2 | 2. Bevel just this piece: every edge of the box gets a 20 cm chamfer, in the Blockout's mesh
! cmd:component ArrayModifier; set ArrayModifier.Count 4 | 3. Then an Array of 4: four bevelled boxes in a row along the piece's own X, joined where their flat ends touch (the chamfers between them stay as grooves)
! cmd:blockout info | 4. The status names the piece, says it is built as a mesh, and how full the cache of evaluated stacks is

# How it works
- The stack runs on the piece's own shape, in its own axes: a Mirror mirrors across the piece's planes, an Array steps along its X, Y and Z. Turn the piece and the whole row turns with it.
- The build worker reuses a result while the piece's numbers, modifier settings and referenced inputs stay the same. Moving a piece relative to its Curve can change the bend.
- Order: each piece's stack first, then the pieces are combined, then the Blockout's own modifiers (if it has any) run over the combined result.
- A piece with a stack is built as a mesh: slower and less exact than its numbers, and its Blend radius is not used - nor that of the pieces it touches (a mesh piece turns off the rounding of its cluster; the status says so). Flat faces it makes still merge with its neighbours' in one plane, and its curved faces shade smooth.
- If a stack leaves no closed solid, the status names the failing piece. A failed rebuild keeps the last valid mesh.

# What a piece takes
- Every modifier that changes a mesh by itself: Bevel, Array, Mirror, Solidify, Subdivision Surface, Displace, Decimate, Triangulate, Weld, Wireframe, Screw, Cast, Simple Deform, Smooth.
- Create a path with GameObject > Curve. Select the piece, choose Add Modifier > Deform > Curve, set Object to that path and choose Deform Axis. The piece's origin follows the start of the path. Add subdivisions above Curve for a smoother bend.
- For a row of solids, put Array above Curve and choose the same path for Fit Curve and Curve. Opening repeats use Fixed Count or Fit Length. They repeat the bent cutter, and Mirror assumes a symmetric opening. Separate frames and door leaves keep their own transforms.
- Boolean, Lattice, Mesh Deform, Armature, Normal Transfer and Smooth Normals remain unavailable. Use a Subtract piece for a cut.
- Rooms, Intersect pieces and architectural presets have their own stacks. For openings, see "Modifiers on a door or window".
- Apply is refused on a piece: Bake the Blockout to Mesh to keep the result as a mesh. Bake and Unbake keep every piece's modifiers.

? You put an Array of 10 on one column and then drag that column across the room. Does the Array run again on every frame? | No: the stack's result is kept by the piece's numbers and modifiers, not by its place - moving or turning the piece takes the kept mesh, and only changing a number or a modifier runs the stack again.
? The Blockout has a Mirror of its own and one column carries a Bevel. Which runs first? | The column's Bevel, on the column's shape; then the pieces are combined; then the Blockout's Mirror mirrors the whole result - bevelled column included.
? What makes a row turn along the path? | Array's Fit Curve sets the count. Curve below it bends the copies.
? Why is the Boolean modifier off for a piece? | The Blockout already combines the solids. Use a Subtract piece for a live cut.
)", "piece-modifiers"},
    {"Modifiers on a door or window", "An Array of windows along a wall from one, a Mirror across a facade, a bevelled hole", R"(
A door or window piece takes modifiers too, in two ways. An Array or a Mirror repeats the whole opening - each copy a hole with its frame, glass and a door's leaf - while every other modifier reshapes the hole itself. Width, Head and Sill stay one opening's size.

# Try it
! cmd:blockout draw room auto at 0 0 0 normal 0 1 0 size 4 8 2.6 | 1. A room 4 m by 8 m, in a new Blockout: its first wall is the 8 m one
! cmd:blockout add window 1 1.8 0.9 | 2. A window in the middle of that wall: 1 m wide, sill 0.9 m, head 1.8 m
! cmd:component ArrayModifier; set ArrayModifier.Count 3; set ArrayModifier.RelativeOffset 1.5 0 0 | 3. An Array of 3: three windows along the wall, each one and a half widths from the last - one piece in the Hierarchy, three holes in the wall
! cmd:blockout info | 4. The status says the window is repeated: 3 copies

# How it works
- Array and Mirror repeat the opening in its own axes: an Array steps along its X (along the wall) in multiples of its size, a Mirror mirrors across its middle. Moving the window moves every copy.
- Bevel, Subdivision and the other reshaping modifiers run on the hole - round its edges, soften it - before it is cut; the frame, the glass and a door's leaf take modifiers of their own.
- Whatever their order in the stack, the reshaping ones run first and the repeats last, and the Modifiers section says so when they are listed the other way.
- Width, Head and Sill are one opening's size, before its modifiers: the handles and F9 change the first one, and the copies follow.
- More than 256 copies, a number that is not finite, an Array that fits a curve: the opening is built once and the status says why.

? A window has an Array of 4. You make it wider with its Width handle. What happens to the other three? | They become wider too: every copy is the same window, placed by the Array; and since the Array's step is in multiples of the window's size, they also move apart.
? You put a Bevel on a window that has an Array. Is one hole bevelled, or all of them? | All of them: the Bevel reshapes the hole, and the Array then repeats the whole window - bevelled hole and all.
? A window has a Mirror X and nothing else. How many holes does it cut? | One: the Mirror mirrors across the window's own middle, so the copy lands on the window and is cut once. After an Array, the Mirror adds the copies' images on the other side.
)", "opening-modifiers"},
    {"Building rooms with Blockout", "From an empty scene to a lit interior: two rooms, a door, a window, a rounded column, materials and Bake to Mesh", R"(
This lesson is the whole path in one sitting, with the other Blockout lessons as its chapters: you make a Blockout, make two materials, drag out two rooms side by side and give each its floor and walls, cut a door between them and a window in an outer wall, stand a column in one room with a rounded foot and bake the result to an ordinary mesh. At every step the mesh is built again from the pieces, so you can go back and change any number. It starts best from File > New Scene: each Try-it works on what the one before it left selected (a piece you draw is selected, and the commands that follow act on its Blockout), so a Blockout left over from another lesson would take the rooms in.

# The way
1. A Blockout and the first room: the room is the air you walk in, and its walls, floor and ceiling come with it ("Blockout: pieces that build one mesh", "Rooms: air, walls, doors and windows").
2. The second room, one wall thickness further on, so the two share the wall between them. With the mouse, the Draw Piece tool (Shift+R) drags a rectangle on the ground and a click sets the height ("Dragging rooms out"; stairs, arches and outline rooms are in "Ramps, stairs, arches and odd-shaped rooms", and pieces drawn on the faces of what stands in "Drawing pieces on faces").
3. A door in the wall between the rooms, a window in an outer wall: cuts with a sill and a head height.
4. A style for each: the door a Single door with a leaf you swing open ("Doors with a style"), the window a Double one with a frame and a mullion ("Windows with a style").
5. A column with a Blend radius, so it melts into the floor ("Rounding joins: the Blend radius"), and a Column of the architectural kind with a plinth and a capital ("Architectural pieces": roofs, railings, stairs, arcades and the rest are made the same way).
6. Materials for the floor and the walls ("Materials, baking and export of a Blockout"), set on the room that is selected - or, with a Blockout selected, for every room - and Bake to Mesh when the shape is right (Generate Lighting and the export work on the Blockout as it stands).
# Try it
! cmd:newmat Plaster | 1. A material asset named Plaster in Assets/Materials
! cmd:newmat Oak | 2. And one named Oak
! cmd:blockout draw room auto at 0 0 0 normal 0 1 0 size 4 4 2.6 | 3. The first room: 4 m by 4 m of air, 2.6 m high, in a new Blockout. The piece you draw is the selection
! cmd:blockout set material walls Plaster; blockout set material floor Oak | 4. With the room selected these are its own materials: plaster walls and an oak floor (no name is needed: the commands act on the selected piece)
! cmd:blockout draw room auto at 4.2 0 0 normal 0 1 0 size 4 4 2.6 | 5. A second room beside it, 4.2 m on: its wall and the first room's are the same wall
! cmd:blockout set material walls Plaster; blockout set material floor Oak | 6. The same two materials for the second room, now the selected piece
! cmd:blockout add door | 7. A door in the selected room's first wall - the wall it shares with the first room
! cmd:blockout set style single | 8. The door as a Single door: a frame in the wall and a leaf object hung on one jamb ("Doors with a style" has Double, Sliding, Arched and Revolving)
! cmd:blockout set open 0.5 | 9. The leaf swung half way, 45 degrees, into the room the door faces: only the leaf object turns, the wall is not built again
! cmd:blockout add window 1.2 2 0.9 | 10. A window 1.2 m wide, from a sill at 0.9 m up to 2 m, in the first room's first wall - the outside
! cmd:blockout set style double | 11. The window as a Double one: two lights with a mullion between them, in a frame ("Windows with a style" has Grid, Arched, Round and more)
! cmd:blockout draw cylinder add at 2 0 2 normal 0 1 0 size 0.3 0 2.6 | 12. A column of radius 0.3 m standing on the first room's floor, up to the ceiling (with the mouse: Cylinder in the Draw Piece tool's Shape dropdown)
! cmd:blockout set blend 0.1 | 13. A Blend Radius of 0.1 m on the column: its feet and head are rounded into the floor and the ceiling (with the mouse: Blend Radius in the Inspector)
! cmd:blockout add column 0.2 2.6 | 14. A Column of the architectural kind: a round shaft with a plinth and a capital, one piece with numbers of its own (the Inspector shows them; modifiers on a piece, such as a Bevel, are in "Modifiers on a piece")
! cmd:blockout bake | 15. Bake to Mesh on the selected piece's Blockout: one ordinary mesh with the materials and the UVs, the pieces under the disabled "Blockout Pieces" (blockout unbake brings the Blockout back; with the mouse: Bake to Mesh in the Inspector or Mesh > Bake Blockout to Mesh)
# From here
- Generate Lighting lights the baked mesh or the live Blockout alike; add a baked light inside a room first. Export (OBJ, FBX, GLB) writes it as one mesh.
- The command `benchscene blockout` builds a whole interior of 100 pieces - two storeys of rooms, doors and windows of every style, a staircase, arches, a row of the architectural pieces, one piece with a Bevel, columns, a blended column, materials and two lamps - and `benchscene blockout 400` one of 400, to see what a Blockout of real size feels like. It writes its four materials (Floor, Walls, Ceiling, Outside) as files in the project's Assets/Materials/BenchBlockout, and leaves one that is already there as it is.
? You drag the second room so its air overlaps half of the first room's. What becomes of the wall between them? | It is gone where the air is shared: both rooms are Merge by default, so each room's air clears the walls of the other, and the two are one connected space, with no wall in the overlap.
? You want the door to open on a corridor 1 m wide, not on the second room. Which piece do you change, and does the mesh need anything done by hand? | The door's own piece: its Width, Head and Sill (or the room it stands in). The mesh is derived from the pieces, so it is built again as soon as a number changes; nothing is edited on the mesh itself.
? Why is the column's Blend radius a number on the column and not on the room? | A Blend radius belongs to the Add and Subtract box, cylinder and sphere pieces: the column melts into what it touches. A room is not blended, so the corner where its wall meets its floor stays crisp.
? After Bake to Mesh you move a room's piece. Does the mesh follow? | No: the baked object is an ordinary mesh and no Blockout builds it any more; the pieces under the disabled "Blockout Pieces" child are kept so that Unbake can bring the Blockout back and build the mesh from them again.
)", "building"},
    {"Windows with a style", "Single, double, arched, fixed, grid and round windows: a frame, bars, a sill board and a pane, made from numbers", R"(
A window in a Blockout does not have to be a bare hole. Give it a Style and the window gets a frame, glazing bars, a sill board and a thin pane, all made from the window's own numbers. The window stays one piece - one set of handles, one undo step to change it - and its frame and its glass are two objects of their own under it, so each takes modifiers: Bevel the frame, turn the glass into muntins with a Wireframe. A style is a preset of numbers, not a mesh asset.

# The styles
- Opening Only is the plain cut, and the style of every window made before styles existed: its mesh does not change.
- Single: one light in a frame, with a pane and a sill board. Double: two lights side by side with a mullion between them. Fixed: a frame and one pane, no sill board.
- Arched: a round head. The hole is a box and a half cylinder; Arch Rise says how high the head rises above the line it springs from (0 is a half circle, half the Width), and the head ends at the window's Head.
- Grid: Panes Across x Panes Up lights, divided by glazing bars (1 to 12 each). Round: a porthole - a round hole in a ring frame. It is made as a circle (Head = Sill + Width); change Width or Head afterwards and it is an ellipse, as wide as the Width and as tall as Head minus Sill.
# The numbers
- Width, Head, Sill and Depth are the opening's, as they always were; the window's face handles in the Scene view move Width, Head and Sill and the frame follows. Frame Width (bars are half of it, a Double's mullion all of it), Frame Depth, Panes Across, Panes Up, Arch Rise, Glass, Sill Board and Sill Overhang are in the Inspector - only the rows the style reads - in Adjust Last Operation (F9) right after the window is made, and in the console.
- Changing the Style keeps every number the two styles share. The frame and the bars take at most seven tenths of the width and of the height, so a light is always left (a wider frame is held to it).
- The Modeling Tools window has a Window Style dropdown above Draw Piece: the next Window made from a button or a menu has the style last chosen.
- Draw Piece draws a window onto a wall: choose Window in its Shape list (under Openings) and drag a rectangle on a wall of a Blockout. The window stands in that wall, the size of the drag, upright, with its sill at the dragged rectangle's lower edge, in the Window Style shown; a drag that is not on a wall says why and what to do.
# Materials
- The Frame object (the frame, the bars and the sill board) takes the Solid material class, the Glass object the Glass class, and the hole's reveal in the wall is Cut. The Blockout has a Glass Material beside Floor, Walls and the rest, and the window has its own override of it, so a glass material goes on every pane at once or on one window only. A material you drop on the Frame or the Glass yourself is yours: the window does not take it back.
# The frame and the glass are objects
- Under the window you find two objects: Frame (the frame, the bars and the sill board) and Glass (the panes; none when Glass is off). Their pivot is the middle of the hole's bottom line, in the wall's plane. The Blockout's own mesh is only the wall with a clear hole in it, so a frame under a cell wide costs the grid nothing.
- A click on the frame or the glass in the Scene view selects the window - the thing you edit most (Width, Style); click the same spot again to select the frame or the glass itself. The Inspector of a part says "Made by Window ... - its shape follows the window's numbers; its modifiers are yours".
- The shape follows the window: change the Width, the Frame Width or the Style and the editor makes the frame and the glass again, and the object and the modifiers on it stay. Bake to Mesh leaves them as separate objects; Unbake puts them back under the window.
# Try it
! cmd:blockout draw room auto at 0 0 0 normal 0 1 0 size 4 4 2.6 | 1. A room 4 m by 4 m and 2.6 m high, in a new Blockout
! cmd:blockout add window grid 1.6 2 0.9 | 2. A Grid window in the selected room's first wall: 1.6 m wide, from a sill at 0.9 m up to 2 m - three lights across and three up
! cmd:blockout set panes 4 2 | 3. Four panes across and two up, on the selected window
! cmd:blockout set frame 0.08 0.12 | 4. A frame 8 cm wide and 12 cm deep
! cmd:blockout set style arched | 5. The same window as an Arched one: its Width, Head, Sill, Depth and frame stay, the head is round
! cmd:blockout part select frame | 6. The window's Frame: an object of its own under the window, with the frame, the bars and the sill board
! cmd:component BevelModifier | 7. A Bevel on the frame: its edges are rounded
! cmd:blockout part opening | 8. Back to the window, to pick its Glass
! cmd:blockout part select glass | 9. The window's Glass: the panes, an object of their own
! cmd:component WireframeModifier | 10. A Wireframe on the glass: each pane becomes a lattice of muntins
! cmd:blockout part opening | 11. Back to the window
! cmd:blockout handle width 0.2 both | 12. The window 20 cm wider: the frame and the glass are made again to fit, and the Bevel and the Wireframe stay on them
! cmd:newmat Tint | 13. A material asset named Tint in Assets/Materials
! cmd:blockout set material glass Tint | 14. The window's own Glass Material: only its pane takes it (the Blockout's Glass Material would put it on every window's panes)
! cmd:blockout set sillboard off | 15. No sill board under the window
! cmd:blockout set style round | 16. A porthole in the same wall
! cmd:blockout roomopt piece window | 17. Draw Piece's Shape set to Window (the same as choosing Window under Openings in its dropdown): drag a rectangle on a wall and the window stands there
# From the console
- `blockout add window [opening|single|double|arched|fixed|grid|round] [width head [sill]]` makes one; `blockout set style <name>`, `blockout set frame <width> [depth]`, `blockout set panes <across> <up>`, `blockout set glass on|off` and `blockout set sillboard on|off [overhang]` change the selected windows; `blockout set material glass <material or none>` is the Glass Material.
? You change a Grid window to Single. What happens to its Panes Across and Panes Up? | They stay in the piece, unused: Changing the Style keeps every number, and the Inspector only shows the rows the style reads, so Grid brings them back as they were.
? You set the Frame Width to 2 m on a window 1.2 m wide. What do you get? | A window whose frame and bars take at most seven tenths of its width and of its height: the frame is held to that so that a light is always left, and the mesh stays closed and valid.
? You give the Blockout a Glass Material and one window its own. Which panes take which? | The window's own: a piece's override wins over the Blockout's for the classes it makes, and every other window's panes take the Blockout's.
? You put a Bevel on a window's Frame and then make the window wider. What happens to the Bevel? | It stays: the Frame is an object of its own, and a change of the window's numbers only gives it a new mesh. The Bevel is on the object, so it runs on the new mesh.
? Why are the frame and the glass objects and not faces of the wall? | A wall's faces cannot take a modifier. As objects they take a stack like any mesh, they export as their own nodes, and the grid that meshes the wall has only a plain hole to show.
)", "windows"},
    {"Doors with a style", "Single, double, sliding, arched and revolving doors: a frame and a leaf that can be swung or slid, made from numbers", R"(
A door in a Blockout does not have to be a bare hole either. Give it a Style and the door gets a frame and a leaf - or, for a revolving door, only the blocked-out space - all made from the door's own numbers. The door stays one piece: one set of handles, one undo step to change it. It is a blockout, not a finished door: the leaf is one flat box, so that you can give it a material and texture it later. The frame and the leaf are not in the Blockout's mesh - each is an object of its own under the door (the leaf with its pivot at the hinge, so opening the door is turning that object, not building the wall again) - so each takes modifiers: Solidify or Bevel the leaf, Bevel the frame.
# The styles
- Opening Only is the plain cut, and the style of every door made before styles existed: its mesh does not change.
- Single: a frame (the two jambs and a head, no sill) and one leaf object hung on one jamb, Hinge Side Left or Right (Left: the hinge is on your left when you stand in the room the door opens into, facing the door). Double: a leaf object on each jamb (Leaf L and Leaf R), each half the clear width, so they meet in the middle when closed. A new Double is 1.8 m wide (two 0.9 m leaves); choosing a style on a door whose Width and Head are still the old style's gives it the new style's size.
- Sliding: a leaf object standing on the wall's face, as thick as you like, that slides along the wall; Slide Direction says which way (Left: toward your left, standing in the room the door opens into, facing the door).
- Arched: a Single with a round head (Arch Rise, as a window's). Its leaf is square: it stands up to the line the round head springs from and swings like a Single's, and the round head above it stays open.
- Revolving: only the space a revolving door takes. A round drum of Drum Radius is cut through the wall and a ring one wall-thickness thick stands round it, out of both faces of the wall. Two entries of the door's Width (at most eight tenths of the drum's width) are cut through the ring along the door's Z, so one walks in, through the drum and out. Nothing in the drum unless you turn Leaf on: then one object, the Wings - four vanes in a cross - turns about the drum's axis with Open Amount (1 is a quarter turn). Leaf is off for a Revolving door unless you turn it on.
# The numbers
- Width, Head, Sill and Depth are the opening's, as ever, and the face handles in the Scene view move Width and Head: the frame and the leaf follow. Frame Width, Frame Depth, Arch Rise, Leaf (on or off), Leaf Thickness, Open Amount, Hinge Side, Slide Direction and Drum Radius are in the Inspector - only the rows the style reads - in Adjust Last Operation (F9) right after the door is made, and in the console.
- Open Amount is 0 closed to 1 open: a swung leaf turns that fraction of 90 degrees about its hinge, into the room the door faces (the door's +Z side); a sliding leaf moves that fraction of its own width. Only the leaf object moves: nothing is built again, and nothing in front of the wall is cut - a column in the swing is simply passed through. Turning a leaf with the Rotate tool (or an animation, or a script) works as well, and the editor writes the angle back to the door's Open Amount, in the same undo step. A leaf is a moving object, so it is not in the lightmap bake: the wall's lightmap is baked with the doorway open and the leaf is lit by light probes. Select a leaf and choose Add Component > Physics Door for a fitted box and kinematic Rigidbody. Resizing the door preserves your physics settings and removals. Delete a leaf and the door's Leaf goes off.
- Changing the Style keeps every number the styles share. The Modeling Tools window has a Door Style dropdown beside the Window Style one, under the Blockout buttons: the next Door made from the button or the GameObject menu has the style last chosen. The console's `create` makes Opening Only.
- Draw Piece draws a door onto a wall: choose Door in its Shape list (under Openings) and drag a rectangle on a wall of a Blockout. The door stands in that wall, the size of the drag, upright, with its bottom on the floor the wall stands on, in the Door Style shown; a drag that is not on a wall says why and what to do.
# Materials
- The Frame object takes the Solid material class (a revolving door's ring is Solid faces of the wall); the leaf object takes the Leaf material class; the hole's reveal is Cut. A material you drop on a part yourself is yours: the door does not take it back. The Blockout has a Leaf Material beside Glass and the rest, and the door has its own override of it, so a leaf material goes on every door's leaf at once or on one door's only.
# How it is built
- The Blockout's mesh has only the clear hole through the wall, whatever Open Amount, Hinge Side, Leaf and the frame say, so it does not change when you swing a door. The frame (the two jambs and the head) and the leaf are made by the editor from the door's numbers: the frame with its pivot at the middle of the hole's bottom line, the leaf on the hinge. Change the Width, Leaf Thickness, Hinge Side or a material and the editor makes them again; the object and the modifiers on it stay, and a second leaf made by Single -> Double starts with a copy of the first leaf's modifiers. A click on the frame in the Scene view selects the door; click the same spot again to select the frame itself. Bake to Mesh leaves the parts as they are (separate objects), and Unbake puts them back under their door.
- Only a revolving door's ring is still built in the wall, so on the field path a ring thinner than a cell and a half is held at one cell and the status says "Door ...: its frame or ring is finer than Field Cell ..."; every other style is a plain hole there.
# Try it
! cmd:blockout draw room auto at 0 0 0 normal 0 1 0 size 4 4 2.6 | 1. A room 4 m by 4 m and 2.6 m high, in a new Blockout
! cmd:blockout add door single 1 2.1 | 2. A Single door in the selected room's first wall: a frame and one closed leaf
! cmd:blockout set open 0.5 | 3. The leaf object swung half way - 45 degrees - into the room the door faces: the wall is not built again
! cmd:blockout leaf select | 4. The door's leaf object is selected - an object of its own with a pivot at the hinge; its Inspector has the door's Open Amount
! tool:Rotate | 5. The Rotate tool: turn the leaf about its Y ring in the Scene view - Open Amount in the Inspector follows the angle
! cmd:blockout leaf door | 6. Back to the door
! cmd:blockout set hinge right | 7. Hung on the other jamb
! cmd:blockout set style double | 8. Two leaves, one on each jamb: its Width, Head, Depth and frame stay
! cmd:blockout set style sliding | 9. A leaf on the wall's face; Open Amount is how far along the wall it has slid
! cmd:blockout set slide right | 10. Slid the other way
! cmd:newmat LeafTint | 11. A material asset named LeafTint in Assets/Materials
! cmd:blockout set material leaf LeafTint | 12. The door's own Leaf Material: only its leaf object takes it (the Blockout's Leaf Material would put it on every door's leaf)
! cmd:blockout set style single | 13. A Single door again: its frame and leaf are objects under the door
! cmd:blockout leaf select | 14. The door's leaf object is selected again
! cmd:component SolidifyModifier | 15. A Solidify on the leaf: it is thicker, and it will stay thick when the door changes
! cmd:blockout part opening | 16. Back to the door
! cmd:blockout part select frame | 17. The door's Frame: an object of its own, with the two jambs and the head
! cmd:component BevelModifier | 18. A Bevel on the frame
! cmd:blockout part opening | 19. Back to the door
! cmd:blockout handle width 0.1 both | 20. The door 10 cm wider: the frame and the leaf are made again, and the Solidify and the Bevel stay
! cmd:blockout set style revolving | 21. The blocked-out space of a revolving door: a round drum through the wall and a ring round it (turn Leaf on for its wings)
! cmd:blockout roomopt piece door | 22. Draw Piece's Shape set to Door (the same as choosing Door under Openings in its dropdown): now a drag across a wall draws a door, and a click sets how high
! cmd:blockout draw door auto at 4.2 0 3 normal 1 0 0 size 1 2.1 0 | 23. A second door, drawn as Draw Piece draws one, on the outside of the room's east wall (the room's rectangle runs from 0 to 4 in x and z, so the wall face is at x 4.2): 1 m wide, 2.1 m high, standing on the room's floor, and it opens outwards, the way you faced the wall. It has the style the Door Style dropdown shows (Opening Only, a plain doorway, until you choose another; `blockout set style` as above styles it), and it is the selected piece
# From the console
- `blockout add door [opening|single|double|sliding|arched|revolving] [width head]` makes one; `blockout set style <name>`, `blockout set frame <width> [depth]`, `blockout set leaf on|off [thickness]`, `blockout set open <0 to 1>`, `blockout set hinge left|right`, `blockout set slide left|right` and `blockout set drum <radius>` change the selected doors (for a Revolving door `leaf on` is its wings); `blockout leaf select` selects the selected doors' leaf objects, `blockout leaf door` their doors; `blockout part select [frame|glass|leaf]` selects the selected doors' and windows' part objects and `blockout part opening` their openings; `blockout set material leaf <material or none>` is the Leaf Material. With the mouse, Draw Piece with Shape set to Door under Openings drags one out on a wall; the console does the same with `blockout roomopt piece door` and `blockout draw door auto at <x y z> normal <nx ny nz> size <width height 0>`, the point and the normal being those of the wall face under the mouse.
? You set Open Amount to 1 on a Single door whose Hinge Side is Right. Where is the leaf? | Standing out into the room the door faces, at the jamb on your right when you stand in that room facing the door, turned 90 degrees to the wall; the doorway is open. Hinge Left puts it at the other jamb.
? You change a Sliding door to Revolving. What happens to its Leaf Thickness and Open Amount? | They stay in the piece, unused: Changing the Style keeps every number, and the Inspector only shows the rows the style reads - a Revolving door shows them only when its Leaf (the wings) is on - so Single or Sliding brings them back as they were.
? A Revolving door's Drum Radius is wider than its wall is long. What do you get? | A drum cut through all of the wall with a ring round it: the numbers are held to what can be built and the mesh stays closed and valid, or the Blockout's status says what it left out.
? You Solidify a door's leaf and then change the door from Single to Double. What does the second leaf look like? | Like the first: the new leaf starts with a copy of the first leaf's modifiers. After that each leaf has its own stack, and each stays when the door's numbers change.
? Why is a door's leaf not part of the Blockout's mesh? | A leaf that moves is not blockout matter: in the mesh every angle would build the whole Blockout again, and the swing would cut what stands in front of the wall. As an object with its pivot at the hinge it turns with a number, the Rotate tool or an animation, and the wall stays as it is.
? You turn a door's leaf with the Rotate tool by 45 degrees. What does the door's Open Amount say? | 0.5: the editor writes the angle back to the door in the same undo step, so the Inspector shows the angle you swung it to; one Undo returns the leaf and the number together.
? You draw a door with Draw Piece on the outside face of a room's wall. Which way does it open, and what does the Door Style dropdown change? | Outwards, towards where you stood: a door faces the side of the wall it was drawn on, and its leaf swings that way. The dropdown is the style the next door is made with - Opening Only gives the plain doorway; any other gives the frame and the leaf object at once.
? You delete a door's leaf in the Hierarchy. What happens to the door? | Its Leaf goes off (the other leaf of a Double goes too), in the same undo step as the deletion; turn Leaf on to make the leaves again.
)", "doors"},
    {"Architectural pieces", "A column, pilaster, beam, railing, roof, stairs with a landing, spiral stairs and an arcade: each one piece made from numbers", R"(
Walls and floors are not all a building has. The Blockout has nine architectural pieces - a Column, a Pilaster, a Beam, a Railing, a Roof, Stairs L, Stairs U, Spiral Stairs and an Arcade - and each is ONE piece: one object in the Hierarchy, one set of handles, one undo step to change it. Its numbers make its solids, as a window's style makes a frame. They are blockout shapes, not finished architecture: no fluting, mouldings or dormers. Every one stands on its origin (the middle of its footprint, at its bottom), with +Y up.
# Where to make one
- The Modeling Tools window, Create > Blockout: the Architecture dropdown and its Add button. GameObject > Blockout has an entry for each. The console: `blockout add column|pilaster|beam|railing|roof|stairs l|stairs u|stairs spiral|arcade [numbers]`. Each goes under the selected Blockout (a new one when none is selected). Adjust Last Operation (F9) shows its numbers right after it is made; the Inspector shows only the rows of its Preset; `blockout set <word> <value>` changes the selected pieces' numbers (the words are in the console's usage).
- A Pilaster stands against a wall: the wall under the mouse in the Scene view, or the selected room's first wall, with its back on the wall and its front out into the room.
# What each builds
- Column: a round or square shaft with a plinth (Base Height, Base Width) and a capital (Capital Height, Capital Width). Taper is the shaft's top width as a share of its bottom: 0.8 narrows it by a fifth. Radius, Height and Segments are the shaft's.
- Pilaster: the square column cut in half, flat against the wall.
- Beam: a box with a Length, a Depth (how tall it stands) and a Width. Railing: posts at both ends and evenly between, never more than Post Spacing apart - 5 m at 1 m is 6 posts - joined by a top rail at Rail Height and, with Bottom Rail on, a low one. With an outline the posts and rails run along every side of it.
- Roof: Gable, Hip or Shed over a Length by a Span, by Pitch in degrees; Ridge Height is worked out from it and, edited, sets it. Overhang is how far the base reaches past the walls; Thickness 0 is a solid roof, above 0 a sheet of that thickness. Over an outline with square corners the roof is the union of one roof over each rectangle of it, so a roof over an L has a valley, not an exact one. Its top faces are the new Roof class of face, so a Roof Material can be given on the Blockout or the piece.
- Stairs L and U: two flights of Steps each, a landing between them at half the Total Height, the last tread at the Total Height; Turn 90 turns them. Spiral Stairs: Steps round a post, Turn degrees in all (at most 170 a step), up to Total Height. Arcade: Count arches on Count + 1 columns, each arch Span wide, with an Arch Rise (0: a half circle).
# Scale and the grid
- Scaling one grows its sizes, not its counts or angles: a railing scaled along its length has more posts at the same spacing. On the field path a part under one and a half Field Cells (a thin railing, a roof sheet) is held at one cell and the Blockout's status says which Field Cell shows it; the exact path shows it at any cell.
# Try it
! cmd:blockout draw room auto at 0 0 0 normal 0 1 0 size 6 5 2.6 | 1. A room 6 m by 5 m and 2.6 m high, in a new Blockout
! cmd:blockout add column 0.2 2.6 | 2. A round column 2.6 m high with a plinth and a capital
! cmd:blockout set taper 0.8 | 3. Its shaft narrows to four fifths of its width at the top
! cmd:blockout add pilaster 0.2 2.6 | 4. A pilaster against the selected room's first wall
! cmd:blockout add beam 4 0.3 0.3 | 5. A beam 4 m long
! cmd:blockout add railing 5 1 | 6. A railing 5 m long: 6 posts at the default 1 m spacing
! cmd:blockout set spacing 0.5 | 7. Posts at most half a metre apart: 11 posts
! cmd:blockout add roof 6 4 35 | 8. A gable roof over 6 m by 4 m at 35 degrees
! cmd:blockout set roofstyle hip | 9. The same roof, hipped
L and U stairs have five handles. Drag the lower run, upper run, flight width, landing or top. Turn Left mirrors the return. Try the secondary handles on a column base or capital, roof edge, railing post, arcade, room floor or door frame. Hold Ctrl to bypass snapping.
! cmd:blockout add stairs l 1 3 2 8 | 10. Stairs with a landing turning a quarter, 8 steps a flight
! cmd:blockout add stairs spiral 1 0.1 3 16 270 | 11. Spiral stairs turning 270 degrees in 16 steps
! cmd:blockout add arcade 4 2.5 3 | 12. An arcade of 4 arches on 5 columns
# From the console
- `blockout add column [radius height]`, `pilaster [radius height]`, `beam [length depth width]`, `railing [length height]`, `roof [length span pitch]`, `stairs l|u [width total_height run steps secondrun landingextra turnleft]`, `stairs spiral [radius inner_radius total_height steps turn]`, `arcade [count span height]`. `blockout set taper|shaft|baseheight|capitalheight|basewidth|capitalwidth|spacing|postsize|railsize|railheight|bottomrail|roofstyle|pitch|ridge|overhang|thickness|length|span|totalheight|flightwidth|steps|fill|innerradius|turn|count|columnwidth|archrise|archthickness|depth|radius|height|segments <value>`; `blockout outline <x z> ...` gives a railing or a roof its plan; `blockout set material roof <material>` is the Roof Material.
? A railing 5 m long has Post Spacing 1 m. How many posts, and what if you set the spacing to 0.4 m? | 6 posts: one at each end and one every metre. At 0.4 m the posts stand at most 0.4 m apart, evenly: 14 posts (13 gaps of 0.385 m). At most 256 posts a side are made.
? You set a Roof's Pitch to 45 degrees and then type a Ridge Height. What happens to the Pitch? | It follows: Ridge Height is not a separate number but the Pitch worked out for the roof's sizes, and typing it sets the Pitch from it (the ridge's rise over the half span, a Hip's over the nearer half side, a Shed's over the whole span).
? Why does a Column's Taper stop at 0.05, and a Spiral's steps at 170 degrees each? | A shaft that narrows to nothing has no top to stand a capital on, and a step is one convex block: turned more than half a circle it would not be convex. The numbers are held to what can be built, so the mesh stays closed and valid.
? You scale a Railing to twice its length. Does it have twice the posts? | Its Length doubles and its Post Spacing stays, so yes: about twice as many posts at the same spacing. Its Rail Height and the posts' and rails' sizes scale with the other axes.
)", "architecture"},
    {"Where a Posing Frame Goes", "The Profiler's Posing block, what the editor keeps between frames, and what still costs", R"(
Dragging an IK handle, scrubbing a clip or playing it on a skinned avatar asks the editor for a new pose every frame, and a pose is not one cost: the constraints are solved, every mesh skinned to the moved bones is deformed again, shape keys and outlines follow, the changed meshes go to the card, and the windows draw. This lesson shows how to place a slow frame, what the editor keeps from one frame to the next so a small pose change stays small, and what a pose of the whole body still costs.
# The Posing block
Window > Profiler shows a "Posing" block while a rig is posed: the milliseconds of the constraint solve (split into FK, IK and VRChat constraints), the full-body solver and AutoPosing around it, the skin's cache keys and the skinning itself, shape keys, outline shells, the in-place mesh moves with their normals and tangents, the mesh uploads, Record, the clip, the trails, the springs, the undo step, and how many of each ran in the frame - among them how many render meshes were built whole and how many moved in place, how many skins the card drew and how many palettes were sent to it. The parts nest and overlap, so they are not added up. `perf status` prints the same lines for the last frame.
# perf drag
`perf drag gizmo x 80` presses the active object's Move or Rotate handle where the gizmo's own hit test has it, moves 80 pixels in 30 frames and lets go, as real mouse events; `perf drag puppet lhand 40 30`, `perf drag key g 40 20` and `perf drag ruler 0 40` do the same for a Puppet handle, G / R and the Animation window's ruler. It logs the press, first-move, mean, longest and release frames and the parts of a drag frame. While it plays, the real mouse is ignored, and Esc stops it.
# The stand-in avatar
`benchscene avatarlike` builds an avatar of a real one's size from Blendity's own shapes - 292 bones, 15 skinned meshes of about 140,000 triangles, spring chains, constraints, outlines and shape keys; the quick one is a fifth of it. `benchscene avatarworld` stands it in the world stand-in. The stress section `posing` (`blendity_stress --only posing`) drives every pose row on them.
# What the editor keeps between frames
A pose change is paid for by the meshes it moves, not by the avatar's size. Each skinned mesh is deformed once a frame and only when a bone it is bound to moved; while nothing under the character moves, its key is kept and not hashed again. A deformed mesh moves in place - positions, normals and tangents are written into the render mesh the views already hold, where the mesh used to be built whole. A mesh whose shape is asked for before the frame's pose is final is still built whole. The world around the character keeps its rows on the card while the character moves. The constraints are solved once more after the Scene view's tools, so a limb dragged there is drawn where the solver puts it and not a frame late. Record writes its keys without writing the clip out as text every frame; a clip keeps the objects it drives. The full-body solver behind the Puppet handles works on a copy of the pose and writes each changed joint into the scene once. In Play, nothing asks a skinned mesh for its shape before the springs have moved the pose.
# What the card does now
In a view the graphics card draws, a posed character is skinned by the card. The first time a skinned mesh is drawn it goes up once as its rest vertices with its weights (up to eight bones a vertex, normalised once); after that the editor sends only the palette - a matrix, a dual quaternion and a rigid flag for each bone, about 30 KB for 292 bones - and the card moves the vertices in a compute pass before the frame's first pass. Every pass and both views of the frame draw that one result, so a second view adds no work. Normals and tangents are turned by the bones as Unity does it, and the CPU views use the same rule, so the two draw the same picture. The shadow map's frame and the close-up test use a box worked out from each bone's rest box moved by the palette: never smaller than the posed mesh, and larger - a few times larger for a dual quaternion pose, whose blend can swing past the bones' own boxes. In the Posing block "skins on the card", "palettes sent" and "skins sent to the card" count it, and "render meshes skinned" stays at 0 in such a frame.
An Outline is skinned too: the line's shell is built once for the mesh at rest (when its Thickness, Thickness Group or distance step changes, not when you pose) and then moved by the same bones and weights as the body, as a skin of its own, so a posed toon character builds no shell a frame ("outline shells" stays at 0 while you pose). That makes the line an approximation: the shell is the rest's hull pushed out along the rest's normals and then posed, where before it was pushed out along the posed normals. A vertex on one bone lands exactly where it did. Where bones blend the push points another way: a linear blend shortens it, a dual quaternion blend keeps its length but tilts it. On the stand-in avatar the line is at most 44 % of the thickness off the old one (the test tube's blending body, 21 %; one-bone parts exactly 0). A blink or a viseme while posing stays on the card, and the line follows it: the shell's vertices move in place (no hull is built) and only the rest vertices the shape key moved go up, with the triangles whose quad diagonal flipped; the card poses from them. A changed vertex count (the shape key made corners split another way) sends the skin whole, once, still on the card.
# What still needs the CPU
A mesh is left to the CPU - posed there and sent as a mesh, with the reason in the view's list and `perf status` - when its Skin has a vertex-group limit or a modifier after it, in Edit Mode, while shape keys under the Skin move it if the card refuses ranges, or change a render vertex's UVs (a blink or a viseme otherwise stays on the card), with a see-through, volume or baked-light material (those passes read its triangles on the CPU), when the card is too small for it or has no compute pass, or in a view that reshapes the mesh (Camera Flatten, View Angle Shapes) or traces light off its posed vertices (Realtime GI on Automatic), and the mesh you Sculpt or Weight Paint (it is posed whole on the CPU while the mode holds it). The Solid shading mode and Display As Bounds are on the card like the other views. Picking, snapping, mesh colliders and exports read the posed vertices the deform makes every frame, not a posed mesh built for drawing, so a click on a raised arm finds it without costing a frame; the path tracers and F12 ask for the posed mesh once per pose, when a render starts.
# What a frame still costs
Moving one hand's IK target moves the two or three meshes the arm carries; turning the chest, dragging a Puppet handle or scrubbing a clip moves every mesh. On the card a mesh costs its palette (about 30 KB for 292 bones) and a compute dispatch, not its vertices sent, so what a pose costs no longer grows with the avatar's triangles: on the stand-in avatar alone, turning the chest takes 6.9 ms a frame, a Puppet handle 12.3, a scrub 7.9 (10.8 with the Game view open beside) and Play with the springs 9.7 ms - every one inside 16.7 ms, where before the card skinned they were 37 to 70 ms (11 to 18 ms of that sending the moved meshes to the card, 8 to 11 moving them in place, 7 to 10 the outline shells). Inside a world the card also draws, a frame is the world's draw plus the pose: the chest 11.1 ms, an IK target 9.4, R on the chest 16.0, but a Puppet handle 20.8, a scrub 20.5 and Play 24.7 - there the card's render call (6 to 15 ms) and lighting (3 to 9 ms) hold the frame, and skinning, palettes and uploads are under 2 ms. The CPU still deforms the moved meshes' vertices every frame - picking, snapping and the renders read them - and with the skin setup that is 1.5 to 2.4 ms in a drag. The solve is small in all of them: under 2 ms for the full-body solver, under half a millisecond for the constraints. A path-traced view open beside the drag costs most of a second a frame, so close it while posing.
? A drag frame costs 40 ms. The constraint solve is 0.2 ms and skinning 1 ms. Where do you look next? | At what the nested parts leave out: the draw (the Scene view, the views' meshes sent to the card, the outlines) is usually the rest; the Posing block shows the skin and the constraints are small, so the cost is elsewhere in the frame.
? A scrub row reports 2 ms a frame. Why might that be wrong? | If the layout hides the Scene view (the Animation window opened as a tab over it), no view is drawn at all, so nothing is skinned: check that the view renders count is not 0.
? Dragging a hand's IK target costs 5 ms a frame, turning the chest 7 ms, on the same avatar alone on the card. Why the difference? | A pose is paid for by the meshes it moves: the hand's target moves the meshes bound to one arm, the chest moves the upper body, and each moved mesh is deformed and its palette sent to the card (before the card skinned, also moved in place and sent whole, which made the chest 37 ms).
? The Puppet handles run a full-body solver. Is that why a Puppet drag is the slowest drag? | No - the solver is under 2 ms of the frame. A Puppet drag moves the whole body, so every mesh is deformed and every skin gets a new palette, as when a clip plays.
? In the Posing block "render meshes built whole" is above zero on every frame of a drag. What does that tell you? | Some mesh could not follow in place and was built again from nothing - the outline shells are, and so is any mesh whose shape was asked for before the frame's pose was final.
? On the card, a posed frame shows "palettes sent" 15 and "skins sent to the card" 0. What was sent? | One palette for each of the 15 skinned meshes (a matrix, a dual quaternion and a rigid flag for each bone) and no mesh: the skins went up once, before, with their weights, and the card moved their vertices itself.
? A skinned mesh's Skin has a vertex-group limit and the Profiler shows "skins posed on the CPU" above zero. Is the whole view on the CPU? | No. Only that mesh is posed by the CPU and sent as a mesh, with its reason in the view's list; the rest of the view, and the other skinned meshes, stay on the card.
? The card's box for a posed mesh is larger than the mesh. Why not the exact one? | The exact box needs every posed vertex, which is the work the card took over. The box worked out from each bone's rest box moved by the palette is cheap and can't be smaller than the mesh, so a character is never cut off at the edge of the view or out of the shadow map.
! cmd:benchscene avatarlikequick | 1. Build the small stand-in avatar (about 60 bones and 20,000 triangles)
! cmd:perf pick chest | 2. Select the chest bone of its rig
! cmd:tool rotate | 3. Choose the Rotate tool
! cmd:perf drag gizmo rz 60 frames 20 | 4. Turn the chest 60 pixels as a real drag; when it ends, the Console's "perf drag counts" line says how many meshes a drag frame moved in place and how many it built whole
)", "posing"},
    {"LoopTools: Loops to Circles, Curves and Planes", "Relax, Space, Circle, Flatten and Curve, built in as in Blender 5.3", R"(
LoopTools was a Blender add-on for twenty years; Blender 5.3 made its loop tools part of Edit Mode (Mesh > Transform), and Blendity has the same five in the Mesh menu's Deform group. Each works on loops: the edges whose two ends are selected. A vertex where three selected edges meet splits the loops there. In Unity, ProBuilder has none of them; a modeller would write each as an editor script.
@ source/blender/bmesh/operators/bmo_relax_edge_loops.cc, bmo_space_edge_loops_evenly.cc, bmo_circularize.cc, bmo_flatten.cc, bmo_curve_edge_loops_between_selected.cc
# The five
| Operator | What it does | Adjust Last Operation (F9)
| Relax Edge Loops | smooths a loop without shrinking it; an open loop keeps its ends | Iterations, Cubic / Linear, Space Evenly
| Space Edge Loops Evenly | the same vertices at equal distances along the loop's own curve | Factor, Cubic / Linear, Lock X Y Z
| To Circle | each loop, or a selected face region's border, a circle | Factor, Best / Interior Fit, Rotation, Custom Radius, Space Evenly, Flatten, Lock
| Flatten | the selected vertices on one plane: the best fitting one, the faces' normal, or facing the view | Factor, Plane, Lock
| Curve Edge Loops Between Selected | the loops between selected vertices bent onto a smooth curve through them | Factor, Interpolation, Clamp Elevation, Extend Loop, Space Evenly, Lock
# The theory
Relax, Space and Curve fit a natural cubic spline through the loop: a curve made of cubic pieces that meet with the same slope and bend, the bend zero at an open loop's ends. Finding it is one tridiagonal linear system per axis, solved in linear time; a closed loop's system wraps around, and is solved with the Sherman-Morrison formula. Relax moves every other vertex half way to the spline through its neighbours, then the others - so it smooths without the shrinking that plain Laplacian smoothing (Smooth Vertices) causes. To Circle fits a circle in the loop's best plane by least squares; Flatten's Best Fit plane goes through the vertices' centre, its normal taken from the cloud's extreme points: the vertex farthest from the centre gives one direction, the vertex farthest across it a second, and the vertices most opposite each close the two spans the normal is crossed from - quick, and close to the least-squares plane for a patch that is nearly flat.
> [FoCG] 15 Curves: cubic splines, continuity and interpolating curves
> [FoCG] 2.7 and 6 Linear algebra: least squares, planes and normals
# Try it
! cmd:create Plane; edit face; fsel 44 45 54 55; editop circularize | 1. To Circle: the border of the Plane's middle four squares becomes a circle (F9: Rotation, Custom Radius)
! cmd:editop randomize; redo amount 0.3; editop flatten_loops | 2. Jitter those faces up and down, then Flatten them back onto one plane
! cmd:esel 48 49 49 50 50 61 61 72 72 71 71 70 70 59 59 48; editop randomize; redo amount 0.3; editop relax_loops | 3. The same circle as an edge loop, jittered, then Relax Edge Loops smooths it (F9: more Iterations)
! cmd:editop space_loops | 4. Space Edge Loops Evenly: the loop's vertices at equal distances
! cmd:edit vertex; vsel 22 27 32; editop randomize; redo amount 0.8; editop curve_loops | 5. Three vertices of a row moved, then Curve Edge Loops Between Selected bends the row through them
? You select one open row of five vertices and Relax it. Which ones move? | The three in the middle. An open loop keeps its two ends, so it stays attached where it starts and stops.
? Why does Smooth Vertices shrink a ring, and Relax not? | Smooth moves each vertex toward its neighbours' average, which is inside a curved ring, so every pass makes it smaller. Relax moves a vertex toward the spline through its neighbours, which runs through them, so the ring keeps its size.
? You run To Circle with Interior Fit on a star-shaped loop. Do the star's tips or its notches move? | The tips. Interior Fit only moves vertices toward the centre, so the circle passes through the innermost ones and the tips are pulled in to it.
? Flatten with Lock Z on: what happens to a vertex that needed to move up? | It keeps its Z. A locked axis is the object's own axis no vertex may move along, so the plane is reached only along X and Y - or not at all, for a plane facing up.
)", "looptools"},
    {"Panoramic Cameras", "A camera that sees all around, as Blender's Panorama Type", R"(
A normal camera maps a flat window onto the scene, so it can never see more than about 170 degrees. A panoramic camera lays every direction around it onto the picture instead: an Equirectangular camera draws the whole sphere like a world map, a Fisheye a circle, a Central Cylindrical the wall of a cylinder, a Mirror Ball the reflection in a chrome ball. Blender's Cycles has always had them; EEVEE got them in 5.3, and Blendity's rasterizer, Game view, Camera Preview and path tracer show them too.
# Try it
Select a Camera and set Camera > Projection to Panoramic in the Inspector. Panorama Type and only that type's numbers appear: Equirectangular has a latitude and a longitude range (-90 to 90 and -180 to 180 degrees show everything), the fisheyes a field of view, Equisolid also the lens in millimetres, the cylinder a height range. The Camera Preview shows the picture.
# How it is drawn
A rasterizer only draws flat pictures, so Blendity (like EEVEE) draws the sides of a cube around the camera - only those the projection needs: a fisheye of 120 degrees needs the front and four sides, an equirectangular one all six - and then, for every pixel of the panorama, works out which way it looks and copies the colour from that cube face. The faces are drawn a little wider than 90 degrees (a 5 percent overscan) so the smooth lookup at their edges stays inside them. Depth of field and the camera's filters are not applied to a panorama.
@ blender/source/blender/draw/engines/eevee/eevee_camera.cc (panoramic_view_mask_get), shaders/eevee_camera_lib.bsl.hh
> [FoCG] 7.1 Texture mapping (looking a colour up by direction), 8.1 Viewing transformations
? Why can a perspective camera not show 180 degrees or more? | Its picture is a plane, and a plane at distance 1 would have to be infinitely wide to reach the horizon; every direction is mapped to where its ray crosses that plane.
? A fisheye of 90 degrees draws one cube face, one of 120 degrees five. Why? | A face covers 90 degrees plus its overscan, a little over 45 degrees each side of its axis; a 120 degree fisheye looks 60 degrees off axis, past the front face, into the four side faces.
? What does a pixel in the corner of a fisheye picture show? | Nothing: it is outside the circle, so it stays black.
! cmd:create Camera; camera panoramic equirectangular | 1. Add a camera and make it Equirectangular (the Inspector's Projection says Panoramic now); look at the Camera Preview
! cmd:camera panoramic fisheye equidistant | 2. Make it a Fisheye Equidistant: the picture becomes a circle
! cmd:camera panoramic off | 3. Back to a normal camera
)", "panorama"},
    {"Project Version Control", "Stage a file, review a scene conflict and share a draft on GitHub", R"(
Open Version Control in the Window menu. Its Project Git tab uses the folder shown at the top. Save your scene before staging so that Git sees your latest changes.
# Try it
! cmd:window Version Control | Open the dockable Version Control panel
Choose Refresh status. Select a changed file and compare Working diff with Staged diff. Stage selected adds that file's current changes to the index. Review commit shows eligible files. If you staged changes, Commit staged uses the index. Check the list before confirming.
Under Branches and sync, Fetch downloads the current branch. Pull fast-forward applies that fetched branch when your history can advance directly. For a divergent history, Merge upstream asks you to confirm a merge. Review any conflicts and commit the result.
Open the branch picker from the Git status button. Use Search branches to find a branch, and Favorite to pin it. Tab moves between the controls. If you have unfinished edits, open Branches and sync and choose Save work with branch. Confirm, then select Choose branch while paused.
Review the affected files and confirm the switch. Reload the scene if prompted. Check additions, edits and removals before choosing Sync branch changes. When you return to a clean branch, use Restore branch work to recover its saved edits.
Open History to see merge parents, branch labels and commit authors. Choose Load older commits to continue browsing.
Sign in with GitHub CLI opens the device page and copies the terminal command. Enter the code on GitHub. After the terminal confirms sign-in, enter the expected login and choose Verify completed sign-in. Manage GitHub accounts lets you switch the CLI account and set a preferred login for this repository.
? Where do you enter a GitHub device code? | On GitHub's device page. Your terminal shows the code.
Choose Repositories and Refresh Repositories. Check visibility, access and the destination outside your current project before opening a copy. Create Private Repository starts a publication review. Adding origin and pushing each require confirmation.
In GitHub, check your account, enter the repository's HTTPS URL and refresh Pull requests. To propose your work, push the branch first, then review and confirm a Draft PR.
Select a pull request to see its review decision, files, commits and checks. If a decision is unavailable, check GitHub. For recent account events, choose Activity and Refresh Account Activity.
? A scene has an incoming deletion. What happens if you use incoming? | The scene file is removed from the project. To keep the local version too, enter an unused copy path before confirming.
? Does Fetch replace your open scene? | Fetch updates the remote branch information. Pull fast-forward, merging and switching branches can change files on disk. Review the reload prompt for your open scene.
)", "version-control"},
};

int lesson_index(std::string_view id) {
  for (int i = 0; i < lesson_count(); ++i)
    if (id == kLessons[i].id) return i;
  return -1;
}

int lesson_count() { return (int)(sizeof(kLessons) / sizeof(kLessons[0])); }
const Lesson &lesson(int i) {
  if (i < 0) i = 0;
  if (i >= lesson_count()) i = lesson_count() - 1;
  return kLessons[i];
}

}  // namespace bl

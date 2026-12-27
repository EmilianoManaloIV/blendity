# The Blendity manual

Blendity is a 3D editor that works like Unity (windows, navigation, gizmos, the Inspector, Play mode) and models,
unwraps, textures, renders, rigs and animates the way Blender does. This manual walks through the work in the order
you'd do it, one chapter per stage. Each chapter has short **examples** to follow and the **use cases** it's good for.

The same ground, written once as a book with the editor's figures and a full reference list, is
**docs/Blendity-User-Guide.pdf** (attached to every release); its companion **docs/Blendity-Architecture.pdf** is for
whoever wants to know how the software works (round 409, ADR 0104). This file stays the living manual.

Inside the editor the **Learn** tab (F1, or the orange Learn button) has the same ground as interactive lessons:
"Try it" buttons that drive the editor while you watch, questions to check yourself, and the Blender source files
and book chapters behind each idea. Each chapter here names its lesson.

**Contents**
1. [Getting around](#1-getting-around)
2. [Reference and planning](#2-reference-and-planning)
3. [Blocking out](#3-blocking-out)
4. [Modeling and topology](#4-modeling-and-topology)
5. [UV unwrapping](#5-uv-unwrapping)
6. [Materials and textures](#6-materials-and-textures)
7. [Lighting and rendering](#7-lighting-and-rendering)
8. [Rigging and skinning](#8-rigging-and-skinning)
9. [Animation](#9-animation)
10. [Files: import and export](#10-files-import-and-export)
11. [Performance and the minimum machine](#11-performance-and-the-minimum-machine)
12. [Shortcuts: Unity and Blender side by side](#12-shortcuts-unity-and-blender-side-by-side)
13. [The console](#13-the-console)

---

## 1. Getting around

A refusal's toast often carries a **Fix** button that does what it asks: stop Play, cancel the running job, open the
window it needs. What UV Report and Scene Statistics find opens in a **Report** dialog; Copy takes the lines.

The **?** beside the status bar's hint opens the Learn lesson for what you are doing. In Tablet Mode the status bar and
the toasts grow so their buttons (Cancel, Fix) are pen-sized. A **CPU** badge in the Scene view's bar says the views
draw on the CPU although Auto wanted the graphics card; its tooltip says why.

**The windows.** Scene (the 3D view you edit in), Game (what the active camera sees), Hierarchy (the objects as a
tree), Inspector (the selected object's components), Project (the files in `Assets`), Console (messages and a
command line), plus the UV Editor, Render, Materials, Textures, Modeling Tools, Lighting, Rigging, Animation,
Profiler and Learn windows under **Window**. Drag a tab onto another tab bar to group it, onto an edge to split.

**Layouts for each stage.** The **Layout** dropdown (top right, as in Unity; Blender calls them Workspaces) arranges
the windows for a stage of the work and shows only that stage's tools, so the editor never feels like every tool at
once:

A layout is a stage of the work: it shows that stage's tools *and tabs* (task 0235). A tab you open from the Window
menu shows for the session whatever the stage; right-click a tab > *Show All Tabs* shows every tab. In one area,
Materials, Textures and Lighting fold into one *Shading* tab with a row of the three under it (Rigging & Animation
and Tools fold the same way; *Fold Groups* in the tab menu turns it off). A strip whose labels don't fit shows the
inactive tabs as icons, then lists the last ones under »; the stage's hidden tabs are listed under +N. The Scene view's bar reads
*Layout > Mode > Tool*, each part a dropdown.

| Layout | Windows | Tools shown |
|---|---|---|
| Default | everything | everything |
| Reference & Planning | Scene, Game, Project | create, reference images, cameras |
| Blocking Out | Scene, Modeling Tools | primitives, drawing, snapping |
| Modeling & Topology | Scene, Modeling Tools | Edit Mode, checks, curves and lattices |
| UV Unwrapping | Scene beside the UV Editor | Edit Mode, UVs |
| Texturing & Materials | Scene, Game, Materials, Textures | materials, textures, baking |
| Lighting & Rendering | Scene, Game, Lighting, Render | lights, cameras |
| Rigging | Scene, Game, Rigging | bones, skins, IK, deformers |
| Skinning & Weight Painting | Scene, Rigging | skins, weights |
| Animation | Scene, Game, Animation along the bottom | animation, rigging |

Nothing is ever gone: hidden tools still answer their keys and console commands, and **Window > Layouts > Show All
Tools** shows everything. **Save Layout...** keeps your own arrangement.

**Navigating** (Unity's mouse): Alt+left drag orbits, middle drag pans, the wheel zooms, hold the right button and use
W A S D (Q / E down / up, Shift faster) to fly, F frames the selection. Click the cones of the gizmo in the corner for
front / top / side views, its centre for perspective / orthographic.

**Fingers and a pen on a 2-in-1.** Tablet Mode (the tab menu, or Preferences > Pen and touch > Tablet Mode: Auto turns
it on when the keyboard folds away) makes the targets half as big again, and then fingers navigate while the pen
works:

| Action | In Tablet Mode | Otherwise |
|---|---|---|
| One finger drags in the Scene view | orbits round the pivot; a flick glides on | box-selects, as the mouse |
| One finger taps / double taps | selects / frames the selection (Edit Mode on vertices or edges: the edge loop) | clicks / double-clicks |
| Two fingers | pinch zooms, drag pans, twist turns | the same |
| One finger drags a list or panel | scrolls it (sideways still moves sliders and numbers) | as the mouse |
| The pen | selects, moves, draws, paints, as the mouse | the same |
| The pen's side button held while dragging | orbits; Shift pans, Ctrl zooms | the same |
| The pen in the **Draw tab** (Window > Draw) | Choose **Canvas** for the Scene Camera, Game Camera or Paper. The arrows, A / D and W / S orbit and dolly the Scene camera and Shift+arrows pan while the pen is up. Place in 3D puts each stroke at the depth under the pen. The toolbar includes Undo, Redo, Brush, color, Size, Ink, Erase, Canvas, Layers, Ruler, Ellipse, Curve, Symmetry, Perspective, Steady Stroke, Predictive Stroke, the zoom (click: fit) and More (Source: Scene Camera / Game Camera / Paper, Paper Color, Pen, Guides, Build, Place in 3D, Fit, Zoom, Turn, Flip Canvas, Hide the Tools). The wheel zooms about the pointer, a middle-drag or Space+drag pans, Shift with either turns (Ctrl: 15 degree steps), two fingers pinch and twist, Home or a double middle-click fits, a tap of Space opens the Wheel; Tab hides the tools (Tab or Esc brings them back). The brush palette (round 320; the toolbar's Brush shows and hides it): the puck - drag sideways for the size, up and down for the opacity - and a tile a brush (Pencil, Pen, Inker, Felt Pen, Marker, Airbrush, Eraser, Stroke Eraser; double-click for Brush Properties: Size, Opacity, Edge, Pressure, Min Size, Steadiness; Duplicate, Reset). Over the pad: B the last brush, E the Eraser (it cuts what it crosses; the pen's eraser end too), [ ] the size, Shift+[ ] the opacity, B held and dragged the puck at the pen. Space tapped over the pad, or the pen held still on it half a second, opens the Wheel's draw set (Pencil, Inker, Marker, Eraser, Ruler, Fit, Hide Tools, More; round 321). Over the pad, Photoshop's view keys: Ctrl+= / Ctrl+- zoom about the pen, Ctrl+1 is 100%, Ctrl+0 fits; 4 / 6 turn the canvas, 5 sets it upright; More > Wheel / Dial makes the wheel zoom, size the brush, turn the canvas or fade the brush (Ctrl+wheel always zooms; round 323) | the same |
| The pen in **Sculpt Mode** (Modeling Tools > Sculpt; `sculpt on`) | drags a brush over the mesh: Draw raises along the normal (Alt carves), Shift smooths keeping the volume, Grab pulls what is under the first dab; the pen's pressure drives the strength or the size (Pressure); only the vertices in the circle move; a stroke is one undo step (task 0236) | the same with the mouse |
| The pen with the **brush set** (the Sculpt section; the Wheel's Brushes and Symmetry rings; `sculpt brush|symmetry|lazy|alpha|stroke`) | ten brushes (Clay Buildup, Inflate, Flatten, Scrape, Pinch, Crease, Snake Hook join Draw, Smooth, Grab); Mirror X / Y / Z and Radial apply each dab at its instances, summed where they overlap; Lazy Mouse steadies the stroke; an image alpha shapes the dab, turned to the stroke; Dots, Drag Dot, Drag Rect, Freehand and Spray lay the dabs down (task 0237) | the same with the mouse |
| The pen with **Ctrl in Sculpt Mode** (the Sculpt section's mask and group rows; the Wheel's Masks ring; `sculpt mask|group|hide|show`) | paints the mask that holds the surface (Ctrl+Alt takes it away; off the model a click inverts, a drag masks a rectangle); Ctrl+Shift on a face shows its polygroup alone, off the model shows all; hidden faces leave the picture, the id plane and the brush (task 0238) | the same with the mouse |
| The pen on a **subdivided object** (Dynamic Subdivision in the Sculpt section; `sculpt subdiv <n>|off`; the Wheel's Subdivide + / -) | works the cage while the eye sees the Subdivision Surface: the pick is moved onto the cage along the ray, and each dab recomputes only the subdivided points it reaches, bit for bit the full subdivision (task 0239) | the same with the mouse |
| **DynaMesh** (the Sculpt section's Resolution, Smooth and button; `sculpt dynamesh [res] [smooth]`; the Wheel's Brushes ring) | rebuilds the mesh as a closed shell of even quads at the resolution, overlaps merged and inner walls gone, the mask kept, one undo step (task 0240) | the same with the mouse |
| **Quad Remesh** (the Sculpt section's Target Faces and button; `sculpt remesh [faces] ...`) | QuadriFlow on a worker: quads that follow the form at about the count, the mask kept, one undo step when it lands; Esc cancels (task 0241) | the same with the mouse |
| The pen with **Dyntopo** on (the Sculpt section's Dyntopo and Detail; `sculpt dyntopo on|off|<detail>`; the Wheel's Size ring) | tessellates under the brush as it moves: edges longer than Detail x the radius split, shorter than two fifths collapsed, then the brush moves; one undo step a stroke holding the mesh (task 0242) | the same with the mouse |
| The pen in the **Layers window** (Window > Layers; Draw tab > Layers > Open Layers Panel) | a press on a row picks the layer, a drag on its name reorders, the eye hides (Alt: solo), the lock keeps the pen and the eraser off it, the slider is the layer's opacity (two overlapping strokes stay one tone), the combo its blend mode; held still on a row it opens the Wheel's layers set (task 0234) | the same, with double-click to rename and right-click for the row's menu |
| The pen's side button clicked, or the pen or a finger held still half a second | the Wheel: flick or tap Undo, Delete, Extrude, Face... (Space opens it with a keyboard; right-click any menu row > Add to the Wheel puts a command on it) | the same |
| Drag the Scene Gizmo / its hand / its magnifier | orbits / pans / zooms | the gizmo orbits (the hand and magnifier show with Preferences > Pen and touch > Navigation buttons: Always) |

A finger's press waits a moment before it counts, so a pinch never starts a box select. On Windows a palm resting on
the screen while the pen is near is ignored. On Linux, fingers and pens come through XInput 2 where the system has it,
and touches are ignored while the pen is moving; on a Mac, the trackpad's pinch and twist navigate and a tablet's pen
has its pressure and tilt.

> Learn: *The Editor Layout > Fingers and a pen on a 2-in-1*.

**Selecting and moving.** Click to select, Ctrl+click to add, drag a box. Q W E R Y pick the View, Move, Rotate,
Scale and Transform tools; Blender's G / R / S also work, with X / Y / Z to lock an axis and a typed number. Hold Ctrl
to snap. Ctrl+Shift while moving drops the object onto the surface under the mouse; V snaps a vertex onto another.

**Objects and components.** As in Unity, everything in a scene is a GameObject with a Transform; what it does comes
from its components (MeshFilter, MeshRenderer, Light, Camera, Rigidbody, Animation...). Create objects from the
Hierarchy's right-click menu or the GameObject menu. Drag a Hierarchy row onto another to parent it.

**Object fields.** A field that names another object (a Boolean's or a Lattice's Object, an IK Target, a skin's
Armature) takes a typed name, or an object dragged onto it from the Hierarchy; pressing a row and dragging it onto a
field doesn't select it, so the Inspector stays where it is.

**The Inspector.** Click a number field and type; fields take expressions: `2*pi`, `+=1`, `*=2` (relative to each
object's own value), `L(0,10)` (spread evenly across the selection) and `R(0,1)` (random per object). With several
objects selected, a change applies to all of them, as in Unity.

**Origins.** GameObject > Set Origin (or Inspector > Transform) moves the pivot to the bounds centre, the median, the
centre of mass, the bottom centre, a typed point, the edit selection or the Scene view pivot without moving anything
on screen; **Edit Origin (Handles)** (GameObject menu) moves only the origin with the gizmo and snaps it to vertices, edges and faces.

**Play.** Ctrl+P plays the scene; changes made while playing are thrown away on Stop, as in Unity. Components for
play: Rigidbody (with Jolt Physics when Blender's libraries are present), Rotator, Oscillator, PlayerController,
and Animation (chapter 9).

**Undo** (Ctrl+Z / Ctrl+Y) covers the scene, materials, textures and animation clips.

**Find any command.** Ctrl+K (or F3) opens the command palette: type a few words and every action, window, layout,
creatable object and console command that matches is listed with its shortcut; Enter runs it, even a tool the current
layout hides. Right-click a row (or a menu row) for its small menu: Quick Favorites (Shift+Q, one list per layout), the Wheel
(Space; the set for where the mouse is), **My Tools** (a window of your own panels, each a grid of commands; `panel`), or
**Assign Shortcut...** (the next key you press binds it, anywhere; `shortcut <chord> <command>`). Preferences > UI file saves
the whole arrangement - layout, windows, feel, keymap and your shortcuts, panels, the Wheel's sets, favorites, theme, scale -
as one `.blendity-ui` file and loads it back (`ui save|load`; two built-ins, Blender-like and ZBrush-like). The
status bar says what the mouse and keys do where the mouse is, and offers Undo for the last action. A warning appears as
a toast over the Scene view for three seconds, with a Fix button when a command puts it right (Paint on a mesh with no
surface offers one); a button that cannot work now is dim, and its tooltip says why. A long job (a bake, a remesh, a render) shows in the status
bar's right slot with its progress, the time it has run and an estimate left, and a Cancel; when it ends a toast says so.
Every shortcut you see in a menu or a tooltip is the one your keymap preset binds (Preferences > Keymap), and New or Open
asks "Save changes?" when the scene has changes since its last save. Window > History lists every undo step; a click goes
back to it. Ctrl snaps a drag (the increment is the dropdown beside the magnet), keeps Push/Pull's original face or a Sketch
stroke freehand - the hint says which - and `]` / `[` set a modal's segments or count when you have no wheel. The sky, fog and ambient light are edited in one place, the
Lighting window (the Render window points there); the Render window's Render Devices section is where every device choice
is read, Auto meaning the GPU when there is one. The Render window's image pans with a left drag (a pen has no middle
button), a Tone Curve point goes by Alt+click, the Materials toolbar has Assign to Selection, and the Textures toolbar's
Export Textures... packs the texture set for glTF, Unity, URP, HDRP, Unreal, Poiyomi or lilToon. Animation has keys of its own in every preset -
set a key, play the clip, step to the previous or next key, Record (Shift+K and Ctrl+Shift+K under Unity, Shift+I and Up / Down
under Blender; the menus and the palette show your preset's) - and while Record is on the Scene view wears a red frame and a RECORD badge.
In Weight Paint, Ctrl or the pen's eraser subtracts weight with the Add brush, as in every other brush; in the Rigging
window's Skin section a Skeleton dropdown picks the skeleton to bind to, no Ctrl+click needed. In the Console, Up and Down recall the commands
you typed, and a mistyped command is answered with the nearest known ones. The Inspector shows
each component's first seven fields (Show more for the rest, All Fields for everything); each stage layout's first use
shows a guide strip with its next three steps. While dragging a gizmo arrow, type a number to move exactly that far.

**Windows on other screens.** Drag any tab out past the editor's edge and it gets a window of its own where you let
go; right-click a tab for Move to New Window, Move to Display N or Move to Main Window. Each window is a dock of its
own, at its own display's scale; the scene, selection and undo stay one, and the windows come back with the layout.
A Render or Game tab in its own window can be Render Only (the picture alone, fitted, its controls at the top) and Full
Screen on that display - a second monitor showing the render large. A tab dragged onto **another editor window** docks
there (a tab in its bar, a split at its edges), and the Scene view, the Game view and the Inspector can be **duplicated**
(the tab menu's Duplicate into New Window; `dock duplicate Scene`): a second Scene view has a camera of its own, a second
Inspector a **Pin** that keeps one object while the selection moves on - a drawing tablet beside the screen holds both
while the main window keeps its own. **Tablet Mode** (the tab menu) makes a window's
UI half as big again for a pen or a finger; a pen's pressure and tilt shape the Editing tab's brush, its eraser end
erases, and a palm resting on the screen is ignored.

**Example: the render on a second screen**
1. Drag the Render tab out of the editor onto your second display (or right-click it > Move to Display 2).
2. Right-click its tab > Render Only, then at the top of the window, Full Screen. F12 renders into it.

> Learn: *Welcome to Blendity*, *The Editor Layout*, *Navigating the Scene View*, *GameObjects, Components and Objects*,
> *Hierarchy, Parenting and the Scene Graph*, *Move, Rotate, Scale*.

---

**Your editor, your way.** Everything above is movable: the **Wheel** (hold the pen's button or Tab in a view: one radial
menu with the tools, brushes and sizes of whatever mode you are in), **panels** that dock into any window or float on a
second screen, a **shortcut for anything** (Assign Shortcut... on any menu item, `shortcut <chord> <command>`), a **UI file**
(Preferences > UI file) that saves the whole arrangement to share or restore, and the **module registry** (Window > Modules)
that hides what you do not use. The layouts are stages of one pipeline - Reference, Blocking, Modeling, Sculpting, UV,
Texturing, Stylized, Lighting, Rigging, Animation - and each shows the tools of its stage first (Show All Tools shows the
rest). The Learn tab's *Customizing the Editor* lesson walks through it.

## 2. Reference and planning

**Reference images.** GameObject > Reference Image... puts a picture into the scene as an unlit plane facing the
front, sized to the picture, kept out of renders and shadows (the console's `refimage <path> front|side|top` picks
the view). A picture from outside the project is copied into
`Assets/Textures/References`, so the scene keeps it on another machine.

**Cameras and shots.** Add a Camera (GameObject > Camera) and pick it in the Game view's camera menu; selecting a
camera shows a **Camera Preview** in the corner of the Scene view. **Pilot Camera** flies the Scene view as that
camera, and composition guides (thirds, golden ratio, safe areas) draw over its frame. Physical camera settings
(focal length, sensor, f-stop, focus) are in the Camera's Inspector; the focus eyedropper focuses on the surface you
click.

**Example: model from a front and a side drawing**
1. Layout > Reference & Planning.
2. GameObject > Reference Image..., pick the front drawing.
3. For the side drawing type `refimage <path> side` in the Console (or make a second one and turn it -90 degrees
   about Y).
4. Scale and move the planes so the drawings line up (the Inspector's Scale field takes expressions like `*=2`).
5. Switch to Blocking Out and start with primitives over them.

**Use cases:** modelling from blueprints or concept sheets; planning a shot list before building a set.

> Learn: *Cameras and Projection*, *The Editor Layout > Layouts for each stage*.

---

## 3. Blocking out

GameObject > 3D Object is in every layout. Right after adding a primitive, the **Adjust Last** panel at the bottom
left of the Scene view (F9) changes its size, segments or rings; the change stays one undo step. A click-made Draw
shape gets the panel too: a circle's or an arc's segments, a polygon's sides, a rectangle's fillet. While Bevel, Array,
Grid, Pipe, Taper or Recess runs, the bar at the bottom of the view steps its count with - and + (a pen's way to the
wheel).

**Primitives and parametric shapes.** GameObject > 3D Object: cube, sphere, icosphere, cylinder, cone, torus, plane,
quad and the Utah teapot. GameObject > Shapes (Parametric): box, plane, cylinder, cone, sphere, icosphere, torus,
capsule, pipe, arch, stairs, wedge and prism, which keep their settings in the Inspector and rebuild as you change
them, like ProBuilder's shapes.

**Drawing, SketchUp-style.** The **Draw** tools (Polyline, Rectangle, Circle, Arc, Polygon) draw onto faces or the
ground with snapping to corners, midpoints, edges and the drawing plane's axes. A closed shape on a face is cut into
it, ready to **Push/Pull** (P): move the mouse or type a distance, click to confirm. Pushed through, it makes a hole;
pulled onto another face, it joins it.

**Reshape a flat surface.** Select a polygon mesh, enter Edit Mode (Tab) and switch to Face selection (3).

- Pick one triangle on a flat top and choose **Select > Select Surface**. The selection spreads across shared
  edges and material boundaries, preserving the triangles and UVs. Use **Select Coplanar** to include matching
  faces on disconnected islands too.
- With the whole top selected, choose **Create & Extrude > Offset Face**. Drag or type a signed distance in
  local units along the face normal. Click or press Enter to confirm, Esc to cancel. F9 adjusts the distance
  afterwards. On a tapered solid the corners slide along the wall intersections. If a wall would collapse or
  another surface is in the way, try a shorter distance.
- To remove a raised detail or fill a pocket on a closed solid, select just its top or floor and choose
  **Merge & Clean Up > Delete and Heal**. The tool removes the walls and selects the restored patch.
  It needs one convex planar face surrounded by a single ring of perpendicular quads. A split cap or tapered
  pocket won't work.

**Booleans** (with Blender's libraries: the Manifold solver). Select the cutters, then Ctrl+click the object to cut
last; Mesh > Boolean (Union, Difference, Intersect) applies at once, or adds a live modifier whose cutter stays
editable as a wire outline.

**More tools.** **Join** (Ctrl+J) combines meshes, **Separate** splits off the selection or each loose part. From
UModeler and Plasticity: **Follow** (sweep a face along a path), **Spin / Lathe**, **Slice**, **Shell**, **Thicken**,
**Draft**, a Radial Array; **Smart Fill** closes holes and wire loops.

**Snapping.** Hold Ctrl for grid snapping; drawing snaps to the faces' own axes and to parallel and perpendicular
edges; X / Y / Z lay construction lines while drawing.

**Drawing in perspective, building from the construction.** Open **Window > Draw** and choose
**Canvas > Scene Camera**. The [Draw tab](guides/drawing.md) has drawing aids under **More > Guides** - a ruler, an ellipse (its minor axis shown), French
curves, symmetry, and 1-, 2- and 3-point perspective with draggable vanishing points. The pen's pressure is the width,
its eraser erases, Ctrl keeps a stroke freehand. When the pen lifts the stroke is corrected to what it meant: split at
its corners, each piece a line, an arc, an ellipse or a curve, pulled vertical, horizontal or onto a vanishing line,
its ends joined to other strokes' (an arch is two lines and an arc). The 3-point guide *is* the camera: orbit and its
points move; drag a point and the camera turns to put it there. A **canvas** can be a plane in the scene - the ground,
a face, a wall through a point (`sketchcanvas ground|face|plane`) - and a stroke on it is corrected in the plane's
metres and sits in the scene from every view; a line along the plane's axis becomes a construction line. **More > Build >
Build from Sketch** makes solids from the strokes that fix them, 3-Sweep's way: a box from three lines at a corner,
a cylinder or cone from two circles (or a circle and a line), a sweep from two circles and a path, a face from a
closed outline and its Push/Pull from a line along its normal - boxes and cylinders with their numbers in F9. **More > Build >
Sketch over the Model** keeps the drawing true from its view (a layer fades as you orbit away; Back to the Layer's
View), projects a stroke onto the face under it and traces it into a cut or a curve, and shows the model's edges to
draw against. `sketchlift` lifts a whole scaffold drawn under the 3-point guide into a wire object to build from.

**Example: a box from a drawing**
1. Open Window > Draw and select More > Pen > Canvas > The Ground. Draw two lines from one point along the red and the blue axis (they
   snap along the axes and become construction lines).
2. `sketchcanvas plane z 0 0 0` (a wall through the origin) and draw the upright from the same corner.
3. More > Build > Build from Sketch > Box: the box stands on the three lines; F9 corrects its lengths.

**Example: a doorway in a wall**
1. GameObject > Shapes (Parametric) > Box; in the Inspector make it 4 x 3 x 0.2.
2. Select the box, Draw > Rectangle (Mesh menu or Inspector), and draw a rectangle about 1 x 2.1 on its front face
   from the bottom edge (hold Ctrl to snap to the grid; the length shows as you draw).
3. Press P over the rectangle and push it through the wall: the doorway is cut.

**Example: a staircase in a minute**
1. GameObject > Shapes (Parametric) > Stairs.
2. In the Inspector set the number of steps, the height and the width; untick Fill Under for an open flight. Every
   change rebuilds it.

**Use cases:** level greyboxing; architectural massing; quick props.

> Learn: *Points, Lines, N-gons and Booleans*, *Move, Rotate, Scale*, *Drawing in Perspective*.

---

**Stylized environments.** For a Ghibli-styled or oil-paint scene: **Modeling Tools > Strokes** paints geometry - a
click on a surface adds a card (a quad facing you), a drag with Ribbon a strip - into one Stroke object whose cards shade by
their own facing, by the surface's normal, or away from a **Canopy** centre so a bush of flat cards reads as one round
volume; `strokeobj canopyfill` fills a shell round the centre, `strokeobj grass` drops blades onto the ground. **Modeling
Tools > Scatter** places instances of a named object by density (`scatter Rock`, then dab; the eraser end removes; a
painted mask keeps them off a path; `scatter merge` joins them for export). The World's **Sun Disc**, **Horizon Band** and
**Fog** finish the look in every renderer alike. The `Stylized` layout gathers these.

## 4. Modeling and topology

**Edit Mode** (Tab): 1 / 2 / 3 pick vertex, edge and face selection. The tools follow the selection mode, as in
ProBuilder and Blender:

| Do | Unity keymap | What it does |
|---|---|---|
| Extrude | Ctrl+E | Pull new geometry out of the selection; a lone vertex grows an edge, an edge a face |
| Inset | I / Ctrl+I | A smaller face inside each face (or the selection as one) |
| Bevel | Ctrl+B (wheel: segments) | Round or chamfer edges, with a profile from concave to convex |
| Loop cut | Ctrl+R over an edge | Cut a ring of new edges round the mesh |
| Bridge | Ctrl+Shift+B | Join two faces or two holes with a tube |
| Merge at center / Fill | Alt+M / Alt+F | Collapse vertices, close holes |
| Select loop / ring | Alt+click / Ctrl+Alt+click | Edge loops and rings |

**Adjust Last Operation** (F9) changes the last tool's settings afterwards, as one undo step. **Proportional
editing** (O) moves nearby vertices with falloff. **N-gon Mode** treats each flat region as one face, as SketchUp
does; the **Knife** (K) splits faces along a line.

**Modifiers** stack non-destructively, top to bottom, as in Blender: Array, Bevel, Boolean, Decimate, Mirror, Screw,
Solidify, Subdivision Surface, Triangulate, Wireframe, Weld; and the deformers Cast, Curve, Displace, Lattice, Mesh
Deform, Simple Deform and Smooth. Each has Edit Mode / Viewport / Render toggles. Drag a modifier's name to move it in
the stack (a line shows where it lands); a camera's filters, a texture's layers and the Sequencer's tracks move the
same way.

**Curves and lattices.** GameObject > Curve makes Bezier, circle and path curves; a Curve modifier bends a mesh along
one, Array > Fit Curve fills it with copies. A Lattice is a box of points that squashes the mesh inside it. Curve and
lattice points take the same keys as vertices: Extrude (Ctrl+E) adds a point beyond an end, Ctrl+R cuts a point (or a
lattice row) into a segment, Delete removes, Alt+C closes a curve.

**Checks.** Select Overlapping and the Z-fighting check find faces on top of each other; Delete Loose removes stray
vertices; Recalculate Normals (Shift+N) faces everything outwards.

**More tools.** Mesh Deform binds a detailed mesh to a low-poly cage round it; Select Similar and Select by Material;
Auto Smooth shades by angle; Mesh > From Papers has the mesh tools built from research papers (Taubin smoothing and
others).

**Example: a rounded table top**
1. Create a Cube, scale it to 1.6 x 0.05 x 0.9.
2. Tab into Edit Mode, press 2 for edges, and Ctrl+Alt+click one of the four vertical edges (they're an edge ring).
3. Ctrl+B and drag; scroll for segments. F9 to set the width exactly.

**Example: a chain along a path**
1. GameObject > Curve > Path; shape it with the Move gizmo on its points (Ctrl+E extends it).
2. Make a torus for a link; add an Array modifier with Fit Type: Fit Curve and the path as its Curve (drag the path
   from the Hierarchy onto the field), and a Curve modifier on the same path.

**Sculpting.** **Modeling Tools > Sculpt** (`sculpt on`) is ZBrush's workflow on the mesh under the pen: **brushes**
(Clay, Draw, Inflate, Smooth, Grab, Snake Hook, Crease, Flatten, Pinch) with Mirror symmetry, a lazy mouse, alpha images
and stroke types; **masks** (Ctrl paints, Ctrl+I inverts, Shift+Ctrl clears) that keep a brush off a region;
**polygroups** (one per island, by the mask, or grown from a face) and **hiding** (H / Alt+H) to work on a part alone.
Four ways to add resolution: **Dynamic Subdivision** (a Catmull-Clark preview the brush edits through: the base mesh stays
light), **DynaMesh** (the Sculpt section's Resolution and button: the shell retopologized evenly from its winding number,
two shapes merged into one skin), **Quad Remesh** (QuadriFlow: a clean quad mesh at a target face count, sharp edges and
boundaries kept, on a worker), and **Dyntopo** (Sculptris Pro: the mesh tessellated under the brush as it moves, finer where
the detail is). The pipeline order that keeps a model clean: *sculpt > remesh > unwrap > bake mesh maps > paint* - a remesh
after painting would throw the paint's UVs away.

**Use cases:** hard-surface props, architecture details, game-ready low poly with Subdivision Surface previews; organic
sculpts for characters and creatures, retopologized for games.

> Learn: *Meshes: Vertices, Edges, Faces*, *Edit Mode: Modeling Like Blender*, *Modifiers vs Components*,
> *Advanced Modeling Tools*, *Bevel, Bridge and Push Through*.

---

## 5. UV unwrapping

After Unwrap, Smart UV or Pack, the Adjust Last panel changes the margin (and Smart UV's angle). The UV editor's **Pan**
toggle makes a left drag pan, for a pen; two fingers pan too.

Layout > UV Unwrapping puts the **UV Editor** (Ctrl+9) beside the Scene view.

1. In Edit Mode, select edges where the mesh should be cut open and **Mark Seam** (or UV > Seams from Sharp Edges).
2. Select everything and press **U** to Unwrap (LSCM, as Blender's). Smart UV Project, cube, cylinder, sphere and view
   projections are in the UV menu too.
3. In the UV Editor move, rotate and scale islands with the gizmo; **Pack Islands** fits them in the square;
   the stretch overlay shows where a texture would distort.

**Example: a crate with a clean texture layout**
1. Create a Cube; Edit Mode, select all, UV > Cube Projection.
2. Set the UV Editor's background to UV Grid (Blender's test image) to check that the squares stay square.

**Use cases:** painted textures, decals, lightmap UVs (Generate Lightmap UVs does those for you when baking).

> Learn: *UV Mapping*.

---

## 6. Materials and textures

**Find a material.** Choose **Window > Materials > Online**, select a provider and search. Use **Inspect Files** where available to check native sizes and credit. Download saves a local copy. Select a mesh with UVs and choose **Assign to Selection** to change its first slot. Openverse downloads are individual images. See [providers, privacy and memory limits](guides/online-materials.md).

**GameObject > New Surface** gives the selected object a surface. A layer's menu (its button at the right of the
layer's row) applies a **Mask Preset**, clears the mask, groups the layer with the one below, and saves a Group as
a **smart material** (the shelf lists it). **Bake Mesh Maps...** and **Bake Textures...** open a dialog with the
size, the samples and Keep UVs. In Paint, **Bucket Fill** fills the group, island, material or object you click,
or a gradient; Brush Alpha, Grain and Stencil pick from the project's images; Save Palette writes the palette.

**Materials** are Unity-style, evaluating Blender's **Principled BSDF**: base colour, metallic, roughness, specular,
normal and emission, with tiling and offset, and surface types Opaque, Cutout, Transparent, Glass and Volume (Fog). The
**Materials** window shows every material as a sphere: drag one onto an object (the face under the mouse picks the
slot) or onto a face in Edit Mode. **Material assets** (`Assets/Materials/<name>.mat`) are shared by every object
that uses them, as in Unity.

**Procedural textures** (`Assets/Textures/<name>.ptex`): a stack of layers, like Blender's modifier stack:
generators (Brick, Wood Floor, Tiles, Voronoi, Noise...) and filters (Blur, Levels, Warp, Edge Wear...), each with a
blend mode. The **Textures** window makes and edits them; one texture gives albedo, normal, roughness and height
maps, and stays sharp at any distance with Live Shading. Its **Physical Size** is the metres one tile covers:
changing it re-tiles every material using the texture (Tiling = 1 / size), except one tiled by hand.

**New** lists the presets by theme (round 327): Basics, Architecture, Floors & Wood, Nature, Sky & Weather, Metal &
Fabric and Stone - the anime ones with their subject. Every pattern generator has a folded **Mapping** group, as Blender's
Mapping node: Map Offset U / V, Map Rotation and Map Scale U / V move, turn and repeat the pattern across the tile;
**Map Seamless** (on) keeps whole repeats and quarter turns so the tile still meets itself.

Blender's texture nodes as layers (round 328): **Perlin Noise** (Ken Perlin's gradient noise, with Turbulence), **Noise**
with Musgrave's types (fBm, Multifractal, Ridged, Hybrid, Hetero Terrain), **Voronoi**'s features (F1, F2, Smooth F1,
Distance to Edge, N-Sphere Radius) and distances (Euclidean, Manhattan, Chebyshev, Minkowski), **Wave** rings and
profiles, **Magic**, **White Noise** and **Gabor** - all repeating without a seam.

Blender's converters as filters (round 329): the **Color Ramp** is a gradient bar - click to add a stop, drag one to
move it, drag it off to remove it; Constant, Linear, Ease or B-Spline; from the height, the mask or the luminance.
**Map Range**, **Clamp** and **Math** (15 operations, with a value or another plane) work on one plane; **RGB Curves**
has a curve box per channel; **Separate Channel** puts the albedo's R, G, B, H, S or V into the mask. A layer's
**Blend** has Blender's Mix modes too (Darken... Linear Light, and Hue, Saturation, Color, Value in HSV).

A PBR material's folded **Principled: Subsurface, Sheen, Coat** group (round 330): Subsurface for skin, wax and leaves;
Sheen for cloth; Coat for lacquer and car paint; Anisotropic for brushed metal and hair (needs UVs). The CPU views, the
path tracers (CPU, GPU and OptiX) draw them; a GPU view with such a material is drawn on the CPU and says so.

**Working faster** (round 332): right-click a field's name > **Reset to Default**; Add Layer's search (type part of a
name: "noi", "ramp"); **Alt+click** a layer's name to see the stack up to it; a row says why a layer does nothing; a
texture tile says "not used" until a material uses it; the Materials window's **Of Type...** makes a material of a kind.

**Fog** (round 331): Surface Type **Volume (Fog)** makes a mesh's inside fog and hides its surface - a box around a
room, a sphere for a cloud. Its **Volume (Fog)** group has Blender's Principled Volume fields: Fog Density (1 dims what
is 1 m behind to about a third), Fog Color, Fog Anisotropy (0.5-0.8 for light shafts toward the sun), Fog Emission
(fire, a magic cloud) and Fog Density Noise for wisps. The presets Fog, Smoke and Mist start you off. The mesh must be
closed: an open one says so above the fields. F12 with Path Tracing draws it truly - scattered light, soft shadows,
shafts; the views show the fog's thickness only. GPU path tracing and the GPU views don't have it yet: such scenes go
to the CPU and say so.

**Blender's shader nodes in Blendity** (rounds 327-333). Blendity has no node canvas: each node is a texture layer, a
layer's option or a material field, in the order they are stacked.

| Blender node | In Blendity |
|---|---|
| Texture Coordinate (UV, Generated) | The material's Mapping: UV, Box (Triplanar), Generated (Object Bounds) |
| Mapping | Every pattern layer's folded Mapping group: Map Offset, Map Rotation, Map Scale, Seamless |
| Noise Texture (with 4.1's Musgrave types) | The Noise layer and its Type: Perlin fBm, Multifractal, Ridged, Hybrid Multifractal, Hetero Terrain |
| (Ken Perlin's noise) | The Perlin Noise layer: Detail, Roughness, Lacunarity, Distortion, Turbulence |
| Voronoi, Wave, Magic, White Noise, Gabor, Checker, Brick, Gradient Texture | The layers of those names (Voronoi's Feature and Distance, Wave's Bands / Rings and profiles) |
| Image Texture | The Image layer, or a material's Base Map |
| Sky Texture, Environment Texture | The Lighting window's Environment; the Sky Gradient layer for a texture |
| Mix Color | A layer's Blend: Normal, Multiply, Add, Screen, Overlay, Darken ... Linear Light, Hue, Saturation, Color, Value |
| RGB Curves, Invert, Hue / Saturation / Value, Bright / Contrast | The RGB Curves, Invert, Hue / Saturation and Levels layers |
| Color Ramp | The Color Ramp layer: stops on a bar, Constant / Linear / Ease / Cardinal |
| Map Range, Clamp, Math | The layers of those names, on a plane (height, roughness, metallic, mask, albedo) |
| Separate RGB / HSV | The Separate Channel layer, into the mask |
| Bump | A texture's Height, given as its normal (the Normal Map switch) |
| Normal Map | The material's Normal Map |
| Displacement | The Displace modifier on the mesh |
| Principled BSDF | The material: base, metallic, roughness, specular, emission, and the folded Subsurface, Sheen, Coat, Anisotropic |
| Glass BSDF, Transparent BSDF | Surface Type Glass, Transparent |
| Principled Volume, Volume Scatter / Absorption | Surface Type Volume (Fog) |
| Toon BSDF, Shader to RGB | Shading Model Toon |
| Mix Shader, Add Shader | Not yet (an axis material mixes three materials by slope) |
| Light Path, Attribute, Object Info, Geometry, Combine RGB | Not yet |

**Animating any property** (round 335): with a clip on the object's root (Animation window > the clip menu), right-click
any field's name in the Inspector > **Insert Keyframe** (or press I over it) - a light's intensity, a camera's focus, a
material slot's Base Color or Roughness, a modifier's amount; the object's Active through Add Property > Object. A
diamond after the name marks an animated field. Switches, lists and Active key as Constant (they switch, not fade).
A second component of a type (two Array modifiers) isn't keyable: a track names the first. **Record** keys whatever you change at the playhead. **Add Property** searches all of them. A material
shared by other objects changes on them too: give the object its own first (the slot's New Material).

**The 2D look - Camera Flatten** (round 334): Add Component > Rendering > Camera Flatten squashes the object's depth
toward the camera about a pivot, as Guilty Gear Xrd does: the near parts no longer swell, so the picture is the drawn
shape, and the shading stays as modelled (piloting a camera and the Draw tab's camera picture show it too, being
through a camera). Put it on a character's root and drag the head bone from the Hierarchy onto **Pivot Object** (or pick
it with the circle at the field's right - the character's own bones come first; any object works, an empty you move by
hand too) - `flatten preset anime` does that; Amount 0.5-0.7 is the usual range. The Scene view shows the true shape; the Game
view and renders the flattened one. A child with its own Camera Flatten (a separate face mesh) uses that. Below 0,
Amount stretches the depth instead - forced perspective, a punch swelling at the camera (round 343) - and Mode **Focal
Length** draws the object as if through a lens of its own (an 85 mm character before a 24 mm camera's background:
flatter; 12 mm: swelling) - the camera's lens is its Focal Length when physical, else its field of view on a 36 x 24 mm
frame; `flatten lens <mm>|off`.

**The 2D look - face normals** (task 0149, round 341): Rigging > **Anime Face Normals** gives a head a proxy - a ball
fitted to its Head group (else the mesh's top sixth) - and a Normal Transfer reading it, so the face shades like the
proxy and toon shadows fall as drawn shapes; **Anime Face Normals (Ellipsoid)** fits the head's width, height and depth
instead, for a tall, narrow anime head. `facenormals [sphere|ellipsoid]`.

**The 2D look - View Angle Shapes** (round 339): Add Component > Rendering > View Angle Shapes brings shape keys in by
the camera's angle, as a 2D artist corrects each view (a mouth slid to the side in profile, a chin shortened from
below). Each row: a shape key, Yaw (0 the reference's front, 90 its right) and Pitch (90 above), a Range at full
weight, a Falloff to fade out, a Weight, Mirror (the other side, on the _L / _R key). Drag the head bone onto Reference
so the angle follows the head. The Inspector's line shows the Game camera's angle and what the rows give there; Add Row
at the Game Camera's Angle starts a row from it. The Game view, Camera Preview and F12 show it, added to the key's own
weight; the Scene view keeps the model. `viewshape add <key> <yaw> <pitch> [range] [falloff] [weight] [mirror] |
remove <row> | ref <object>|none | list`.

**The 2D look - a lattice facing the camera** (round 342): a Lattice with **Align to Camera** turns to face the camera
in the Game view, Camera Preview and F12 - X the screen's right, Y its up - so its points shape the silhouette as the
camera sees it (a Lattice modifier on the mesh names it); out of the camera views it moves nothing, and the box's own
rotation doesn't count (its place and size do) - edit the points watching the Game view. Key its points for one shot's
correction.

**Axis materials** pick top, side and bottom materials by slope (grass on top, rock on the sides, snow up high)
without UVs. **Toon shading** and the **Outline** component give a cel-shaded look.

**Bake Textures** turns everything an object's materials do into plain images on new UVs, so other programs show what
Blendity renders.

**Bake Mesh Maps** (GameObject > Bake Mesh Maps...; `meshmaps [size] [samples]`) writes the mesh's own geometry as images in its UV
layout - world normal, position, curvature, ambient occlusion, thickness: Substance Painter's mesh maps - under
Assets/Textures/MeshMaps, on a worker while you keep working (Esc or `meshmaps cancel` stops it). The Mesh Renderer
records them; `meshmaps status` says whether the mesh has changed since. The layer stack's generators read them.

**A surface** (`surface new` on the selected object) is a texture in the object's own UV space whose layers write colour,
height, roughness, metallic and emission; each layer has a **mask that is a stack of effects** (the Textures window's Add
Effect: a Mesh Map through levels, Noise, Levels, Blur, an Anchor to another layer's mask), and `surface mask preset <layer>
edgewear|dirt|dust|metaledgewear|positiongradient|thickness` builds the usual ones from the baked mesh maps. A Group holds a
sub-stack. Editing a layer redoes only the layers above it inside the edited rectangle; a changed surface evaluates on a
worker while the views keep the last images.

**Paint Mode** (Modeling Tools > Paint; `paint on`) paints the surface's Paint layer on the model: what is under the brush's
disc and facing you takes the brush's colour, roughness, metallic, height and emission at once (the Paints boxes choose),
the far side and anything behind are left alone, the pen's eraser end erases, Mirror X / Y / Z paint the mirror. `paint
fill group|island|material|object` fills a part. A stroke is one undo step holding only the tiles it touched. The painted
images are saved beside the surface's texture when the project saves.

**Smart materials** are groups of layers with their masks saved as assets: the Textures window's shelf applies a built-in
(Worn Steel, Painted Metal, Rubber, Wood, Plastic, Concrete, Gold) on top of the surface, where its generators read this
object's mesh maps; `smat save <layer> <name>` keeps a group of your own under Assets/Materials/Smart and `smat apply
<name>` drops it onto another surface. `export textures gltf|unity|urp|hdrp|unreal|poiyomi|liltoon|separate <dir>` writes the surface as the
images a game engine reads, packed as it expects. `paint 2d on` paints on the Textures window's canvas instead of the
model; `paint stencil <image>` holds an image over the view that masks the brush.

**The hand-painted look.** The Paint section's Tip (Round, Flat turned to the drag, Bristle) and Mode (Paint, Smudge, Blend),
Wet (the brush carries the colour it went over), Jitter and `paint grain <image>` make the brush behave like paint; the palette
row keeps swatches and the picked one's shades. `paint bakelight` bakes the mesh maps' occlusion and a key light into a Multiply
layer to paint over (`paint bakegradient` the top-down value gradient), `paint gradient` lays one as paint. Set the material's
Shading Model to Hand-painted so every renderer shows the texture as painted (a rim and a painted highlight in the CPU raster;
glTF writes it unlit). Posterize, Edge Shade and Cavity are filters in the Textures window's Add Layer menu.

**Stylized environments.** Modeling Tools > Strokes paints geometry: a click on a surface adds a card (a quad facing you), a drag
with Ribbon a strip; set Normals to Canopy so a bush of cards shades as one round volume; `strokeobj canopyfill` fills a shell
round the centre, `strokeobj grass` drops blades onto the ground; give the material an alpha image for leaves. Modeling Tools >
Scatter places instances of a named object by density (`scatter Rock`, then dab; the eraser end removes; `scatter mask 1` keeps
them off a painted path; `scatter merge` joins them for export). The Lighting window's World has a Sun Disc, a Horizon Band and
Fog (near and far colours) that every renderer shows alike.

**Many at once.** The Materials, Textures and Project windows select like the Hierarchy: Ctrl+click, Shift+click a
range, Ctrl+A; Delete asks once for all of them (they go to the Recycle Bin / Trash).

**Example: a brick wall material**
1. Window > Textures > New > Bricks. Adjust the brick layer's fields; it already has an Edge Wear layer - raise it
   for worn corners.
2. Select the wall and press Assign to Selection: albedo, normal and roughness are set, with the tiling.

**Example: a terrain that paints itself**
1. Make a material, set Axis Mode: World; Axis Top: a grass material asset, Axis Side: rock, Axis Bottom: dirt.
2. Set Axis High to a snow material with High Start 30 (metres), and Axis Noise so the borders wander.

**Painting the surface** - the Substance Painter pipeline, in order. 1. **GameObject > Bake Mesh Maps...** (`meshmaps`, or the Textures window's **Bake All Maps**, which loads them too): the
normal, position, curvature, occlusion and thickness of the mesh baked into its UVs on a worker. 2. **A surface** (`surface
new`): a texture flagged as this object's, its layers reading those maps - **Fill** layers with a **mask stack** (a Mesh Map
through levels, Noise, Blur, Levels, an Anchor to another layer's mask) and the **smart masks** (edge wear, dirt, dust,
metal edge wear, position gradient, thickness), **Group** layers, metallic and emission channels; editing a layer redoes
only the layers above it inside the edited rectangle. 3. **Paint Mode** (Modeling Tools > Paint): a material brush paints
colour, roughness, metallic, height and emission by projection, the far side left alone, fills by polygroup / island /
material / object, a stroke one light undo step of the tiles it touched; `paint 2d on` paints on the Textures window's
canvas; `paint stencil` masks the brush with an image. 4. **Smart materials** (the Textures window's shelf: Worn Steel,
Painted Metal, Rubber, Wood, Plastic, Concrete, Gold; `smat save` keeps your own group) dropped onto any surface, their
generators reading *that* object's maps. 5. **Export** (`export textures gltf|unity|urp|hdrp|unreal|poiyomi|liltoon|separate <dir>`): the
texture set packed as the engine - or VRChat's Poiyomi or lilToon shader - reads it. A layer's menu has **Material ID Mask**
(one material slot's faces, from the ID map the bake writes) and the smart masks, Ground Dirt and Cavity among them.

**The hand-painted look.** When the light should live in the texture (Blizzard's and Riot's style): `paint bakelight` bakes
the maps' occlusion and a key light into a Multiply layer to paint over (`paint bakegradient` the top-down value gradient,
`paint gradient` lays one as paint); the Paint section's **Tip** (Flat turns with the drag, Bristle streaks), **Wet** mixing,
**Jitter** and `paint grain` make the brush behave like paint; Smudge pulls, Blend softens; the **palette** row keeps
swatches and shades; **Posterize**, **Edge Shade** and **Cavity** filters flatten and accent the stack; the material's
**Shading Model: Hand-painted** shows the texture as painted in every renderer (a rim and a painted highlight in the CPU
raster) and glTF writes it unlit.

**Use cases:** game assets with real PBR maps; architectural materials; stylised (toon, anime, manga) renders; hand-painted
textures for stylized games.

> Learn: *Materials and Textures*, *Assets, Scenes and Files*.

---

## 7. Lighting and rendering

**Update one room.** With Baked GI enabled and a contributing mesh, select a probe outside Play and choose **Refresh This Probe**. Save the scene after the capture finishes. For a mirror that follows the camera, see the [lighting guide](guides/lighting.md). Planar previews use the CPU and do not change the final render.

**Lights:** Directional, Point, Spot and Area, with an optional colour temperature in kelvin. **Aim at Point** turns a
light to shine at the surface you click.

**The views.** The Scene and Game views rasterize (deferred PBR with sun shadows and image-based lighting), so editing
stays fast. **F12** renders the active camera with either engine: rasterized with supersampling, or **path traced**
(Cycles-like, with Embree and OpenImageDenoise when Blender's libraries are present). The **Render** window (F11) has
resolution presets and saves PNG, JPEG, HDR or EXR. The path tracer runs on the **GPU** too (Render > Device: GPU
Compute, any Vulkan GPU; ray tracing hardware where there is some; CPU and GPUs together).

**The world:** a gradient, Blender's Hosek-Wilkie physical sky, an HDRI or a colour; view transforms Standard, Filmic,
ACES and (with OpenColorIO) AgX.

**Camera filters**, like Unity's post-processing stack: colour grading, lens effects, bloom, and looks such as the
**Retro Console** (PlayStation, N64, Saturn, DOS) and **Anime / Manga** (halftone, hatching, line art).

**More for renders.** The scene's **Active Camera** (Camera inspector, the Game view's camera menu) is what F12 and
the Game view use; **Render Camera Sequence** renders every camera marked In Sequence, each to its own image;
**Render Animation** (Ctrl+F12, or `renderanim [first last] [fps]`) renders every frame of the scene's sequence (or the
selected clip) as `Renders/<scene>_animation_<time>/0001.png...` and an H.264 MP4 next to them, encoded by the
FFmpeg built in (Blender's; a build without it runs an `ffmpeg` on the PATH or `renderanim ffmpeg <path>`);
**Film > Transparent** leaves the world out for a PNG or EXR with alpha; **Live Preview** re-renders a quick preview
as you edit.

### Baked, mixed and realtime light (the short version for a scene that doesn't lag)
1. **Static objects:** select everything that never moves and tick **MeshRenderer > Contribute GI**. Lightmap UVs are
   made for you.
2. **Lights:** set each light's **Mode**: *Baked* (everything baked; it shows only after baking), *Mixed* (bounces
   baked, direct light and shadows live - the usual choice for the sun) or *Realtime* (nothing baked).
3. **Bake:** Window > Lighting > **Generate Lighting**. A baked lightmap costs about 1 ms on a 1080p frame.
4. **Moving objects** take their bounced light from a **Probe Volume** component (add one and bake again).
5. **Auto Generate** bakes again a second after you stop editing; the status bar says "Lighting out of date" until it
   does. The bake is saved next to the scene.

**Lighting Updates: Manual** (the default) keeps bounced light as last computed while you drag things; press **Update
Lighting** (Ctrl+Shift+L) to refresh it. **Preview Lighting** shows a rough bake half a second after you stop.
**Realtime GI** (voxel global illumination, Thiedemann et al. 2011) shows bounced light while you're still arranging,
with nothing to bake; it only works for what the bake doesn't hold (the Lighting window's "Live GI:" line says
which case applies), and on a Vulkan GPU it runs 4 to 8 times faster. Set **Render > Device** to GPU Compute and
Generate Lighting bakes on the GPU too.

| Setting | What it does | When to change it |
|---|---|---|
| Lightmap Resolution | Texels per metre (Unity's default is 40) | Lower for big scenes, higher for sharp contact shadows |
| Indirect Samples | Rays per texel | Raise if lightmaps look noisy |
| Directional Mode | Directional keeps each texel's light direction, so normal maps catch baked light (Unity's default) | Non-Directional to halve the lightmaps' memory when nothing is bumpy |
| Bounces | How many times light bounces | 2 usually; 3 or 4 for interiors |
| GI Resolution | Half or Quarter of the screen, for objects without a realtime lightmap | Half for a cleaner Scene view |
| Realtime Resolution | Realtime lightmaps' texels per metre (2, as Unity) | Higher for small rooms; 0 traces everything per pixel |
| Indirect Intensity | Scales the baked bounce | Artistic control |
| GI Device | Where realtime GI gathers: Auto, CPU or GPU | CPU only to compare |
| Voxel Resolution | 64, 128 or 256 voxels across the scene | Higher for small detail in big scenes |
| Probe Min / Max Spacing | Probe density near geometry / in open space | Lower min spacing for small rooms |

**Example: a sunlit room that bakes**
1. Tick Contribute GI on the walls, floor and furniture. Set the sun's Mode to Mixed.
2. Window > Lighting > Generate Lighting. Add a Probe Volume (Global) and bake again for the character walking through.

**Example: a PS1-style render**
1. Select the camera, Add Component > Camera Filters, Add Filter > Retro Console, Console: PlayStation (PS1).
2. F12: the wobbling vertices, affine textures and dithered colour show in the path-traced render too.

**Developing a render.** Window > Editing (or the Editing layout) develops a render or an image the way Lightroom does:
a stack of adjustments - Exposure, Contrast, Highlights / Shadows, white balance, a Tone Curve, HSL, Clarity, Dehaze,
Sharpen, Noise Reduction, Vignette, Crop - each limited by a mask if you like (a gradient, a tone or colour range, a
brush), applied in linear light and never written into the source: Save keeps the stack beside the image, Export writes
the result. Use as Camera Look gives the camera the same look live; Apply to Texture puts an edit on a texture.

**Example: develop the last render**
1. F12, then in the Editing tab press Render; Preset > Film.
2. Add Adjustment > Exposure, Add Mask > Radial Gradient over the subject, raise Exposure; Export....

**Use cases:** product shots and turntables (path traced); game levels with baked light; stylised and retro looks.

> Learn: *How This Editor Renders*, *Lights and Materials*, *Render Engines*, *Light, Sky and Tone Mapping*,
> *Baked and Realtime Lighting*, *Rendering on the GPU*, *Editing: Develop a Render*.

---

## 8. Rigging and skinning

**Skeletons.** Bones are GameObjects with a Bone component under a root with an Armature. A mesh follows them through
its **Armature (Skin)** modifier: each vertex moves with the bones its vertex groups are named after. Everything for
characters is in the **Rigging** window (Window > Rigging): Skeleton, Skin, Transfer Weights, Vertex Groups, Weight
Paint, Auto-Rig, IK.

**Automatic weights by inpainting** (Epic's *Robust Skin Weights Transfer via Weight Inpainting*, 2023): **Bind:
Automatic Weights** gives each vertex that's clearly nearest one bone, and that the bone can see, to that bone; the
rest get the smoothest weights that agree with them. Nothing bleeds across a gap (a hand hanging by a thigh takes no
leg weight). **Bind: Envelope** is the quick distance-only binding. Large meshes solve in the background with a
progress bar.

**Weights onto clothing.** Rigging > Transfer Weights: drag the rigged body onto **From** and press Transfer Weights.
Close matches that face the same way copy the body's weights; everything else (a loose sleeve's end, a collar) is
inpainted. Paint an **InpaintMask** vertex group to force places to be inpainted.

**Weight Paint** fixes weights by hand: Add, Subtract, Draw and Blur brushes, falloff, Mirror X, Front Faces Only.
Select a bone while painting to paint its group.

**IK.** Add IK to Bone (on a shin or forearm) makes a target and a pole; move the target and the limb follows.
GameObject > Rig > Humanoid / Quadruped makes a whole skeleton with IK; Auto IK finds the limbs of an imported Mixamo,
Unity or Rigify skeleton by name.

**Auto-Rig with markers** (Mixamo's way, for people and four-legged animals): select the mesh, Rigging > Auto-Rig >
Humanoid or Quadruped. Click the markers the diagram asks for (chin, wrists, elbows, knees, groin; for an animal its
nose, skull, withers, hips, tail and legs) - each lands inside the body, and Symmetry mirrors left and right - then
**Build Rig**: the skeleton, IK on every limb, and the inpainted weights.

**Imported characters.** Rigged FBX and glTF files import with their bones, weights and skin. A file saved mid-pose
keeps its pose, with each bone resting at its bind pose, so Reset Pose gives the shape it was modelled in.

**Example: rig a character in five minutes**
1. Import or model the character standing in a T- or A-pose, facing +Z (Unity's forward).
2. Select it; Rigging > Auto-Rig > Humanoid. Click the chin, the left wrist, the left elbow, the left knee and the
   groin (Symmetry places the right side).
3. Build Rig. Select a hand's IK target (LeftHandIK) and move it: the arm follows, the mesh with it.
4. Fix any weight with Weight Paint (select the bone to paint its group).

**Example: dress the character**
1. Model or import a shirt round the rigged body.
2. Select the shirt; Rigging > Transfer Weights; drag the body onto From; Transfer Weights. The shirt gets the body's
   skeleton and follows its pose.

**Shaping bones and controls:** select a bone and drag its blue tail handle to aim and stretch it (Shift+drag the
orange head); the bones below keep their places. Ctrl+E (E with Blender's keys) extrudes a new bone from the tip: move
the mouse, click to keep it. IK targets are boxes and poles diamonds, coloured by side (left blue, right red, middle
yellow); Rigging > FK Controls puts circles on bones to turn them by. Remove IK and Remove FK Controls take them away.
A character made with GameObject > Armature or the auto-rig lives under one root ("Robot Rig"), as Unity imports one.

**Spring Bones** (Rigging window, with a bone selected; or on an imported character automatically by the bones'
names) make hair, ears, tails and cloth strips swing after the animation: Stiffness pulls a chain back to its pose,
Damping settles it, Gravity hangs it, Radius and Collide keep it outside the body's bones, whose capsules are as wide
as the skin each bone moves. Bend holds each bone's animated angle to the one before it (a curl keeps its shape),
Root To Tip frees the tips while the root follows, Separate keeps a chain apart from the others (a ponytail's
strands), and a Wind component (Add Component > Scripts: strength in m/s along the object's forward or away from it,
turbulence, gusts) blows every chain by its own Wind. Bake writes the swing into a clip, the same twice.

**Use cases:** game characters and creatures; posed renders; clothing and armour for an existing rig.

> Learn: *Modifiers vs Components > Vertex groups, Weight painting, Bones and skins, Automatic weights by inpainting,
> Weights onto clothing, Auto-rig with markers, Inverse kinematics, The Rigging window*.

---

## 9. Animation

**Try a walk and a wave.** Choose **Motion Library** in Animation. Preview Walking Loop and Friendly Wave on the same character and save separate clips. Put each clip on its own Sequencer track with the same **Object**. Select the wave and choose **Motion Layer > Upper Body** to keep the walk underneath. See [motion preview, masks and baking](guides/motion-library.md).

**Puppet Posing.** Turn on AutoPosing (the Animation window) and the selected character's hands, feet, head and hips
get controls in the Scene view - rings round the wrists, boxes under the feet, a ring above the head and one round the
hips (left blue, right red, the middle yellow; the Armature's Puppet Control Size sizes them), shown with just the mesh
selected: drag one and the body follows - with the AI download's pose prior, as motion capture would put a body there;
the planted feet stay. A click selects a control's bone (no gizmo over it), a double-click pins it; while AutoPosing a click on a bone keeps the
selection (no gizmo on it), Ctrl+click picks the bone (round 346). The **Puppet** menu holds Reach (how
far each side a pose edit fades in), Motion Trails (drag a key dot to pose that frame, Alt-drag it to move the key in
time), Onion Skin, the Zoetrope (seven frames side by side, each poseable), Motion Check (sliding feet, pops and
shaking, each with a Fix), the Smooth Brush (drag over the dope sheet) and Lock in Place. Any humanoid rig works -
Mixamo, the UE5 mannequin, Character Creator, Daz, VRoid, Biped, Rigify - in a T or an A pose; a rig with FK controls
is keyed on them.

Ctrl+wheel (or the wheel over the ruler) and a pinch zoom the time about the pointer; Shift+wheel, two fingers or the
middle button pan it; Home or **Fit** shows the whole clip.

Window > **Animation** is Unity's Animation window, a dopesheet (the Animation layout puts it along the bottom).

1. Select the object (a character's root, a door) and press **Create**: it gets an **Animation** component and a clip,
   `Assets/Animations/<name>.anim`.
2. Turn on **Record** (the red dot). Move the playhead along the ruler and pose things with the gizmo or the
   Inspector: every change becomes a key at the playhead.
3. Press play in the window (or turn on **Preview** and scrub) to see it; turning Preview off puts the scene back.
4. In Play (Ctrl+P) the Animation component plays the clip: Loop, Once, Ping Pong or Clamp Forever, at any Speed.

**Keys:** click to select, Shift+click or drag a box for several, drag selected keys sideways to retime them
(clicking or dragging the ruler moves the playhead), Delete, Ctrl+C /
Ctrl+V at the playhead, double-click a row to add one, right-click for the interpolation: **Auto** (smooth without
overshooting, Unity's Clamped Auto), **Linear** or **Constant**. **Add Property** animates any number of a component
too (a light's Intensity, a camera's field of view).

**Curves:** the window's **Curves** button (beside Dopesheet) shows how each value travels between keys: a line per
number, x red, y green, z blue. Click track names to choose the curves (Ctrl+click for several), **F** frames them,
the wheel zooms the values. Drag a key up or down to change its value, sideways to retime it (Shift: one direction
only). A selected key shows its **tangent handles**; dragging one makes the key **Free Smooth** (one slope both
sides). Right-click a key for **Broken** (each side its own slope: a bounce), **Flat** (an ease in and out) or
**Clamped Auto** (worked out from the neighbours). Double-click a curve to add a key without changing its shape.

A clip names objects by their path below the animated root ("Hips/Spine"), so it plays on any character with the
same bone names. IK runs after the clip, so animating the IK targets is enough for arms and legs.

**Example: a door that swings open**
1. Select the door's hinge object; Animation window > Create.
2. Record on, frame 0: key the closed rotation (Add Property > <hinge> : Rotation).
3. Frame 60: rotate it 90 degrees round Y. Right-click the keys > Auto for an eased swing.
4. On the Animation component set Wrap: Once.

**Example: a walk cycle for an auto-rigged character**
1. Select the rig's root, Create a clip. Record on.
2. At frames 0, 15, 30, 45 move the FootIK and HandIK targets into the contact, passing, contact and passing poses;
   at 60 copy frame 0 (select its keys, Ctrl+C, playhead to 60, Ctrl+V) so it loops.

**Example: a ball that bounces**
1. Key the ball's Position y at 2 on frame 0, 0 on frame 15, 2 on frame 30.
2. Curves view, click the Position.y track. Right-click the key on frame 15 > Broken.
3. Drag its left handle steeply down and its right handle steeply up: the ball now hits the floor hard and leaves it
   fast, instead of easing in.
4. Right-click the top keys > Flat for a hang at the top.

**Use cases:** props and doors; character cycles; light and camera animation for renders; shaping ease-in and
ease-out, bounces and overshoots in the Curves view.

**Sequencing clips (instead of a state machine):** Window > **Sequencer** is a Premiere-style timeline for clips.
Press **Create** (the scene gets a `.seq`), and drag `.anim` clips from the Project window onto its tracks: each bar is
a clip **and the object it plays on** (the selected character, or one dragged onto the bar's Object field), so one
timeline animates a whole scene. Drag a bar to move it, its ends to trim it; set Speed, In and Out below the tracks.
Bars overlapping on one track **crossfade**; a bar on a higher track wins for what it animates. **Triggers** (key,
clip, blend seconds) jump to a clip in Play, blending from the pose of the moment; from the console, `seq jump <clip>`.

**Example: walk, then run on a key**
1. Make two clips on the character, Walk and Run (Animation window > Create New Clip...).
2. Sequencer > Create; drag Walk onto Track 1 at frame 0, Run onto Track 1 at frame 100.
3. Drag Run left until it overlaps Walk's last 20 frames: the cross shows the crossfade.
4. Add Trigger: key R, clip Run, blend 0.3. In Play, pressing R goes straight into the run from wherever the walk is.

> Learn: *Modifiers vs Components > Keyframes and the dopesheet*, *Modifiers vs Components > Curves and tangents*,
> *Modifiers vs Components > Sequencing clips*, *Play Mode and the Game Loop*.

---

## 10. Files: import and export

**Keep a doorway open.** Select a static mesh outside Play and Edit Mode. If setup is hidden, choose **Inspector > Add Component > Auto Colliders**. Opening setup assigns no collider. Choose **Preview Colliders** for a basic preview. Check that the red outlines leave room to pass. In the advanced **Collision only** preview, green outlines mark trigger volumes. Adjust individual parts before applying the compound. Enable **Apply Modifiers** when exporting a fit made on modified geometry. Older Live Link receivers may show no collision. Test passage in the destination engine before shipping.

For one eligible mesh, **Auto Fit Collision** applies the chosen fit immediately. For several meshes, choose **Preview Selected Objects**. Review the results and check the ready rows you want. Choose **Apply Checked Objects** to save those fits or **Cancel Batch** to discard the preview.

**Show Preview** hides pending shapes without losing edits. Play requires an enabled collider component. Choose **Add Box Collider** for a simple shape or apply a compound preview. **Collision Enabled** turns the saved collider off or on and supports Undo. To remove it, choose **Remove Component** from the component header menu.

### Advanced Auto Colliders (1.2.3 supplement)

Press **F1** and open **Modifiers vs Components > Keep a doorway open**. For a first test, use a new scratch scene outside Play and Edit Mode. Press **Ctrl+K**, search for **Console** and open it. Run `create Cube`, select only that cube and run `position 10 0 0`. Frame the selection.

1. If setup is hidden, choose **Inspector > Add Component > Auto Colliders**. In **Advanced Preview**, choose **Props**. Use zero padding, avatar radius 0.30 m and height 1.80 m. Choose **Generate Preview**. When the parts appear, set **Preview** to **Collision only** and leave **Trigger (overlap only)** off.
2. Open **Route clearance**. Set **Start feet** to `7 0 0` and **End feet** to `13 0 0` in world metres. Choose **Check Supported Segment**. Expect **Blocked** through the cube. Set both Z values to 4 and check again. Expect **Clear** beside it.
3. Choose **Apply Pending Parts** on the object you want to keep. If you see **Stale preview. Generate again.**, generate and inspect a fresh preview before applying. To test Undo, undo once, check the previous state and then regenerate and apply again. Save, reopen, reselect the cube and use **Check Applied Geometry**. If Jolt skips an enabled advanced compound, refit it or correct the Rigidbody and preset. Do not rely on triangle fallback. The dependency-free simulator ignores advanced contacts.

On a fresh mesh, **Automatic refit preview** in **Advanced Preview** can refresh a pending fit after a geometry change. For a Basic fit, return to **Preview Colliders**. For a saved compound created in **Advanced Preview**, choose **Collision updates** there. **Adaptive** waits for the edit to finish. **Continuous** can start a preview during editing. With **Manual**, choose **Regenerate** after editing. Review the new preview and choose **Apply Pending Parts** to update the saved shapes.

Try **Architecture** on a doorway or **Stairs** on a flight with a landing. Under **Stair shape**, **Automatic** tries a ramp first. Choose **Ramp** for a slope or **Individual Steps** for treads. **Hybrid** uses one shared shape for players and props because separate filters are unavailable. For **Mesh** on a static stair, choose **Use Mesh Collider** to apply triangles directly and skip the preview.

For a compound preview, check both sides of the opening and each turn. Only the pending object's shapes count. A floor in that fit counts as an obstacle. Try a diagnostic line 0.03 m above a level floor to clear the 0.02 m reserve. This raises the head too. Check actual support and headroom in Play.

Test movement again in the receiving engine. A queued Live Link update has no acknowledgement. Blender stores metadata only. See the [Auto Colliders walkthrough](guides/auto-colliders.md) for scene commands, repairs, file export restrictions and bridge capabilities.

### Live Link and file formats

**Live Link** sends the scene to Blender, Unity, Godot or Unreal as you work. It starts with Blendity (Preferences >
Live Link) and writes where it listens, so a bridge connects by itself - and again after you restart Blendity. To put a
bridge in: Window > Live Link > Install a Bridge > Blender (found and enabled for you), or Unity / Godot / Unreal
Project... and pick the project's folder. The window lists who is connected. `tools/package_bridges.py` makes the
packages to install by hand (docs/LIVELINK.md, bridges/*/README.md).

**glTF (.glb / .gltf) and FBX carry a rig** (FBX since round 352): a mesh with a Skin modifier exports at rest with
its armature as joints (FBX: LimbNodes, a Skin with a Cluster a bone, the bind pose), four weights a vertex and its rig's
clip sampled per frame (Armatures and Animation, on by default); Unity, Unreal and Blender import a character that
still moves - in FBX every mesh on one armature (a body, its hair, its clothes) sharing its skeleton, an Outline's line
skinned with it, the modifiers but the Skin applied. The other formats, and these with Armatures and Animation off, write
the mesh as posed.

**Textures go with the file** (round 353): procedural, painted and generated (UV Grid, Color Grid) maps are written as
PNGs beside it - embedded in a .glb, referenced by FBX and OBJ - the emission map included. **Lightmap UVs** (glTF,
FBX; `export glb lightmap <path>`) adds a second UV set laid out for lightmaps, which Unity, Godot and Unreal bake
onto. Generated images go as Blendity_UV_Grid.png and Blendity_Color_Grid.png. An export asked for while a Quad
Remesh, a skin bind, mesh maps or a surface still works on what it writes **waits** for it (round 354; the tray shows it,
Export Now writes at once, Cancel drops it). **Shape keys** (round 351) go out as glTF morph targets and FBX blend shapes, by name with their weights -
visemes, blinks and expressions reach Unity, VRChat and Unreal - with the mesh at rest when its rig goes too; a
modifier that changes the mesh's shape (a Subdivision Surface, or a Skin whose rig isn't exported) leaves them out and
the log says why. Normal-only modifiers (Anime Face Normals' transfer, Smooth Normals) keep them, and an Outline's
shell carries them. A relative export path is the project's.

**Import** (File > Import Model, or drop files on the window): OBJ + MTL, FBX, glTF, STL, PLY and USD text; their
materials and textures come along, and rigged files come with their skeletons and skins. The model is shown first in
the Import Preview (Preferences > Import turns it off): its shading switchable before anything is written - As
Imported, PBR, or a toon style over the file's materials - and an Outline switch; Import writes it, Cancel nothing.
The console's `import <file> [asis|pbr|classic|guiltygear|soft|painterly|manga]` imports at once with that shading.

**Export** (File > Export): every mesh format Blender 5.2 exports - OBJ, FBX (binary or ASCII), glTF (.glb or
.gltf), STL, PLY, USD - with Blender's options (Selected Only, Apply Modifiers, Scale, Up Axis, Triangulate...).
**Bake Textures** on export turns procedural materials into images other programs understand. Every format was
checked both ways against Blender 5.2.

**The project.** The Project window is `Assets`: nested folders, drag to move, F2 to rename, Delete to the Recycle Bin
/ Trash. References to a moved or renamed material, texture or clip keep working. Scenes are text files
(`.scene`).

> Learn: *Assets, Scenes and Files*, *Coordinate Systems and Handedness*,
> *Modifiers vs Components > Keep a doorway open*.

**Shared projects** (File > Collaboration). Host or join a shared project, work in the same scene or choose
another published scene, and keep a local revision history for offline edits. You can share notes, attachments,
object labels, and scene pins. See the [collaboration guide](guides/collaboration.md).

**Version control** (Window > Version Control). Inspect and commit project files, switch branches and sync
history. **File > Clone from GitHub** opens a copy in a folder you choose. When Git reports a scene conflict,
compare the whole file versions and preserve any copy you still need. Git history and the shared session
history are separate. See the [Version Control guide](guides/version-control.md) for Git, GitHub CLI and
repository setup.

**Updates** (Help > Check for Updates, Help > Version History; Preferences > Updates): once a day, when online,
Blendity looks for a newer release (the 0.x ones before 1.0.0 were called pre-releases; with Preferences > Updates' previews
on, also preview builds of single pull requests) and shows what it brings with **Install** / **Not now** / **Skip this one**. Installs are checked against the release's SHA-256
list. Version History installs any build, older ones too (the one before a certain change). Console: `update check`,
`update history`, `update install <tag>`.

**With or without Blender's libraries** (Preferences > Libraries): an install holds Blendity (its own code only, always
starts) and Blendity-full (with Blender's libraries). Blendity hands over to the full one when its libraries load and
**Use Blender's libraries** is on; otherwise it runs itself - offline, with a library missing or damaged, or by your
choice (`--no-libs` once). When the libraries are missing and Blendity is online it offers to download them for this
build (**Download** / **Not now** / **Never ask**). The Windows installer's "Blendity only" type leaves them out.

---

## 11. Performance and the minimum machine

**A performance budget** (round 355): the Profiler's Budget section ranks the selection (or the scene) against VRChat PC or Quest's Avatar Performance Ranks - triangles, meshes, material slots, bones, spring chains, texture memory, lights - each row coloured by its rank, with Decimate to Good for the triangles; `budget pc|quest` lists them, and every export says the file's rank.

**The Avatar window** (round 356, after the CATS Blender plugin): Create Visemes makes the 15 `vrc.v_*` shape keys VRChat's lip sync needs from three you sculpt (AA, OH, CH); the checklist below says whether the avatar has Unity's 15 Humanoid bones under Unity's names, a T or A pose, a height of 0.5-5 m, its root at the origin, faces +Z, has its visemes and eye bones, and its VRChat PC rank - each item with a Fix where one exists. Console: `visemes [AA OH CH]`, `avatar check`, `avatar fix <n>`. Humanoid Rig with a mesh selected fits the skeleton to it.

**Fix Model** (round 357, the Avatar window's first button, as the CATS plugin's): in one Undo step the Humanoid bones get Unity's names (MMD's Japanese translated, Mixamo's prefix dropped), a bone between two of them is merged into the one above with its weights, bones that move nothing, IK and empty vertex groups go, the avatar's meshes become one Body keeping every shape key, and slots of one material become one; clips' tracks follow their bones. Options: Keep Twist Bones, Remove Zero-Weight Bones, Remove Constraints, Join Meshes, Combine Materials. Console: `avatar fixmodel`.

**Model Options and Pose and Shape** (round 358, the Avatar window under Fix Model, as the CATS plugin's): Merge Weights, Delete Zero Weight Bones, Join Meshes, Separate by Material / Loose Parts / Shape Keys, Remove Doubles, Apply Transforms, Recalculate / Flip Normals, Connect Bones; Pose to Shape Key, Apply as Rest Pose (the meshes take the pose, their shape keys carried), Apply Shape Key as Basis (a '- Reverted' key takes it back), Sort Shape Keys (VRChat's order), T-Pose and A-Pose. Console: `avatar mergeweights|zeroweight|join|separate <material|loose|shapekeys>|removedoubles|applytransforms|normals [flip]|connect|posekey <name>|applyrest|basis <key>|sortkeys|tpose|apose`.

**Decimation, Bone Root and Bone Merging** (round 359, the Avatar window, as the CATS plugin's): Decimation cuts the avatar to a triangle count with a Decimate modifier on each mesh its mode allows - Smart every mesh (keys kept), Safe meshes without keys, Half meshes under 4 keys, Full every mesh (keys dropped) - Exclude naming meshes never cut; Bone Root groups spring chains that share a parent and a name under a RootBone_ bone (one PhysBone in VRChat, counted so by the budget); Bone Merging merges a share of each chain's bones into their parents. Console: `avatar decimate [smart|safe|half|full] [triangles] [names]`, `avatar boneroot`, `avatar mergebones <percent>`.

**Eye Tracking and the Texture Atlas** (round 360, the Avatar window, as the CATS plugin's): Set Up Eyes finds the eyes (a vertex group or a mesh named for an eye), puts LeftEye and RightEye bones under the head at their middles, makes the eyes follow them, and splits a Blink key (and LowerLid) into vrc.blink_left / right; Eye Movement and Eye Blinking choose which; the Test buttons turn and shut the eyes, Reset puts them back. Make Atlas bakes each of the avatar's meshes into one texture set, one material and one slot. Console: `avatar eyes`, `avatar eyetest <yaw> <pitch> <blink>|reset`, `avatar atlas [size]`.

**Merge Armatures, Attach Mesh, Translate, Export** (round 361, the Avatar window, as the CATS plugin's): Merge Armatures takes a hair or outfit armature into the avatar's by its bones' names (its meshes skinned to the avatar); Attach Mesh gives the selected prop wholly to one bone; Translate renames Japanese shape keys and materials from MMD's common names; Export for VRChat writes FBX for Unity (Y up, metres, skeleton, skin, shape keys), saying the checklist and PC rank first. Console: `avatar mergearmature <name>`, `avatar attach <bone>`, `avatar translate`, `avatar export [path]`.

**Colliders and Mark Static** (round 362, the VRChat world kit): the Collider component gives an object its physics shape apart from its mesh - Box, Sphere, Capsule, Convex (the hull) or Mesh (still objects) - with Fit to Mesh; it is drawn as a green wire, used by Play's physics, and exported as its own mesh named for the engine (Export > Colliders: Unity `<name>_Collider` or `_MeshCollider`, made MeshColliders by the Unity bridge's import postprocessor; Unreal `UCX_<name>_00` for its FBX import; Godot `<name>-convcolonly`, or `-colonly` for a Mesh; `export ... colliders=unity|unreal|godot`). Generate Lighting with no Contribute GI object refuses and offers Mark Static Meshes (`lighting markstatic`).

**LOD Groups** (round 363): the LOD Group component (Add Component > Rendering), as Unity's - up to four levels, LOD0 the mesh and each next one a Decimate of it at its Triangles share, shown while the object's height on screen is at least its Screen Height (Cull Below Last hides it below the last); the Game view switches them; exports write `<name>_LOD0.._LODn` (Export > LOD Levels), which Unity's model import makes an LOD Group. The levels need meshoptimizer (Blender's libraries); a skinned or keyed object is drawn whole in the Game view.

**Cards and camera cuts** (round 364, the Sequencer): an image or a paper dropped onto a lane is a card - held full-frame over the Game view (letterboxed) and over Render Animation's frames for its bar's length; a camera cut switches the scene's camera for its length, in Play and in Preview (the camera given back when Preview ends); the topmost track's card or cut wins. Console: `seq image|paper <file> <track> <start> [frames]`, `seq cut <camera> <track> <start> [frames]`.

**Sound** (round 365, the Sequencer): a WAV dropped onto a lane is a sound bar as long as the recording, played through the default device in step with the Preview's playhead and Play's Sequencer; trim its ends, set its Volume. Render Animation writes sound.wav beside the frames and puts the sound into the MP4. Console: `seq sound <file.wav> <track> <start> [frames]`, `seq volume <bar> <v>`. Linux plays through PulseAudio (libpulse-simple) when it's installed; macOS doesn't play sound yet (the render still has it).

**Footage, keys and edits** (round 391, the Sequencer):
- **A video** (.mp4, .mov, .mkv, .webm, .avi) dropped onto a lane is footage, as long as the file (`seq video <file> <track> <start>`); it needs FFmpeg, which Blender's libraries bring.
- **Keys:** `seq key <bar> opacity|x|y|scale|rotation <frame> <value>` (frames from the bar's start) fades, moves, scales or turns a card over the render; `seq unkey` takes them off.
- **Add Edit** (Alt+B) cuts every bar under the playhead; **Ripple Delete** (Shift+Delete) removes the bar and closes the gap.
- **Export:** the Render window's preset - H.264 (MP4), ProRes 422 (MOV) to edit further, or VRChat (MP4, at most 1080p, streamable); `renderanim preset h264|prores|vrchat`.

**No MP4?** (round 366): the dependency-free build has no video maker of its own. Render Animation's finish message offers Blender's libraries for this build (Get Blender's Libraries..., `update libs`; or Use Blender's Libraries, `update libson`, when they were turned off), and an ffmpeg program on the PATH or set in Preferences works too. The build with the libraries makes the MP4 itself.

**Objects and the console** (round 367): create makes a Capsule too, refuses a kind it doesn't know, and names a second object as Unity does ("Sphere (1)"); a new Camera is placed at the view, looking its way; Join keeps the last mesh selected when the active object isn't one. Console: `save [path]`, `open <path>`, `new`, `rotate <x y z>`, `scale <s | x y z>`, `set Transform.Position|Rotation|Scale <x y z>`, `saverender [path]`, `ui scale <s>` (was `scale`), and `help` lists every command.

**Sculpting with a pen** (round 368): the pen's eraser end inverts the brush (as Alt) and takes a mask away; with Use Tilt on (off at first; `sculpt tilt on|off [strength]`), the pen's lean turns Clay Buildup's, Flatten's and Scrape's plane by its angle times Tilt Strength (at most 60 degrees, mirrored with symmetry) and turns the alpha; the Pressure Curve (Sculpt's and Paint's brush settings, shared, kept in Preferences) maps pressure; E switches Carve in Sculpt under the Adobe keymap.

**Unity packages** (round 369): File > Import Unity Package..., a dropped .unitypackage, or `import <file>.unitypackage` unpacks it into Assets/Imported/<package>/ with Unity's folders, on a worker (the job tray shows it, with Cancel). Models and textures are then project files like any other; scripts, shaders, prefabs, scenes and materials are kept as they are; each asset's GUID is in the folder's .unity-guids. A path in the package that would leave its folder is left out and named in the Console.

**Unity prefabs and scenes** (round 370): `import <file>.prefab` or `<file>.unity` (or a drop) brings the file's objects in under one root named for it: hierarchy, transforms, meshes (by GUID; an FBX's part by its .meta's fileID; Unity's built-in meshes), lights, cameras, Box / Sphere / Capsule / Mesh Colliders, and nested prefabs with their transform, name and active overrides. Other overrides stay Unity's. Every other component - scripts, Udon, VRChat's - is an Engine Component with its data as Unity wrote it. One Undo step.

**Unity materials and VRChat** (round 371): a Unity .mat loads as a Blendity material by its shader - Standard and URP Lit / Unlit as PBR, lilToon / Poiyomi / MToon / UTS2 as Toon with their shade and outline (the outline on the objects), others by their main texture and colour (said). Unity's file is never written over. VRChat's PhysBones leave their settings as spring bones on their roots (moving once the skin's bones are bound - not yet by an import); the PhysBone, Avatar Descriptor, PhysBone Collider, Scene Descriptor and Udon Behaviour stay as named Engine Components.

**Unity scenes as Unity shows them** (round 395): `open <file>.unity`, File > Open (Unity Scene) or a drop opens a Unity scene as the scene - a new one, no starter objects, its objects at the top, its ambient (Flat, Trilight) and fog (exponential as linear reaching 95% at the same distance), framed; asked first when the scene has unsaved changes. `import <file>.unity` still adds one to the current scene, and both find a path relative to the project or Assets. Prefab overrides are applied where Blendity holds the field: a renderer's materials (`m_Materials.Array.data[n]`), switch, shadows and lightmap scale; a light's switch, colour, intensity, range, spot angles and mode; a GameObject's name, active state and static flags (Contribute GI); transforms. A model's parts are named by the numbers Unity gave them on import: Blendity knows its meshes and materials (a hash of their names), its root and a legacy .meta's table; for the rest the import says how many overrides wait, and `unity modelids [all] [wait]` (its Fix, "Number Parts with Unity") runs the installed Unity (Unity Hub's, or `BLENDITY_UNITY`) in the background once and writes `Assets/.unity-model-ids`; import the scene again. A model with one renderer needs no numbers. Silent's Filamented reads as PBR: Metallic as Standard, Roughness with `_Glossiness` the roughness and its map, Specular's colour as a metal estimate, Cloth's as the sheen; the occlusion map isn't carried (said). Baked lightmaps, probes and a skybox ambient stay Unity's.

**VRChat's real SDK** (round 396): Live Link sets an avatar up on the object that holds both the armature and its skinned meshes; with no such object it says so and sets none up (VRChat's avatar is what its root holds). In a project with VRChat's SDK the bridge adds an Animator to the avatar root and a pipeline manager beside each descriptor, and its own BlendityLink and BlendityPart components are VRChat editor-only components, dropped from builds. The Budget's bones are the transforms the skinned meshes name - each skin's armature and everything under it, once (a hair rig inside the body's counts once; an armature nothing is skinned to counts none), as VRChat counts them. A project synced before round 396 may keep an Avatar Descriptor on the armature itself: remove it (and its Animator) once the rig and its meshes are under one root. `bridges/unity/run_sdk_tests.py` checks the bridge against a VRChat Creator Companion project's real SDK (copies only; uploading needs your login).

**VRC Light Volumes** (round 397): Component > Rendering > Light Volume puts the package's Light Volume on an object - its box is the object's unit cube, scaled and turned with it; Dynamic, Additive, Color, Intensity, Smooth Blending, Exposure, Shadows, Highlights, Bake, Adaptive Resolution (the grid from the box's size times Voxels Per Unit, rounded half to even), Resolution; Bake in Blendity (round 398). A point, spot or area light's Light Volume option adds the package's Point Light Volume in Unity (brightness Unity's Intensity times 100; an area light's size there is its object's scale); turned off, it is switched off there. With VRC Light Volumes in the Unity project, Live Link makes both and has the package's setup register them with the scene's Light Volume Manager (made when there is none); a volume taken off in Blendity stays in Unity. Unity's scenes and prefabs come in with theirs. The Profiler's Budget lists them against 32 volumes and 128 lights.

**Light Volumes baked in Blendity** (round 398): with Bake in Blendity on, Generate Lighting bakes the volume after the lightmaps and probes - its voxel grid as probes through the same path tracer and lights, fitted to the package's SH L1 - and keeps it in `LightVolumes.bin` beside the lightmaps (a checksum each). Live Link sends it to Unity: the bridge takes it only when the volume there has the same grid, the checksum and size match, every value is a number and the scene is saved; the textures it replaces are copied to a `Backup` folder beside them, the package saves the bake as its own (its packing and dilation) and the volume's Bake is turned off there. Opening or importing a Unity scene reads its volumes' bakes from their textures. A selected volume's voxel dots show its baked light.

**Unity packages as Unity shows them** (round 399): an avatar's model wears the .mat files its Materials tab names
(lilToon, Filamented), with its skeleton, skin and blend shapes; a world's nested prefabs take their names, parents,
hidden state and materials as Unity numbers them, a one-node model is its own root, only the materials in use make
slots. The Budget counts as VRChat's SDK does - hidden outfits, every PhysBone, every texture a material names at
Unity's import size; `budget list` shows each object's share. `import Assets/...` takes a path in the project.

**Unity's baked lightmaps** (round 400): a Unity scene lit by Baked lights shows Unity's own lightmaps once Unity has read them - Lighting > Use Unity's Lightmaps (offered when the scene opens; console `unity lightmaps`). Your installed Unity opens the scene in a scratch project in the background and writes `<scene>.unity-lighting` beside it; Blendity matches each object's triangles to Unity's and shows the lightmaps (directional ones shaded by each surface), the Baked lights' modes and Unity's light probes as the scene's baked lighting. Moving an object drops only its own lightmap; Generate Lighting replaces them with Blendity's bake. ADR 0098. Materials read as Unity's shader reads them: only the properties the shader declares (a .mat keeps every earlier shader's too), normal and mask maps as data, uniuni's FakeInnerLight lamps glowing as in Unity.

**Retargeting a clip to another rig** (round 408): with a clip open on the rig it was made for, Animation window > Retarget lists the scene's other humanoid rigs; pick one and the clip is remade for it by what each body part does (hips, spine, chest, neck, head, shoulders, arms, hands, legs, feet, toes - found on any naming scheme), the hips' moves scaled to its height and an A pose's arm drop reconciled with a T pose as Unity reads them (a clip made on a T-posed rig means "arms horizontal" at its rest, so an A-posed avatar's arms rise there); the new clip is saved beside the source's as "<clip> (<rig>).anim", set on the rig and opened. `anim retarget <object>` does the same. Fingers, the face and IK are not carried.

**Opening a Unity world from its package** (round 407): `import <package.unitypackage>`, then `open <scene.unity>` (or File > Open). When the models' parts need Unity's numbers for their materials, Blendity asks the installed Unity in the background and opens the scene again by itself when it's done (a script's `open` waits for it); Lighting > Use Unity's Lightmaps fetches the bakes. `tools/unity_e2e.py` runs this from a fresh project and scores the stations against Unity.

**Unity .anim files** (round 407): a Unity animation clip (`.anim`) imports like a model - `import <file.anim>`, the Import dialog, or a clip inside an imported package - and opens in the Animation window on the selected object: positions, rotations, scales, blend shapes (shown 0-100 as Unity does, stored 0-1) and Active, with Unity's tangents; material and script values, object curves and events are reported, not carried. The Unity file is never written over: an edit saves to a Blendity copy beside it ("<name> (Blendity).anim"); `export anim <out.anim> [clip]` writes the open clip (or the one named) as a Unity file, the axes you didn't key filled from the object; Export Unity Package converts Blendity's own clips on the way out.

**BlendShapes and the Animation window as Unity's** (round 406): the MeshRenderer's BlendShapes foldout lists the mesh's shape keys with a slider and a number in 0-100 (a filter box from eight shapes on); a name is blue when the open clip animates it and red when it has a key at the playhead; right-click a row for Add Key, Reset to 0, Copy Name; Edit on a row opens that shape for Edit Mode and Sculpt (the basis stays; Edit again, leaving the mode or saving folds the edit into the shape); under the rows: Add, Remove, Rename, Duplicate, New from Mix. The Animation window lays its rows out as Unity's: a Summary row of every key, an object row per animated object (its arrow folds it), the property rows under it; each row has a key button, a single track a value field you can type into (blend shapes in 0-100); Add Property is a tree of the objects with their components; Record makes a BlendShape track when you move a weight; K keys every track, comma and full stop step through the keys. A shape left open for editing is folded by any save or export, so files always hold the basis and the keys.

**Unity's ACES and reflections** (round 405): a scene with PPv2's ACES tonemapper gets the view transform "ACES (full fit, Unity's)" - the curve Unity applies (pick it yourself in Render Settings > View Transform for any scene); a scene opened from Unity weighs its reflection probes as Unity's BRDF does (a rough wall catches more of a probe at a grazing angle than Blendity's own look gives it, as in Unity); glass, candle-flicker and mirror shaders come in as glass, an emissive flame and a mirror.

**Comparing with Unity** (round 404): `py tools/unity_compare.py world <Unity.exe> <project copy> <scene.unity> <Blendity project> <imported scene.unity> <stations.json> <out>` (or `avatar` with a prefab) renders the stations of the JSON (`{"stations":[{"name","x","y","z","yaw","pitch","fov"}]}`) in Unity and in Blendity and scores them (MAE, SSIM, a luminance grid's correlation, side by sides, report.md). A VCC project is refused unless it is a copy with an empty `BLENDITY_COPY` file at its top (the script is written into its Assets/Editor). In the console, `render wait` holds a headless script till the render is done; `tools/unity_attribute_table.py <project copy>` lists every component class with what Blendity does with it.

**Unity's components as data** (round 403): every component Blendity keeps for Unity (an audio source, an animator, a canvas, a particle system, a VRChat mirror or pickup, an Udon behaviour) shows its own fields in the Inspector under Unity's names - numbers, text, vectors and colours editable (an edit rewrites that line of the kept document, so Export Unity Package writes it back as Unity wrote it but for your change); references, nested blocks and lists shown. VRChat's SDK classes are named (VRCMirrorReflection, VRCPickup, UdonBehaviour ...). The world's Scene Descriptor (spawns, order, reference camera, respawn height, gravity, capacity) and Pipeline Manager (blueprint id, content type) are Blendity components, written back and sent over Live Link.

**lilToon and the avatar's components** (round 402): a VRChat avatar from Unity shades as lilToon shades it - a Toon material's lilToon group (Inspector) holds lilToon's own fields: Light Min / Max Limit, Monochrome Lighting, the 1st and 2nd Shadow's Border, Blur, Strength and Color, the Shadow Border Color, the Rim (Fresnel Power, Border, Blur, blend mode), Backlight, MatCap, Emission, the HSVG tone correction, the Reflection block. The CPU views, F12 and the path tracers shade by lilToon's formulas; the GPU views approximate them through the Toon fields. Turn the group's switch on for a material of your own; Live Link and Export Unity Package write a lilToon material when the project has lilToon. The avatar's VRChat components come in as Blendity's: the Avatar Descriptor (view, lip sync, visemes, eye look, eyelids, playable layers, expressions), each PhysBone with every field, PhysBone Colliders, Contact Senders and Receivers, VRC Constraints (Parent, Position and Rotation ones pose the avatar as in Unity) and the Animator - edit them in the Inspector; Export Unity Package writes the changed fields back into the prefab, Live Link sets them on the real SDK's components.

**A Unity scene's look** (round 401): an opened Unity scene looks as its Game view does. Its fog comes in as Unity's mode - the World panel's Fog Mode (Linear, Exponential, Exponential Squared) and Density, by the view depth as Unity fogs; its skybox material sets the world (Skybox/Procedural the Sky, a panorama or cubemap the HDRI, Unlit/Color a colour); its Main Camera keeps its clear flags, background, HDR, FOV axis and physical lens; its post-processing profile's tonemapper and exposure become the scene's view transform and exposure, its grading, bloom and vignette the camera's filter effects (the Scene view looks through them; take them off the camera for the plain picture); its lights keep Unity's Shadow Type, Shadow Strength, Indirect Multiplier, Cookie and Culling Mask; and its Reflection Probes are Blendity's (Component > Rendering > Reflection Probe: Mode, Box Size and Offset, Box Projection, Intensity, Blend Distance, Importance, Resolution) - metal and glass inside a probe's box reflect its cubemap, which Use Unity's Lightmaps brings from Unity's bake or Generate Lighting renders last with the path tracer (ReflectionProbes.bin beside the lightmaps). Export Unity Package writes the world, cameras, lights and probes back into the .unity. ADR 0099.

**Export Unity Package** (round 372): File > Export Unity Package... (the selected object's package) or `export unitypackage <folder> [out.unitypackage]` (default: Exports/<folder>.unitypackage) writes an unpacked package's folder back: each file under its own GUID, Unity path and .meta; new files under new GUIDs; the prefabs' and scenes' objects imported here with their changed names, active states and transforms written into their own lines, every other line as Unity wrote it (a duplicate of an imported object isn't written back). It runs in the job tray, with Cancel. Objects of nested prefabs keep their Unity values. Your project's copies aren't written over.

**Godot scenes** (round 373): `import <file>.tscn` (or a drop, or File > Import Model...) brings a Godot 4 or Godot 3 scene in under one object named for the file, as one Undo step. Node3D, MeshInstance3D with Godot's primitive meshes and StandardMaterial3D, lights, Camera3D and CollisionShape3D become Blendity's; instanced scenes and models (.glb, .gltf, .obj, .fbx) come along, res:// paths found from the project.godot above the file; X mirrors both ways as in every import and Live Link, lights and cameras turned to face as they do in Godot; an inherited scene's overrides edit its nodes. Scripts and every other node are kept as Engine Components with their lines as Godot wrote them. File > Export Godot Scene or `export tscn [out]` writes the selected object's scene with its objects' transforms and visibility in their nodes' lines, every other line untouched, to Exports/<file>.tscn or `out`.

**Blender and Unreal** (round 374): `import <file>.blend` (or a drop, or File > Import Model...) reads a .blend through the installed Blender in the background - its glTF exporter's meshes, rigs, shape keys, actions and materials, with each light's and camera's settings and the objects' custom properties - as one Undo step; `blender path [exe]` names Blender when it isn't found by itself. The Blender and Unreal Live Link bridges have **Send to Blendity**: the scene (or selection) is written as a snapshot into the inbox Blendity's Live Link names (`<project>/Incoming`) and imported within a second (`livelink inbox` checks now), then moved to Incoming/Done. Unreal sends the level through its FBX exporter with each actor's place, lights, cameras and Blueprint class (an Engine Component). A snapshot folder can also be dropped on Blendity or imported (`import <folder>.blendity-snapshot`). Snapshots wait while Play runs. Blender is run with its factory settings and the file's scripts off; modifiers are applied unless a mesh has shape keys. `blender path clear` forgets a named Blender.

**Keep Transforms** (round 375, glTF): the Export dialog's option (or `export glb [all] transforms <file>`) writes each object's position, rotation and scale on its own node with its vertices around its own pivot, as Blender's glTF export does - a .blend brought in and sent back keeps its objects' origins. Off (the default), the vertices carry the transforms. Skinned meshes are written as before. Each object is a top-level node (parents aren't kept), and a sheared or mirrored object is baked, as glTF's nodes can't hold those.

**Live Link's look** (round 376): with a bridge connected, the world (Gradient, Sky, HDRI, colour, strength), the distance fog, the render's exposure and view transform, and the render camera's Camera Filters are sent as you change them - Blender builds its world and compositor, Unity its RenderSettings (and a global URP Volume in a URP project; a Blendity Look object keeps them otherwise), Godot a WorldEnvironment, Unreal a SkyLight, an Exponential Height Fog and an unbound Post Process Volume. Bloom, Vignette and Color Grading are drawn; other filters travel as data. The engine's own lighting comes back: Blender's world and compositor when the link stops, Unity's with Blendity Look's Restore Scene Lighting. In URP, turn Post Processing on for the camera to see the Volume.

**Live Link's textures** (round 377): each texture a material uses - an image file, a generated image, a procedural texture's output, a surface being painted - is sent by its pixels (a PNG, at most 2048 a side) whenever they change - a painted surface each time a stroke ends, a texture that keeps changing (a procedural field dragged) at most 4 times a second and once more when it stops; the same pixels aren't sent twice. The bridges load them from the bytes and put every map their materials take: Blender, Godot and Unity the Base, Normal, Metallic and Emission maps (Godot the Roughness map too), Unreal the Base Map.

**Live Link's skins** (round 378): a mesh posed only by its Skin modifier, or carrying shape keys, goes to the engines once at rest with its skin (its joints the bones Live Link already sends) and its keys as blend shapes; then only the bones' poses and the shape weights travel. Unity builds a SkinnedMeshRenderer, Godot a Skeleton3D and a Skin, Blender an armature following the bones; Unreal keeps receiving the posed vertices. Another modifier on the mesh (a Mirror, a Subdivision) streams its vertices as before, and so does a Skin the engines can't match: a Preserve Volume armature, Rest Position, or more than four influences.

**Live Link's clips** (round 379): the clip on an object's Animation component goes to the engines baked - each animated object's local place, turn and scale at every frame - at a sync and whenever it's keyed (at most four times a second while it keeps changing). Unity saves it as an AnimationClip in Assets/Blendity Live Link/Clips, Godot adds it to a "blendity" library on an AnimationPlayer under the object, Blender makes an Action (with a fake user, not assigned). Only Position, Rotation and Scale tracks go. Unreal doesn't take clips yet.

**Live Link's LODs and colliders** (round 380): an object's Collider and LOD Group go to the engines at a sync and whenever they change; the levels past 0 are decimated on a worker, and after the mesh is edited they're made again once it has stood still for half a second. Unity builds an LOD Group from child renderers <name>_LOD1, _LOD2... and the matching Box, Sphere, Capsule or Mesh Collider; Godot switches its <name>_LOD<n> children by visibility range (a 75-degree view) and adds a StaticBody3D; Unreal gives the static mesh its own LODs and simple collision; Blender keeps both as properties (and hidden level objects) for export. A mesh that deforms every frame sends no levels.

**Live Link and VRChat** (round 381): with VRChat's Avatars SDK in the Unity project, each armature that is an avatar (eye bones, vrc.v_* visemes on a mesh skinned to it, or a humanoid Head) gets its VRC Avatar Descriptor filled on the avatar root (the object above the armature and all its meshes - parent them under one) - the view between the eyes, Lip Sync on the 15 visemes, Eye Look with the eyes and the blink, each written when Blendity's values change - and a VRC Phys Bone per spring chain under a child "Blendity PhysBones" (Pull from Stiffness, Spring from 1 - Damping, Gravity and Radius as they are: what importing a PhysBone does, turned round). With the Worlds SDK the Live Link root gets a VRC Scene Descriptor when the scene has none. Meshes with Contribute GI get Unity's static flags, SDK or not. Without the SDK nothing of VRChat's is added.

**Live Link's cost** (round 382): with four engines connected, a 100,000-vertex mesh changing and a 50-bone rig posing every frame, Live Link takes a millisecond or two of a frame (measured on a Windows release build); meshes, levels, textures and clips are built on its workers. Jobs that run on workers don't stop it: what you change during a skin bind or a bake reaches the engines the next frame. Work done on the main thread (an import's busy step) holds it like everything else.

**VR View** (round 383): Edit > VR View (`vr start [resolution]`) shows the scene in an OpenXR headset (SteamVR, the Oculus app with Quest Link, Windows Mixed Reality) at life size, standing on the ground (y = 0) below where the Scene view looks and facing as it faces; the editor draws every frame while it runs, paced by the headset. `vr scale <s>` shows the world at 1:s (2: half size), `vr here` moves you to where the Scene view looks now, `vr status` says how it runs or why it doesn't, `vr stop` ends it. Each eye is drawn as the Game view draws, at half the headset's size each way by default (`vr start 0.35` for smaller, faster eyes); `vr start` waits for the runtime, so starting with SteamVR closed launches it and takes a few seconds. It needs the build with Blender's libraries and the OpenXR SDK in their lib folder (`openxr/include`, `openxr/bin/openxr_loader.dll`), on Windows.

**Moving in VR** (round 384):
- **Squeeze a grip and drag** to move the world with your hand.
- **Squeeze both grips** and pull them apart or together to scale it (it snaps to 1:1 within 5%), or twist them to turn it about the vertical.
- **Hold the right trigger** to throw an arc; let go to stand where it lands.
- **The left stick** walks where you look (2 m/s at life size); **the right stick** snap-turns 30 degrees.
- **A** (or X on the left Touch controller) shows a tape measure between the controllers, in the world's metres.
- **In view:** the controllers as boxes with their rays, the render camera's frame (1 m in front of it), and the scale when it isn't 1:1.

**Sketching in VR** (round 385): `vr sketch on`, then:
- **The right trigger** draws. The harder you press, the wider the stroke, and a ribbon turns with your hand.
- **X** switches between ribbons and tubes. **A** undoes.
- **The left stick, flicked sideways,** picks one of 8 colours, shown round your left hand. **The right stick, flicked up or down,** makes the brush bigger or smaller (`vr brush <cm>`).
- **Strokes** go into a Stroke object of their own, "VR Sketch", each colour its own material, so they render and export like any mesh. A undoes only VR strokes.

**Draw: blend modes, masks and selections** (round 388):
- **A layer's blend list** has Photoshop's 27 modes (`sketch layer blend <mode>`).
- **Clip** (Layers) shows a layer only where the layer under it is; again releases it.
- **More > Select > Rectangle or Lasso**, then drag on the pad: Alt+Backspace fills the selection with the pen's colour, Delete cuts it out of the active layer, Ctrl+D deselects.
- **Add Mask** (Layers) shows the layer only inside the selection (no selection: all of it); `sketch layer mask hide|invert|off|delete`.
- **A new or opened paper** becomes the pad's canvas.

**Draw: Free Transform, Space and tilt** (round 389):
- **Ctrl+T** (More > Select > Free Transform) puts the active layer's drawing, or the selection's, in a box: corners scale (Shift: freely), edges stretch, Ctrl+corner distorts, Ctrl+edge skews, outside a corner turns (Shift: 15-degree steps), inside moves; Enter keeps it, Esc undoes it.
- **The Adobe keymap:** H is the Hand tool, Space held with a drag pans, Shift+Space opens the Wheel.
- **A brush's Tilt** (Brushes window, `sketch brush tilt <0-1>`) widens the line as the pen tilts; the Pencil's is 0.8.

**Draw: shapes, the Pen and SVG** (round 390):
- **More > Shapes > Rectangle, Ellipse, Polygon or Star**, then drag on the pad: Shift makes it even, Alt draws it from the middle. Sides: 5, 6 or 8 (`sketch shape polygon <n> ...` for any).
- **More > Shapes > Pen:** click for a corner, drag for a curve (the handles mirrored), click the first anchor to close; Enter or Esc ends an open path.
- **Fill: Pen Color / Fill: None and Stroke: None** set what the shapes and the Pen make (`sketch fillcolor|strokecolor <hex>|none`); **Restyle Selection** applies them to the strokes inside the selection.
- **Artboards:** `sketch artboard add <name> x0 y0 x1 y1`; **SVG:** `sketch svg export <file.svg> [artboard]` and `sketch svg import <file.svg>` - Blendity's file comes back as its layers, another program's on one layer fitted to the view.

**Painting in VR** (round 386): turn Paint on for an object at the desk, then `vr paint on`:
- **The right trigger** paints where the right controller's ray meets the object; the harder you press, the stronger (or bigger, by the brush's Pressure).
- **Hold the right grip** while painting to erase.
- **The right stick, flicked up or down,** sizes the brush (`vr paint size <cm>`); **the left stick, flicked sideways,** sets its opacity (`vr paint opacity <0-1>`).
- **A** undoes the last paint stroke. Everything else is the desk's brush: colour, tip, channels, symmetry.

**Minimum:** a thin laptop such as the HP Envy 13.3" 2-in-1: an Intel i7 with 4 cores / 8 threads (i7-1165G7
class), 8 GB of RAM shared with Iris Xe graphics, a 1920 x 1080 touch screen at 150 %. A desktop with a 4-core /
8-thread CPU and a GTX 1050 Ti is faster than that. On such a machine Blendity starts on the **Low** quality tier and
says so on the first run, with High one click away. There, editing frames run at about 35-40 fps and orbiting at 60.
The GPU is for path tracing, baking and realtime GI; an integrated one gets a quarter of the RAM for it.

**Touch and pen:** on a 2-in-1, see *Fingers and a pen on a 2-in-1* in chapter 1: Tablet Mode follows the fold, fingers
navigate and the pen works. A pen's pressure scales the weight-paint brush.

**Quality tiers** (Edit > Preferences..., Quality):

| Tier | Views drawn at | Shadow map | Frame cap | For |
|---|---|---|---|---|
| Low | 67 % (scaled up) | 1024 | 60 fps | the minimum machine |
| Medium | 85 % | 2048 | 120 fps | a mid-range PC |
| High | 100 % | the scene's | 144 fps | a fast PC |

Renders (F12) always use the scene's own settings. **CPU Threads** limits how many cores Blendity uses; the
**Profiler** window shows where a frame's time goes. With Render > Device: GPU + CPU (Auto), path tracing picks the
faster device by itself, and it never overruns a small GPU's memory or the driver's time limit.

**Investigate a slow action.** In **Window > Profiler**, repeat the action and watch which part of the frame
gets longer. For a recorded world benchmark, run the following from the source checkout, replacing the log
path with the one from your run.

~~~text
py -3 -B tools/perf_suite.py --explain run/pipeline.log
~~~

The recording must begin with `perf mark start`. The report ranks actions by their longest frame and lists stalls
without frames separately. To see shorter phases, set `BLENDITY_FRAME_PHASES=1` before recording a new run.
Use the same inputs and a fresh output folder. Phases overlap, so adding their times would count some work twice.
See the [recording instructions](tasks/0907-diagnostics.md#outcome) for the paired comparison.

**Tips for a scene that stays smooth:** bake lighting (chapter 7), keep Lighting Updates on Manual, keep Subdivision
Surface's Levels at 1 while modelling, and turn on the Low tier for heavy scenes.

> Learn: *Performance and Stress Testing > Quality tiers: a small machine*, *Rendering on the GPU > A small graphics
> card*, *Libraries and Performance*.

---

## 12. Shortcuts: Unity and Blender side by side

Blendity uses Unity's keys, and keeps Blender's where Unity has none. Edit > Preferences..., Keymap, starts from
Unity, Unreal, Blender, Maya, 3ds Max, SketchUp or Adobe and rebinds anything. The first run asks where you come from
(Unity, Unreal, Blender, Photoshop & Substance) and sets the keys and the Editor Feel together; Help > Welcome asks again.
The **Adobe** preset is Unity's keys with Photoshop's brush keys: B enters Paint Mode, E toggles the eraser, V is the
Move tool, `[` and `]` the brush size. In every preset `[` and `]` step the active brush (Sculpt, Paint, Weight Paint,
Strokes, Scatter) by a quarter. `keymap table` in the console prints every action's chords under every preset as a
Markdown table (this chapter's table is kept by hand from it).

**Themes** (Preferences > Theme, or `theme Dark|Light|Emiliano Light|Emiliano Dark|High Contrast`): the editor's colours.
High Contrast is white on near-black with every text at WCAG's 4.5:1 or more and a yellow focus ring (the tests measure
every theme's ratios). How the editor's ease of use was measured - the keystroke-level model, the Fitts audit, the
walkthroughs - and what is still open is in `docs/hci/README.md` and `docs/tasks/0262-hci-measured.md`. The two
Emiliano themes take the palette of the author's site (its Figma variables): paper #F1EEE5 and charcoal #292927, an amber
accent #D7882B, mint / red / blue / amber signal colours.

**Editor Feel** (Edit > Editor Feel, or `feel unity|unreal|blender|maya`) switches the keys *and* the Scene view's
mouse navigation to another program's:

| Feel | Orbit | Pan | Zoom / dolly | Look + fly | Its own keys |
|---|---|---|---|---|---|
| Unity | Alt+LMB | MMB, Alt+Ctrl+LMB | Wheel, Alt+RMB | Hold RMB + WASD | the table below |
| Unreal | Alt+LMB | MMB, LMB+RMB | Wheel, Alt+RMB | Hold RMB + WASD | Alt+P play, End drop to floor, Alt+G/H/J/K views |
| Blender | MMB | Shift+MMB | Wheel, Ctrl+MMB | — | G/R/S, A, X, Shift+D |
| Maya | Alt+LMB | Alt+MMB | Wheel, Alt+RMB | — | Q/W/E/R, F8, F9-F11 |

Window names, layouts and the Y-up axis stay Unity's whatever the feel.

| | Blendity (Unity) | Blender |
|---|---|---|
| Orbit / Pan / Zoom | Alt+LMB / MMB / Wheel or Alt+RMB | MMB / Shift+MMB / Wheel |
| Fly | Hold RMB + WASD, Q/E, Shift | Shift+` |
| Frame selection | F | Numpad . |
| Views, Persp / Iso | click the scene gizmo's axes / centre | Numpad 1 / 3 / 7, Numpad 5 |
| Create objects | right-click in the Hierarchy | Shift+A |
| View / Move / Rotate / Scale / Transform | Q / W / E / R / Y | — / G / R / S / Transform tool |
| Duplicate / Delete / Rename | Ctrl+D / Del / F2 | Shift+D / X / F2 |
| Play / Pause / Step | Ctrl+P / Ctrl+Shift+P / Ctrl+Alt+P | — |
| Edit Mode / vertex / edge / face | Tab / 1 / 2 / 3 | Tab / 1 / 2 / 3 |
| Grab / rotate / scale (modal) | G, X / Y / Z, a typed value | G / R / S |
| Extrude / Inset / Bevel | Ctrl+E / I or Ctrl+I / Ctrl+B | E / I / Ctrl+B |
| Select edge loop / ring | Alt+click / Ctrl+Alt+click | Alt+click / Ctrl+Alt+click |
| Loop cut | Ctrl+R | Ctrl+R |
| Push/Pull (face mode) | P | — |
| Bridge / Push Through | Ctrl+Shift+B / Alt+P | Bridge Edge Loops / — |
| Fill / Merge at center / Recalculate normals | Alt+F / Alt+M / Shift+N | F / M / Shift+N |
| Proportional editing | O | O |
| Adjust Last Operation | F9 | F9 |
| UV Editor / Unwrap | Ctrl+9 / U | UV Editing workspace / U |
| Render / Render window | F12 / F11 | F12 / F11 |
| Learn | F1 | — |

---

## Checking how it works for you

`docs/hci/checklist.md` lists 118 tasks across the editor, each with its steps, what should happen and a target
time. Its interactive page times each task with a stopwatch, marks a task slow at 1.5 times its target, and keeps
your results so they can be read back and the slow ones improved first.

## 13. The console

Every tool can be driven from the Console's command line (type `help`), which is also how scripts and the tests drive
the editor. None needs it any more: since round 310 every verb an artist uses has a menu item, a button or a field
(Window > Draw for the sketch pen, Puppet > Contacts and Ragdoll Events, the Render window's range, Preferences' paths). A few that are handy by hand:

| Command | Does |
|---|---|
| `set Camera.FStop 1.4` | sets any field of the selected objects' components |
| `layout UV Unwrapping`, `alltools on` | layouts and Show All Tools |
| `skin bind`, `skin transfer Body Shirt` | automatic weights, weight transfer |
| `autorig humanoid`, `autorig build` | the marker auto-rig |
| `anim new`, `anim frame 30`, `anim record on` | the Animation window |
| `matdelete Bricks, Wood Floor` | delete materials by name |
| `meshmaps 1024 16`, `meshmaps status` | bake the mesh maps on a worker; the record and whether it is stale |
| `surface new`, `surface mask preset 1 edgewear`, `surface eval 0 0 128 128` | a surface for the object, a smart mask on layer 1, the rect engine timed |
| `paint on`, `paint color 0.8 0.1 0.1`, `paint fill island` | Paint Mode, the brush's colour, a fill of the UV island under the pointer |
| `smat apply Worn Steel`, `export textures gltf Exports/Crate`, `paint 2d on` | a smart material on the surface, the texture set in the glTF packing, the canvas takes the brush |
| `paint brush bristle`, `paint wet 0.5`, `paint bakelight key 1 1 0.5` | a bristle tip, wet mixing, the light baked into a layer to paint over |
| `strokeobj on`, `strokeobj grass 40 0.25 1`, `scatter Rock`, `set world.Fog 1` | cards and ribbons as geometry, grass on the ground, rocks scattered by density, distance fog |
| `libs` | which of Blender's libraries this build uses |
| `sketch on`, `sketchguide perspective 3`, `sketchcanvas ground` | the legacy Scene and Game pen overlay, its guides and canvases |
| `sketchbuild box`, `sketchtrace edge`, `sketchlift` | solids, cuts and a scaffold from the construction lines |
| `sculpt on`, `sculpt brush clay`, `sculpt dynamesh 128`, `sculpt remesh 2000`, `sculpt dyntopo on` | Sculpt Mode, a brush, the remeshers, Sculptris Pro |
| `meshmaps 1024 16`, `surface new`, `surface mask preset 1 edgewear`, `paint on`, `smat apply Worn Steel`, `export textures unity Exports/Crate` | the paint pipeline from the bake to the texture set |
| `paint brush bristle`, `paint wet 0.5`, `paint bakelight`, `strokeobj grass 40 0.25 1`, `scatter Rock`, `set world.Fog 1` | the hand-painted look and a stylized scene |
| `toast <text>` | a toast over the Scene view by hand (lessons, tests) |
| `jobs`, `jobs cancel [label]` | the running jobs with their progress and time; stop one |
| `window History` | the undo steps as a list, a click jumps to one |
| `boolean difference kept Cube` | cut the Cube by the other selected meshes, whichever was selected last |
| `export textures unity Exports/Hero --assign` | the texture set packed for Unity, assigned to the material (the Textures toolbar's Export Textures... does the same) |

---

*This manual condenses the README's feature list, the lighting guide and the Learn lessons. Developer documents -
how it's built and why - are in [`ARCHITECTURE.md`](ARCHITECTURE.md), [`decisions/`](decisions/),
[`tasks/`](tasks/), [`PERFORMANCE.md`](PERFORMANCE.md) and the [`CHANGELOG`](../CHANGELOG.md).*

## A pen display's dial and express keys (round 323)
Pen displays such as XPPen's Artist 13.3 Pro V2 send their express keys as keyboard shortcuts (Photoshop's, by
default) and their dial as a key pair or the scroll wheel. Blendity answers them where the pen draws, over the Draw
tab's pad and the reference board.

| Control | Set in the tablet's driver | What it does in Blendity |
|---|---|---|
| Dial (key mode) | KL `Ctrl -`, KR `Ctrl =` (the default zoom pair) | zoom about the pen |
| Dial (key mode) | KL `[`, KR `]` | the brush's size |
| Dial (key mode) | KL `4`, KR `6` | turn the canvas (`5` sets it upright) |
| Dial | Mouse wheel scroll | whatever More > Wheel / Dial says: zoom, brush size, turn, opacity (Ctrl+wheel zooms) |
| Express keys | `B`, `E`, `Ctrl Z`, `Ctrl Y`, `Space` (held), `[`, `]`, `Ctrl 0` | brush, Eraser, undo, redo, pan while the pen drags, size, fit |
| Pen side button | Right click or "Mouse button" | the Wheel at the pen |

## Papers (round 324)
The Draw tab's More > Source > Paper draws on a paper: a page of its own in `Assets/Papers`, not in the scene. While
the pad is on Paper the Scene and Game views show no sketch and take no pen, and a paper's perspective guide never
moves a camera.

| To | Do |
|---|---|
| Start another paper | More > Paper > New Paper (or `paper new <name>`) |
| Go back to one | More > Paper > Open Paper (`paper open <name>`) |
| Copy or remove it | More > Paper > Duplicate Paper / Delete Paper (to the system's trash) |
| Undo on the paper | Ctrl+Z / Ctrl+Y over the pad or the Layers window, or the toolbar's Undo / Redo |
| Draw in the scene again | More > Source > Scene Camera: the scene's own sketch, as it was |

A paper saves itself a second after each change and on closing; the paper used last opens again. Place in 3D, Build
and Lift need a camera source.

**Papers on the board (round 325):** Boards > New Paper Here or Add Paper, a `.paper` dragged from the Project window,
or More > Paper > Pin to the Board. The board shows the drawing and keeps it up to date; double-click it to draw on it.
One paper can be on many boards; a rename keeps them linked.

**Export a board (round 326):** Boards > Export... - What, Format (PNG, JPEG, PDF), Size, Background - then Export...
It is written in the background, at full sharpness. `board export <path> [png|jpg|pdf] [size <px>] [selection|view]
[bg board|white|none]`.

**Puppet handles on the right bones:** if a Puppet Posing handle sits on the wrong bone, select the right bone, then
Animation > Puppet > Handle Bones > that handle > Use the Selected Bone (`autopose handle <part> <bone>|auto`). Since
round 347 the Armature's **Puppet Controls** fold has a bone field for each part - the ends and the upper and lower
arms, the thighs and the shins - (drag the bone from the Hierarchy, or `set Armature.LeftThigh <bone>`), and every
tool that reads the rig (AutoPose, the walk, footsteps) takes them; **Extra Controls** (bone names, commas) give a tail
or a sword a ring to drag; a line under the fields says when the analysis has the left hand on the right.

**IK and FK per limb (round 348):** an IK constraint's Weight 0 is FK - the bones keep their own pose and turn with the
rotate gizmo. Switch with the constraint's **Switch to FK / Switch to IK** buttons, Animation > Puppet > **FK / IK**, or
`autopose fk|ik|match larm|rarm|lleg|rleg`: the pose stays (to IK the handle and the pole move to the hand and the
elbow), and with Record on the switch is keyed at the playhead. IK solves from the rest pose, so a forearm twisted in
FK loses its twist when switched to IK (the Console says so).

## The reference board (round 322)
Window > Board (a tab beside the Draw tab in the Drawing layout; beside it in Drawing with References).

| To | Do |
|---|---|
| Put images on it | Drop files from the system, drag from the Project window, Add Image..., or Ctrl+V (a screenshot, a copied picture or file) |
| Move around | Wheel: zoom about the pointer; middle-drag: pan; two fingers: pinch and pan; Home or Ctrl+0: fit everything; F: frame the selection; Ctrl+= / Ctrl+-: zoom |
| Pick | Click an image (Shift: add or take away), drag on empty board for a marquee, Ctrl+A for all |
| Change | Drag to move, a corner to scale (about the opposite corner), the round handle to turn (Ctrl: 15 degree steps); arrows nudge (Shift: 10 px) |
| Arrange | Ctrl+] to the front, Ctrl+[ to the back; Ctrl+D duplicates; Delete removes |
| Undo | Ctrl+Z / Ctrl+Y over the board (its own history, 100 steps) |
| Keep it | Nothing to do: it saves itself to Assets/Boards a second after a change and on closing, and opens again next time; Boards > New Board or another to switch |

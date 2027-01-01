// SPDX-License-Identifier: GPL-2.0-or-later
// The Modeling Tools window: UModeler's tool panel (and ProBuilder's) as a
// window of its own, so the modeling tools are always at hand - creating
// shapes, drawing, object operations, Edit Mode's operators and UV tools -
// without going through an object's Inspector.
#include "editor.h"
#include "blockout_join_offer.h"
#include "blockout_sphere_choices.h"

#include <algorithm>

namespace bl {

using ui::Icon;

/* A grid of buttons, `per` to a row, a disabled one drawn flat with its label dimmed (the Rigging window too).
 * Round 509: no label is cut where the window can help it. A label too long for its cell takes a row of its own, the
 * others keep their columns (the grid stays as tall as it was but for those rows - dropping every button to one column
 * for one long label pushed the sections under it out of sight). The column count is the caller's; a long label costs
 * its own row and, in the middle of a row, leaves that row part empty - up to two rows each. */
void Editor::button_grid(ui::Layout &lay, const std::vector<GridButton> &bs, int per) {
  auto &u = ui_;
  const int room_w = lay.area.w - lay.indent, gap = u.px(4), pad = u.px(8);
  per = std::max(1, per);
  const int bw = (room_w - gap * (per + 1)) / per;
  auto draw = [&](const GridButton &b, const Recti &br) {
    if (b.explain) {
      if (u.button_enabled(br, b.label, b.enabled, b.tip.c_str())) b.fn();
    }
    else if (!b.enabled) {
      if (u.record_buttons) u.button_rects[b.label] = br;  // (found by its label, as an enabled one is)
      u.frame(br, u.theme.strip, u.theme.border, u.px(3));
      u.label(br, u.elide(b.label, br.w - pad), u.theme.text_dim, ui::Align::Center);  // (a disabled label was cut at both ends: the same "..." as a button's)
    }
    else if (u.button(br, b.label)) b.fn();
    u.tooltip(b.tip);
  };
  int col = 0;
  Recti row{};
  for (const GridButton &b : bs) {
    if (per > 1 && u.font.text_width(b.label) + pad > bw) {  // (a row of its own; the next button starts a new row)
      row = lay.row(u.row_h() + u.px(2));
      draw(b, {row.x + gap, row.y, row.w - 2 * gap, row.h});
      col = 0;
      continue;
    }
    if (col == 0) row = lay.row(u.row_h() + u.px(2));
    draw(b, {row.x + gap + col * (bw + gap), row.y, bw, row.h});
    col = (col + 1) % per;
  }
}

// Applying a stack removes every entry, including disabled modifiers. Keep the
// entire stack when even one of its operations needs a missing library.
ActionAvailability modifier_backend_requirement(const Component &modifier) {
  if (dynamic_cast<const BooleanModifier *>(&modifier) && !meshops::boolean_available())
    return {"Boolean requires Blendity Full.", "Open this project in Full to apply it.", ""};
  if (dynamic_cast<const DecimateModifier *>(&modifier) && !meshops::decimate_available())
    return {"Decimate requires Blendity Full.", "Open this project in Full to apply it.", ""};
  return {};
}

// ADR 0192. Mirror mesh_op("apply_modifiers") without evaluating the stack.
// With more than one object selected the owner can still apply eligible meshes.
ActionAvailability Editor::apply_modifiers_availability(const GameObject *inspected) const {
  if (collaboration_view_only()) return {"This scene is view only.", "Request edit access.", ""};
  if (inspected && inspected != active_object()) return {"The Inspector is pinned.", "Select this object first.", ""};
  ActionAvailability unavailable;
  bool blockout = false, shape = false, mesh = false, disabled = false;
  for (uint64_t id : selection_) {
    const GameObject *g = scene_->find(id);
    if (!g || (inspected && g != inspected)) continue;
    if (g->get<Blockout>() || g->get<BlockoutPiece>()) {
      blockout = true;
      continue;
    }
    const auto *mf = g->mesh_filter();
    if (!mf || !mf->mesh) continue;
    mesh = true;
    bool enabled = false;
    ActionAvailability backend;
    for (const auto &c : g->components) {
      if (!c->is_modifier()) continue;
      if (c->enabled) enabled = true;
      else disabled = true;
      backend = modifier_backend_requirement(*c);
      if (!backend.enabled()) break;
    }
    if (!backend.enabled()) { unavailable = backend; continue; }
    if (!enabled) continue;
    if (!mf->mesh->shape_keys.empty()) { shape = true; continue; }
    return {};
  }
  if (!unavailable.enabled()) return unavailable;
  if (shape) return {"This mesh has shape keys.", "Use a copy without shape keys.", ""};
  if (blockout) return {"Blockout rebuilds this mesh.", "Use Bake to Mesh first.", ""};
  if (disabled) return {"No modifier is enabled.", "Enable a modifier in the Inspector.", ""};
  if (mesh) return {"The stack is empty.", "Add a modifier in the Inspector.", ""};
  return {"No mesh selected.", "Select a mesh in the Hierarchy.", ""};
}

void Editor::draw_tools_window(const Recti &r) {
  auto &u = ui_;
  if (u.hovered(r) && u.in.pressed[0]) focused_ = WindowKind::Tools;
  ui::Id sid = u.id("tools_scroll");
  static int content_h = 0;
  const int off = u.begin_scroll(sid, r, content_h);
  ui::Layout lay{{r.x + u.px(6), r.y, r.w - u.px(18), r.h}, r.y + u.px(6) - off};
  lay.row_h = u.row_h();
  draw_modeling_toolbar(lay);
  GameObject *a = active_object();
  const bool mesh = a && a->get<MeshFilter>() && a->get<MeshFilter>()->mesh;
  const bool has_sel = !selection_.empty();
  /* Who the tools act on. */
  {
    Recti row = lay.row();
    const std::string who = edit_mode_ && edit_object() ? "Editing: " + edit_object()->name
                            : a                          ? "Selected: " + a->name + (selection_.size() > 1 ? strprintf(" (+%zu)", selection_.size() - 1) : "")
                                                         : std::string("Nothing selected - create or draw something");
    u.label(row, who, u.theme.text_bright);
  }
  /* The current layout's focus (task 0055): a section of another stage isn't shown; the first row says so. */
  {
    int hidden = 0;
    for (uint32_t g : {(uint32_t)FocusCreate, (uint32_t)FocusDraw, (uint32_t)FocusObject, (uint32_t)FocusEdit, (uint32_t)FocusCheck,
                       (uint32_t)FocusCheck /* (two Check sections) */, (uint32_t)FocusUV, (uint32_t)FocusSnap})
      hidden += !shows(g);
    if (hidden > 0) {
      Recti row = lay.row(u.row_h() + u.px(2));
      if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, strprintf("%d more for other stages: Show All Tools", hidden)))
        show_all_tools_ = true;
      u.tooltip("The '" + workspace_ + "' layout shows this stage's tools (Window > Layouts). Keys and the menus reach every tool; Show All Tools shows them here.");
    }
    else if (show_all_tools_ && focus_ != FocusAll) {  // and back
      Recti row = lay.row(u.row_h() + u.px(2));
      if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, "Showing all tools: only this stage's")) show_all_tools_ = false;
    }
  }
  auto section = [&](const char *title, uint32_t groups = FocusAll) {
    if (!shows(groups)) return false;
    lay.space(u.px(4));
    Recti h = lay.row(u.row_h() + u.px(2));
    u.canvas.fill_rect({r.x, h.y, r.w, h.h}, u.theme.header);
    bool &open = foldouts_.emplace(std::string("tools_") + title, true).first->second;
    return u.foldout(h, title, open);
  };
  auto grid = [&](const std::vector<GridButton> &bs, int per) { button_grid(lay, bs, per); };
  if (section("Create", FocusCreate)) {
    std::vector<GridButton> prims, shapes;
    for (const char *k : {"Cube", "Sphere", "Capsule", "Cylinder", "Plane"})
      prims.push_back({k, std::string("GameObject > 3D Object > ") + k, true, [this, k] { create_object(k); }});
    for (int k = 0; k < kShapeCount; k++)
      shapes.push_back({kShapeNames[k], "A parametric shape: its settings stay in the Inspector until you edit the mesh.", true,
                        [this, k] { create_object(std::string("Shape: ") + kShapeNames[k]); }});
    u.label(lay.row(), "Primitives (plain meshes)", u.theme.text_dim);
    grid(prims, 4);
    u.label(lay.row(), "Parametric shapes (keep their settings)", u.theme.text_dim);
    grid(shapes, 4);
    u.label(lay.row(), "Blockout (pieces that build one mesh)", u.theme.text_dim);
    std::vector<GridButton> blockout;
    /* Round 499: three to a row with short labels (four clipped "New Blockout", "Subtract Cylinder" and the rest at 1366 x 768); the tooltip says the whole name. */
    struct BlockoutKind { const char *label, *kind, *full; };
    for (const BlockoutKind &k : {BlockoutKind{"Blockout", "Blockout", "New Blockout"}, {"Door", "Blockout Piece: Door", "Door"}, {"Window", "Blockout Piece: Window", "Window"},
                                  {"Add Box", "Blockout Piece: Box", "Add Box"}, {"Add Cyl", "Blockout Piece: Cylinder", "Add Cylinder"},
                                  {"Add Sph", "Blockout Piece: Sphere", "Add Sphere"}, {"Cut Box", "Blockout Piece: Subtract Box", "Subtract Box"},
                                  {"Cut Cyl", "Blockout Piece: Subtract Cylinder", "Subtract Cylinder"}, {"Cut Sph", "Blockout Piece: Subtract Sphere", "Subtract Sphere"},
                                  {"Room Box", "Blockout Piece: Room Box", "Room (Box)"}, {"Room Cyl", "Blockout Piece: Room Cylinder", "Room (Cylinder)"},
                                  {"Room Sph", "Blockout Piece: Room Sphere", "Room (Sphere)"}}) {
      const std::string kind = k.kind, tip = std::string(k.full) + (kind == "Blockout" ? ": a Blockout with one box: add and subtract pieces under it and its mesh follows (GameObject > Blockout)."
                                                                       : ": a piece under the selected Blockout (a new Blockout when none is selected): GameObject > Blockout.");
      blockout.push_back({k.label, tip, true, [this, kind] { create_object(blockout_ui_kind(kind)); }});  // (round 499: a Door or Window has the style the dropdowns below show)
    }
    /* Three to a row where the widest label fits a button, else two, else one: a wider font (Linux's) or a narrow pane at UI scale 1.5 cut "Room Box" at three. */
    auto fits = [&](int per) {
      const int room = (lay.area.w - lay.indent - u.px(4) * (per + 1)) / per - u.px(8);  // (button_grid's button, less a button's own padding)
      return std::all_of(blockout.begin(), blockout.end(), [&](const GridButton &b) { return u.font.text_width(b.label) <= room; });
    };
    int per_row = 3;
    while (per_row > 1 && !fits(per_row)) per_row--;
    grid(blockout, per_row);
    const auto sphere_menu = u.id("blockout_spheres");
    const Recti sphere_button = lay.row(u.row_h() + u.px(2));
    if (u.button(sphere_button, "Spheres and Domes")) u.open_dropdown(sphere_menu, sphere_button);
    u.tooltip("Add a solid, cutout or room. Select its Blockout Piece in the Inspector to adjust the curve.");
    u.popup(sphere_menu, u.px(210), [this] {
      for (const auto &s : kBlockoutSphereChoices) {
        if (ui_.menu_item(s.label)) create_object(std::string("Blockout Piece: ") + s.kind);
        ui_.tooltip(s.tip);
      }
    });
    if (!playing_ && !edit_mode_ && scene_) {
      if (selection_.size() > 1 && has_blockout_selection() && u.button(lay.row(), "Join Blockouts..."))
        defer([this] { open_blockout_review(false); });
      const auto id = blockout_repair_offer(*scene_, notice_revision_, a ? a->id : 0);
      if (auto *candidate = scene_->find(id)) {
        if (u.button(lay.row(), "Review detached join..."))
          defer([this, id] { select_object(id); open_blockout_review(false); });
        u.tooltip("Preview restoring " + candidate->name + " to its original Blockout.");
      }
    }
    draw_blockout_style_rows(lay);  // (round 499: Door Style and Window Style)
    draw_room_tools(lay);  // (round 479: the Room tool and its options)
  }
  if (section("Draw", FocusDraw)) {
    std::vector<GridButton> bs;
    for (int k = 0; k < kDrawShapeCount; k++)
      bs.push_back({kDrawShapes[k], k == 5 ? "A construction line through two points: drawing snaps to it, to where guides cross and to its\n"
                                             "direction (Plasticity's lines, SketchUp's guides). Not part of the mesh."
                                           : "Draw onto the mesh or the ground, with snapping (corners, midpoints, edges, faces, axes,\n"
                                             "parallel and perpendicular edges, guides). With nothing selected it starts a new mesh.",
                    true, [this, k] {
                      if (draw_.active && draw_.shape == k) draw_.active = false;
                      else draw_begin(k);
                    }});
    grid(bs, 3);
    auto choice = [&](const char *label, int &v, const char *const *opts, const char *id, const char *tip) {
      Recti rr = lay.row(u.row_h() + u.px(2));
      u.label({rr.x + u.px(4), rr.y, rr.w / 2, rr.h}, label);
      u.combo(u.id(id), {rr.x + rr.w / 2, rr.y, rr.w / 2 - u.px(6), rr.h}, v, opts, 3);
      u.tooltip(tip);
    };
    {
      static const char *kAxes[] = {"Local", "Global", ""};
      int ax = draw_global_axes_ ? 1 : 0;
      Recti rr = lay.row(u.row_h() + u.px(2));
      u.label({rr.x + u.px(4), rr.y, rr.w / 2, rr.h}, "Snap Axes");
      if (u.combo(u.id("tools_axes"), {rr.x + rr.w / 2, rr.y, rr.w / 2 - u.px(6), rr.h}, ax, kAxes, 2)) draw_global_axes_ = ax == 1;
      u.tooltip("Local: the face's / object's own axes (follow a rotated object). Global: the world's X / Y / Z.");
    }
    {
      Recti rr = lay.row(u.row_h() + u.px(2));
      if (u.button({rr.x + u.px(4), rr.y, rr.w - u.px(8), rr.h}, draw_perp_snap_ ? "Perpendicular Snap (on)" : "Perpendicular Snap (off)",
                   draw_perp_snap_))
        draw_perp_snap_ = !draw_perp_snap_;
      u.tooltip("Snap onto an edge where the line from the last point meets it at 90 degrees (Plasticity).\n"
                "Guides: X / Y / Z along that axis (Local / Global as Snap Axes says), Ctrl+click along an edge.");
    }
    choice("Rectangle From", draw_rect_mode_, kRectModes, "tools_rectmode",
           "Corner: two opposite corners. Center: the middle, then a corner. 3 Points: one side at any angle, then the width.");
    choice("Circle / Polygon From", draw_circle_mode_, kCircleModes, "tools_circmode",
           "Center: the middle, then the radius. 2 Points: across it. 3 Points: three points on it.");
    {
      Recti rr = lay.row(u.row_h() + u.px(2));
      if (u.button({rr.x + u.px(4), rr.y, rr.w - u.px(8), rr.h}, draw_uniform_ ? "Square Rectangles (on)" : "Square Rectangles (off)", draw_uniform_))
        draw_uniform_ = !draw_uniform_;
      u.tooltip("Rectangles keep equal sides: a square from its corner, centre or one side.");
    }
    {
      Recti rr = lay.row(u.row_h() + u.px(2));
      if (u.button({rr.x + u.px(4), rr.y, rr.w - u.px(8), rr.h}, draw_face_center_ ? "Start at Face Center (on)" : "Start at Face Center (off)",
                   draw_face_center_))
        draw_face_center_ = !draw_face_center_;
      u.tooltip("Circles, polygons and centre rectangles start at the exact centre of the face you click (Plasticity).\n"
                "With this off, the centre still snaps (orange) when the mouse is near it.");
    }
    {
      /* Round 509: three across when the labels fit ("Guides from Edges" was 1 px short at the default size), else wrapped. */
      const std::string show_label = show_guides_ ? "Hide Guides" : "Show Guides", clear_label = strprintf("Clear (%zu)", scene_->guides.size());
      const std::vector<Recti> gc = u.button_cells(lay, {"Guides from Edges", show_label, clear_label}, u.row_h() + u.px(2));
      if (u.button(gc[0], "Guides from Edges")) guides_from_selected_edges();
      u.tooltip("Edit Mode: a construction line along each selected edge.");
      if (u.button(gc[1], show_label, show_guides_)) show_guides_ = !show_guides_;
      u.tooltip("The construction lines drawn or hidden (they stay, and still snap, when hidden).");
      const bool clear = u.button(gc[2], clear_label);
      u.tooltip("Every construction line removed (Undo brings them back).");
      if (clear) {
        scene_->guides.clear();
        mark_changed("Clear Guides");
      }
    }
    Recti row = lay.row();
    u.label({row.x + u.px(4), row.y, row.w / 2, row.h}, "Corner Radius");
    u.float_field(u.id("tools_fillet"), {row.x + row.w / 2, row.y, row.w / 2 - u.px(6), row.h}, draw_fillet_, 0.005f, 0.0f, 1000.0f);
    u.tooltip("Round the corners of drawn rectangles, polygons and closed polylines (Plasticity: Fillet Curve).");
    row = lay.row();
    u.label({row.x + u.px(4), row.y, row.w / 2, row.h}, "Circle / Arc Segments");
    u.int_field(u.id("tools_segs"), {row.x + row.w / 2, row.y, row.w / 2 - u.px(6), row.h}, draw_segments_, 3, 256);
    row = lay.row();
    u.label({row.x + u.px(4), row.y, row.w / 2, row.h}, "Polygon Sides");
    u.int_field(u.id("tools_sides"), {row.x + row.w / 2, row.y, row.w / 2 - u.px(6), row.h}, draw_sides_, 3, 64);
  }
  if (section("Object", FocusObject)) {
    const bool two = selection_.size() > 1;
    const auto apply = apply_modifiers_availability();
    const std::string join_key = shortcut_text("object.join");
    const std::string join_tip = "Join meshes or review selected Blockouts and pieces" +
                                 (join_key.empty() ? "." : " (" + join_key + ").");
    std::vector<GridButton> bs = {
        {edit_mode_ ? "Exit Edit Mode" : "Edit Mode", "Tab", mesh || edit_mode_, [this] {
           if (edit_mode_) exit_edit_mode();
           else enter_edit_mode();
         }},
        {"Join", join_tip, (two || has_blockout_selection()) && !edit_mode_, [this] { join_selected(); }},
        {"Separate Parts", "Every loose piece becomes its own object.", mesh, [this] { separate("loose"); }},
        {"Union", "Boolean: merge the selected solids into the active one.", two && !edit_mode_, [this] { boolean_selected(1, true); }},
        {"Difference", "Boolean: cut the other selected objects out of the active one.", two && !edit_mode_, [this] { boolean_selected(0, true); }},
        {"Intersect", "Boolean: keep only the overlap.", two && !edit_mode_, [this] { boolean_selected(2, true); }},
        {"Reset XForm", "Bake rotation and scale into the mesh (UModeler: Reset XForm; Blender: Ctrl+A).", has_sel, [this] { mesh_op("apply_transform"); }},
        {"Mirror X", "Add the mirrored half for good.", has_sel, [this] { mesh_op("mirror_x"); }},
        {"Mirror Y", "Add the mirrored half for good (top and bottom).", has_sel, [this] { mesh_op("mirror_y"); }},  // (task 0287)
        {"Mirror Z", "Add the mirrored half for good.", has_sel, [this] { mesh_op("mirror_z"); }},
        {"Apply Modifiers", apply.enabled() ? "Bake the modifier stack into the mesh." : apply.explanation(), apply.enabled(),
         [this] { if (apply_modifiers_availability().enabled()) mesh_op("apply_modifiers"); }, true},
        {"Shade Smooth", "Smooth shading.", has_sel, [this] { mesh_op("shade_smooth"); }},
        {"Shade Flat", "Flat shading.", has_sel, [this] { mesh_op("shade_flat"); }},
        {"Shade Auto Smooth", "Smooth, but hard where faces meet at more than 30 degrees (Blender: Shade Auto Smooth).", has_sel,
         [this] { mesh_op("shade_auto_smooth"); }},
        {"Clear Custom Normals", "Forget the imported or edited shading normals: the mesh shades from its faces and its smooth angle again\n"
         "(Blender: Clear Custom Split Normals Data).", has_sel, [this] { customnormals_command("clear"); }},  // (task 0287)
        {"Subdivide", "Catmull-Clark, one level.", has_sel, [this] { mesh_op("subdivide"); }},
        {"Merge by Distance", "Weld close vertices.", has_sel, [this] { mesh_op("merge"); }},
        {"Delete Loose", "Remove vertices and wire edges no face uses (Blender: Clean Up > Delete Loose).", has_sel && !edit_mode_,
         [this] { mesh_op("delete_loose"); }},
        {"Make Faces (Close Holes)", "Make Face on the whole object: every hole gets a face, cracks with no area are welded shut\n(Blender: Fill Holes). In Edit Mode it is Make Face (F / Alt+F) on the selection.", has_sel && !edit_mode_,
         [this] { mesh_op("smart_fill"); }},
        {"Origin to Bottom", "Set Origin to the bottom centre.", has_sel, [this] { set_origin(4); }},
        {origin_edit_ ? "Done (Origin)" : "Edit Origin", "Move the origin with the gizmo, or click a vertex / edge / face to snap it there.", has_sel && !edit_mode_,
         [this] { origin_edit_ = !origin_edit_; }},
        {pilot_cam_ ? "Stop Piloting" : "Pilot Camera", "Look through the selected camera and move it like the Scene view; the wheel with Ctrl changes its FOV.",
         (a && a->get<Camera>()) || pilot_cam_, [this] { toggle_pilot_camera(); }},
        {"Align Camera to View", "Put the selected camera where the Scene view is looking from (Unity: Align With View).", a && a->get<Camera>(),
         [this] { align_camera_to_view(); }},
    };
    grid(bs, 3);
  }
  if (edit_mode_ && edit_object()) {
    if (section("Edit Mode", FocusEdit)) draw_edit_tools(lay);
  }
  else if (section("Edit Mode", FocusEdit)) {
    Recti row = lay.row();
    u.label(row, mesh ? "Press Tab (or Edit Mode above) to edit the mesh." : "Select a mesh to edit it.", u.theme.text_dim);
  }
  if (section("Sculpt", FocusEdit)) draw_sculpt_tools(lay);  // (task 0236)
  if (section("Paint", FocusEdit)) draw_paint_tools(lay);    // (task 0245)
  if (section("Strokes", FocusEdit)) draw_strokes_tools(lay);  // (task 0248)
  if (section("Scatter", FocusEdit)) draw_scatter_tools(lay);
  if (section("Check: Z-Fighting", FocusCheck)) draw_zfight_panel(lay);
  if (section("Check: Overlapping Vertices & Edges", FocusCheck)) draw_overlap_panel(lay);
  if (section("UV", FocusUV)) {
    std::vector<GridButton> bs = {
        {"Unwrap", "Unwrap along the seams.", mesh, [this] { uv_op("unwrap"); }},
        {"Smart UV", "Smart UV Project: no seams needed.", mesh, [this] { uv_op("smart"); }},
        {"Part Unwrap", "Unwrap by parts: few charts, each under the stretch bound.", mesh, [this] { uv_op("parts"); }},
        {"Cube Project", "Each face projected along its main axis.", mesh, [this] { uv_op("cube"); }},
        {"Seams from Sharp", "A seam on every sharp edge (and marked sharp edges).", mesh, [this] { uv_op("seams_from_sharp"); }},
        {"Sharp + Unwrap", "Seams from sharp edges, then unwrap.", mesh, [this] { uv_op("seams_from_sharp_unwrap"); }},
        {"UV Editor", "Open the UV Editor window.", true, [this] { dock_open(WindowKind::UVEditor); }},
    };
    grid(bs, 3);
  }
  if (section("Snapping", FocusSnap)) {
    Recti row = lay.row();
    u.label(row, "Move gizmo: hold V for vertex snapping, Ctrl+Shift to drop onto surfaces. Snap to Object Origins adds origins to V, Ctrl+G and drawing.", u.theme.text_dim);
    row = lay.row(u.row_h() + u.px(2));
    if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, surface_align_ ? "Surface Snap: Align to Normal (on)" : "Surface Snap: Align to Normal (off)",
                 surface_align_))
      surface_align_ = !surface_align_;
    u.tooltip("When an object is dropped onto a surface (Ctrl+Shift while moving), also turn its up axis to the surface's normal.");
    row = lay.row(u.row_h() + u.px(2));
    if (u.button({row.x + u.px(4), row.y, row.w - u.px(8), row.h}, snap_origins_ ? "Snap to Object Origins (on)" : "Snap to Object Origins (off)", snap_origins_))
      snap_origins_ = !snap_origins_;
    u.tooltip("Other objects' origins are snap targets: the Move gizmo with V held, a modal G with Ctrl, and the drawing tools' points.");
    auto target = [&](const char *label, bool &enabled) {
      Recti item = lay.row(u.row_h() + u.px(2));
      if (u.button(item, label, enabled)) enabled = !enabled;
    };
    target("Editor placement: vertices", snap_vertices_);
    target("Editor placement: edges", snap_edges_);
    target("Editor placement: face centres", snap_faces_);
  }
  content_h = lay.y + off - r.y + u.px(20);
  u.end_scroll();
}

}  // namespace bl

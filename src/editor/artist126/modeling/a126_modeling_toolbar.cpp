// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../editor.h"
#include "a126_modeling_toolbar.h"

#include <optional>

namespace bl {
namespace {

enum class Target { Duplicate, Mesh, Pair, Edge, Loop, Elements, Face, Polygon };

struct ToolbarTool {
  const char *action, *label, *operation;
  Target target;
};

constexpr ToolbarTool kTools[] = {
    {"edit.duplicate", "Duplicate Object", nullptr, Target::Duplicate},
    {"mode.edit_toggle", "Enter Edit Mode", nullptr, Target::Mesh},
    {"mesh.merge_center", "Merge at Center", "merge_center", Target::Pair},
    {"mesh.connect", "Connect Vertices", "connect", Target::Pair},
    {"mesh.dissolve", "Dissolve", nullptr, Target::Elements},
    {"mesh.bevel", "Bevel Edges", "bevel", Target::Edge},
    {"mesh.loop_cut", "Loop Cut", "loopcut", Target::Loop},
    {"mesh.extrude", "Extrude Faces", "extrude", Target::Elements},
    {"mesh.inset", "Inset Faces", "inset", Target::Face},
    {"mesh.triangulate", "Triangulate", "triangulate_faces", Target::Polygon},
};

const ToolbarTool *find_tool(const std::string &action) {
  for (const ToolbarTool &tool : kTools)
    if (tool.action == action) return &tool;
  return nullptr;
}

}  // namespace

void Editor::draw_modeling_toolbar(ui::Layout &lay) {
  using namespace artist126::modeling;
  auto &u = ui_;
  const auto write_refusal = [this]() -> std::string {
    if (playing_) return "Stop Play mode to edit the scene.";
    if (collaboration_view_only()) return "This scene is view only. Request edit access.";
    return {};
  };
  const auto tool_refusal = [this, write_refusal](const ToolbarTool &tool, std::optional<bool> &selected_edge) -> std::string {
    if (tool.target == Target::Mesh && edit_object()) return {};
    if (const std::string reason = write_refusal(); !reason.empty()) return reason;
    const GameObject *object = active_object();
    if (tool.target == Target::Duplicate && !edit_mode_)
      return object ? "" : "Select an object to duplicate.";
    if (tool.target == Target::Mesh) {
      if (object && (object->get<Blockout>() || object->get<BlockoutPiece>()))
        return "Bake the Blockout to a mesh before editing its geometry.";
      return object && object->mesh_filter() && object->mesh_filter()->mesh ? "" : "Select an editable mesh.";
    }

    const GameObject *editing = edit_object();
    if (!editing) return "Enter Edit Mode on a mesh first.";
    const Mesh &mesh = *editing->mesh_filter()->mesh;
    if (tool.target == Target::Pair && elem_ != EditElement::Vertex) return "Switch to Vertex Select Mode.";
    if ((tool.target == Target::Edge || tool.target == Target::Loop) && elem_ != EditElement::Edge)
      return "Switch to Edge Select Mode.";
    if (elem_ == EditElement::Vertex && (tool.target == Target::Elements || tool.target == Target::Pair)) {
      const size_t minimum = tool.target == Target::Pair ? 2 : 1;
      return has_selected_vertices(vert_sel_, mesh.vert_count(), minimum) ? "" :
             (minimum == 2 ? "Select at least two vertices." : "Select a vertex.");
    }
    if (elem_ == EditElement::Edge && (tool.target == Target::Elements || tool.target == Target::Edge || tool.target == Target::Loop)) {
      if (!selected_edge) selected_edge = !edge_sel_.empty() && has_selected_edge(edge_sel_, mesh.edge_cache(), mesh.vert_count());
      if (!*selected_edge) return "Select an edge.";
      if (tool.target == Target::Loop && edge_sel_.size() != 1) return "Select exactly one edge.";
      return {};
    }
    if (elem_ != EditElement::Face) return "Switch to Face Select Mode.";
    const uint32_t minimum = tool.target == Target::Polygon ? 4 : 3;
    return has_selected_face(face_sel_, mesh.face_offsets, minimum) ? "" :
           (minimum == 4 ? "Select a face with at least four corners." : "Select a face.");
  };

  const auto refusal = [this, write_refusal, tool_refusal](const PaletteEntry &entry, const ToolbarTool *tool,
                                                        std::optional<bool> &selected_edge) -> std::string {
    if (entry.category == "Create" && entry.command.rfind("create ", 0) == 0) return write_refusal();
    const auto state = palette_availability(entry);
    if (tool && state.enabled()) return tool_refusal(*tool, selected_edge);
    return state.explanation();
  };

  struct Row {
    std::string label, name, tip, reason;
    const ToolbarTool *tool = nullptr;
  };

  const auto action_name = [](const std::string &id) -> std::string {
    for (const ShortcutAction &action : shortcut_actions())
      if (action.id == id) return action.label;
    return {};
  };
  const auto tip_text = [this](const PaletteEntry &entry, const ToolbarTool *tool) {
    std::string tip = entry.help;
    if (tool && tool->operation) {
      if (const EditOpInfo *op = find_edit_op(tool->operation)) tip = op->tip;
    }
    const std::string shortcut = entry.action.empty() ? std::string() : shortcut_text(entry.action);
    if (!shortcut.empty()) tip = tip.empty() ? shortcut : tip + "\nShortcut: " + shortcut;
    return tip;
  };

  auto draw_rows = [&](const std::vector<Row> &rows) {
    std::vector<std::string> labels;
    for (const Row &row : rows) labels.push_back(row.label);
    const auto cells = u.button_cells(lay, labels, u.row_h() + u.px(2), 3);
    for (size_t i = 0; i < rows.size(); ++i) {
      const Row &row = rows[i];
      u.push_id(row.name.c_str());
      const bool clicked = u.button_enabled(cells[i], row.label, row.reason.empty(), row.reason.c_str());
      u.pop_id();
      if (row.reason.empty()) u.tooltip(row.tip);
      if (!row.name.empty() && u.hovered(cells[i]) && u.in.pressed[1])
        defer([this, name = row.name] { open_command_ctx(name); });
      if (!clicked) continue;
      // A favorite can rebuild the dock or replace the scene. Resolve its name after drawing.
      defer([this, refusal, name = row.name, tool = row.tool] {
        if (name.empty()) {
          open_palette();
          return;
        }
        const PaletteEntry *entry = palette_find(name);
        std::optional<bool> selected_edge;
        if (!entry || !refusal(*entry, tool, selected_edge).empty()) return;
        if (tool && tool->target == Target::Loop) {
          // The shortcut needs a hovered Scene edge. The toolbar uses the selected edge.
          edit_tool(tool->operation);
          return;
        }
        const PaletteEntry command = *entry;
        palette_run(command);
      });
    }
  };

  std::optional<bool> selected_edge;
  std::vector<Row> pins;
  for (const std::string &name : favorites()) {
    const PaletteEntry *entry = palette_find(name);
    if (!entry) continue;
    const ToolbarTool *tool = find_tool(entry->action);
    pins.push_back({entry->name, entry->name, tip_text(*entry, tool), refusal(*entry, tool, selected_edge), tool});
  }

  std::vector<Row> tools{{"Search Commands", "", "Find a command by name. Right-click a result to add it to Quick Favorites.", "", nullptr}};
  const auto suggest = [&](const char *id) {
    const std::string name = action_name(id);
    if (std::any_of(pins.begin(), pins.end(), [&](const Row &row) { return row.name == name; })) return;
    const ToolbarTool *tool = find_tool(id);
    const PaletteEntry *entry = palette_find(name);
    if (!tool || !entry) return;
    tools.push_back({tool->label, name, tip_text(*entry, tool), refusal(*entry, tool, selected_edge), tool});
  };

  if (const GameObject *editing = edit_object()) {
    if (elem_ == EditElement::Vertex) {
      suggest("mesh.merge_center");
      suggest("mesh.connect");
      suggest("mesh.dissolve");
    }
    else if (elem_ == EditElement::Edge) {
      suggest("mesh.bevel");
      suggest("mesh.loop_cut");
      suggest("mesh.dissolve");
    }
    else {
      suggest("mesh.extrude");
      suggest("mesh.inset");
      if (has_selected_face(face_sel_, editing->mesh_filter()->mesh->face_offsets, 5)) suggest("mesh.triangulate");
    }
  }
  else if (active_object()) {
    suggest("edit.duplicate");
    suggest("mode.edit_toggle");
  }
  else if (const PaletteEntry *entry = palette_find("Create Cube")) {
    if (std::none_of(pins.begin(), pins.end(), [&](const Row &row) { return row.name == entry->name; }))
      tools.push_back({entry->name, entry->name, "Create a cube mesh.", refusal(*entry, nullptr, selected_edge), nullptr});
  }

  u.push_id("modeling_toolbar");
  draw_rows(tools);
  if (!pins.empty()) {
    u.label(lay.row(), "Quick Favorites", u.theme.text_bright);
    draw_rows(pins);
  }
  u.pop_id();
  lay.space(u.px(4));
}

}  // namespace bl

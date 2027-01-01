// SPDX-License-Identifier: GPL-2.0-or-later
// The module registry (task 0235, ADR 0073): one row per window kind - its title, icon, group, the stages it belongs to,
// whether a second window may hold one, whether its group folds, its Window menu shortcut - read by the tab strips, the
// Window menu, Add Tab, the palette, the Wheel's modes and the UI file. A new window kind is a row here, a case in
// dock_draw_window, its dock id in workspaces.cpp's comment and the coverage map's table.
#include "editor.h"
#include "retired_windows.h"

namespace bl {

namespace {

using ui::Icon;
constexpr uint32_t kAlways = Editor::FocusAll;
constexpr uint32_t kModel = Editor::FocusCreate | Editor::FocusDraw | Editor::FocusEdit | Editor::FocusCheck | Editor::FocusSnap | Editor::FocusDeform;

/* The order is WindowKind's: the dock strings' ids are these indices (workspaces.cpp). `folds`: in one leaf the kinds
 * of such a group fold into one tab with a strip of members under it. The shortcuts are keymap action ids: the Window menu shows the preset's chord (task 0254). */
const Module kModules[] = {
    {WindowKind::Scene, "Scene", Icon::Grid, "Views", kAlways, true, false, "window.scene"},
    {WindowKind::Game, "Game", Icon::Play, "Views", kAlways, true, false, "window.game"},
    {WindowKind::Hierarchy, "Hierarchy", Icon::Menu, "Scene", kAlways, false, false, "window.hierarchy"},
    {WindowKind::Inspector, "Inspector", Icon::Info, "Scene", kAlways, true, false, "window.inspector"},
    {WindowKind::Project, "Project", Icon::Folder, "Assets", kAlways, false, false, "window.project"},
    {WindowKind::Console, "Console", Icon::Terminal, "Output", kAlways, false, false, "window.console"},
    {WindowKind::Learn, "Learn", Icon::Book, "Learn", kAlways, false, false, "window.learn"},
    {WindowKind::Research, "Research", Icon::Flask, "Learn", kAlways, false, false, "window.research"},  // (retired, task 0034)
    {WindowKind::Profiler, "Profiler", Icon::Chart, "Tools", kAlways, false, true, "window.profiler"},
    {WindowKind::Render, "Render", Icon::Camera, "Output", Editor::FocusLight | Editor::FocusMaterial, false, false, "window.render"},
    {WindowKind::UVEditor, "UV Editor", Icon::Face, "Views", Editor::FocusUV, false, false, "window.uv"},
    {WindowKind::Materials, "Materials", Icon::Eye, "Shading", Editor::FocusMaterial, false, true, nullptr},
    {WindowKind::Tools, "Modeling Tools", Icon::Vertex, "Tools", kModel, false, true, nullptr},
    {WindowKind::Lighting, "Lighting", Icon::Lightbulb, "Shading", Editor::FocusLight, false, true, nullptr},
    {WindowKind::Textures, "Textures", Icon::Paper, "Shading", Editor::FocusMaterial, false, true, nullptr},
    {WindowKind::Rigging, "Rigging", Icon::Move, "Rigging & Animation", Editor::FocusRig, false, true, nullptr},
    {WindowKind::Animation, "Animation", Icon::Step, "Rigging & Animation", Editor::FocusRig, false, true, nullptr},
    {WindowKind::Sequencer, "Sequencer", Icon::Play, "Rigging & Animation", Editor::FocusRig, false, true, nullptr},
    {WindowKind::LiveLink, "Live Link", Icon::Globe, "Tools", Editor::FocusRig, false, true, nullptr},
    {WindowKind::Editing, "Editing", Icon::Eye, "Output", Editor::FocusMaterial, false, false, nullptr},
    {WindowKind::MyTools, "My Tools", Icon::Grid, "Yours", kAlways, false, false, nullptr},
    {WindowKind::Draw, "Draw", Icon::Paper, "Views", 0, false, false, nullptr},  // retired, ADR 0255
    {WindowKind::Layers, "Layers", Icon::Menu, "Scene", 0, false, false, nullptr},  // retired, ADR 0255
    {WindowKind::History, "History", Icon::Step, "Scene", kAlways, false, false, "window.history"},  // (task 0254)
    {WindowKind::Board, "Board", Icon::Grid, "Views", Editor::FocusReference, false, false, nullptr},  // (task 0299: the reference board)
    {WindowKind::Avatar, "Avatar", Icon::Check, "Rigging & Animation", Editor::FocusRig, false, true, nullptr},  // (round 356: the VRChat avatar module)
    {WindowKind::VersionControl, "Version Control", Icon::Folder, "Assets", kAlways, false, false, nullptr},
    {WindowKind::Network, "Network", Icon::Globe, "Tools", kAlways, false, false, nullptr},
};
static_assert(sizeof(kModules) / sizeof(kModules[0]) == (size_t)WindowKind::Count, "a module per window kind");

}  // namespace

bool retired_drawing_window_command(const std::string &line) {
  const auto t = split_ws(to_lower(line));
  if (t.size() < 2) return false;
  if (t[0] == "layout" || t[0] == "layout:")
    return t[1] == "drawing" && (t.size() == 2 || (t.size() == 4 && t[2] == "with" && t[3] == "references"));
  if (t[0] == "window") return t[1] == "draw" || t[1] == "layers";
  if (t[1] == "window") return t[0] == "draw" || t[0] == "layers";
  return t[0] == "dock" && t.size() >= 3 && (t[1] == "move" || t[1] == "duplicate") &&
         (t[2] == "draw" || t[2] == "layers");
}

bool retired_board_command(const std::string &line) {
  const auto t = split_ws(to_lower(line));
  return t.size() >= 2 && t[0] == "board" && (t[1] == "newpaper" || t[1] == "openpaper");
}

const Module &module_of(WindowKind k) { return kModules[(int)k]; }

const Module *modules(int &count) {
  count = (int)WindowKind::Count;
  return kModules;
}

const char *window_title(WindowKind k) { return module_of(k).name; }
ui::Icon window_icon(WindowKind k) { return module_of(k).icon; }

}  // namespace bl

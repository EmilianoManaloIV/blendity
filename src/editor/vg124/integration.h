// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/vg124/model.h"
#include "browser.h"
#include "commands.h"
#include "generate.h"
#include "inspector.h"
#include "pick.h"
#include "trace.h"

namespace bl {
class Editor;
namespace ui { class Context; }
namespace vg124 {

enum class EditorPage { Browser, Manage, Inspector, Trace, Pick, Generate };

struct EditorState {
  bool focus = false, open = false, overlay = false, floor_filter = false;
  float floor_y = 0;
  GroupId active = 0;
  EditorPage page = EditorPage::Browser;
  GroupCommandState commands;
  BrowserState browser;
  InspectorState inspector;
  TraceState trace;
  PickState pick;
  GenerateState generate;
};

EditorState &editor_state(Editor &editor);
void open_editor(Editor &editor, EditorPage page = EditorPage::Browser, GroupId active = 0);
void close_editor(Editor &editor);
void draw_editor(Editor &editor, ui::Context &u, Recti r);

}  // namespace vg124
}  // namespace bl

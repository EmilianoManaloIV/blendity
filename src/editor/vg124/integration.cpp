// SPDX-License-Identifier: GPL-2.0-or-later
#include "integration.h"

#include "../editor.h"

namespace bl::vg124 {

EditorState &editor_state(Editor &editor) { return editor.volumes_; }

void open_editor(Editor &editor, EditorPage page, GroupId active) {
  auto &state = editor_state(editor);
  if (active) state.active = active;
  state.open = state.focus = true;
  if (state.page == EditorPage::Pick && page != state.page) cancel_pick(state.pick);
  state.page = page;
  editor.dock_open(WindowKind::Inspector);
  editor.ui_.redraw = true;
}

void close_editor(Editor &editor) {
  auto &state = editor_state(editor);
  if (!state.open) return;
  if (editor.volume_auditioning()) editor.toggle_volume_audition();
  cancel_generate(state.generate);
  cancel_pick(state.pick);
  state.open = state.focus = false;
  editor.ui_.focus_release();
  editor.ui_.redraw = true;
}

void draw_editor(Editor &editor, ui::Context &u, Recti r) {
  auto &state = editor_state(editor);
  if (state.active && !find_group(editor.scene().volume_groups, state.active)) state.active = 0;
  r = r.shrink(u.px(4));
  if (r.w <= 0 || r.h <= 0) return;
  if (state.focus && !u.any_popup_open()) {
    u.focus_first_in(r);
    state.focus = false;
  }
  u.push_id("volume_groups");
  const int row = u.row_h() + u.px(3);
  auto cell = [&](int y, int x) {
    const int left = x * r.w / 3, right = (x + 1) * r.w / 3;
    return Recti{r.x + left, r.y + y * row, right - left - u.px(2), u.row_h()};
  };
  const auto previous = state.page;
  auto tab = [&](int y, int x, const char *name, EditorPage page) {
    if (u.button(cell(y, x), name, state.page == page)) state.page = page;
  };
  tab(0, 0, "Browse", EditorPage::Browser);
  tab(0, 1, "Manage", EditorPage::Manage);
  tab(0, 2, "Inspector", EditorPage::Inspector);
  tab(1, 0, "Pick", EditorPage::Pick);
  tab(1, 1, "Generate", EditorPage::Generate);
  tab(1, 2, "Trace", EditorPage::Trace);
  if (previous == EditorPage::Pick && (state.page != previous || !editor.volume_editable()))
    cancel_pick(state.pick);
  if (u.button(cell(2, 0), "Overlay", state.overlay)) state.overlay = !state.overlay;
  if (state.page == EditorPage::Inspector && editor.volume_editable()) {
    if (u.button(cell(2, 1), editor.volume_auditioning() ? "Stop audio" : "Audition"))
      editor.toggle_volume_audition();
    u.tooltip("Preview one second of audio at the active camera. Map WAV files in ProjectSettings/VolumeAudio.json.");
  } else {
    if (editor.volume_auditioning()) editor.toggle_volume_audition();
    u.label(cell(2, 1), "Volumes", u.theme.text_dim, ui::Align::Center);
  }
  if (u.button(cell(2, 2), "Close")) close_editor(editor);
  r.y += 3 * row;
  r.h -= 3 * row;
  if (state.open && r.h > 0) {
    u.push_id(static_cast<unsigned>(state.page));
    if ((state.page == EditorPage::Pick || state.page == EditorPage::Generate ||
         state.page == EditorPage::Manage) && !editor.volume_editable())
      u.label(r, "Requires a writable scene in Object Mode outside Play.");
    else {
      switch (state.page) {
        case EditorPage::Browser: draw_browser(editor, u, r, state.browser); break;
        case EditorPage::Manage:
          // Select all can be used before Pick has drawn. Both pages share the same scene selection.
          if (state.pick.scene != &editor.scene()) {
            state.pick = {};
            state.pick.scene = &editor.scene();
          }
          draw_group_commands(editor, u, r);
          break;
        case EditorPage::Inspector: draw_inspector(editor, u, r, state.inspector, state.active); break;
        case EditorPage::Trace: draw_trace(editor, u, r, state.trace, state.active); break;
        case EditorPage::Pick: draw_pick(editor, u, r, state.pick); break;
        case EditorPage::Generate: draw_generate(editor, u, r, state.generate); break;
      }
    }
    u.pop_id();
  }
  u.pop_id();
}

}  // namespace bl::vg124

// SPDX-License-Identifier: GPL-2.0-or-later
// Legacy drawing data is still rendered into Board and Sequencer pictures.
#include "editor.h"

#include "../scene/scene.h"

#include <cmath>

namespace bl {

/* The tool's pixels to the screen's: turned and flipped about the fit rect's centre, then panned. */
Canvas::Xform Editor::pad_to_screen() const {
  const float c = std::cos(pad_.angle * kDeg2Rad), s = std::sin(pad_.angle * kDeg2Rad), fx = pad_.flip ? -1.0f : 1.0f;
  Canvas::Xform m;
  m.a = c * fx, m.b = -s, m.c = s * fx, m.d = c;
  const Vec2 o = pad_center_;
  m.tx = o.x + pad_.pan_x - (m.a * o.x + m.b * o.y);
  m.ty = o.y + pad_.pan_y - (m.c * o.x + m.d * o.y);
  return m;
}

/* The screen's pixels to the tool's (the map above has orthonormal columns: its inverse is its transpose). */
Canvas::Xform Editor::pad_from_screen() const {
  const Canvas::Xform f = pad_to_screen();
  Canvas::Xform m;
  m.a = f.a, m.b = f.c, m.c = f.b, m.d = f.d;
  m.tx = -(m.a * f.tx + m.b * f.ty);
  m.ty = -(m.c * f.tx + m.d * f.ty);
  return m;
}

Recti Editor::sketch_screen_rect(const Recti &view) const { return view; }
float Editor::sketch_zoom() const { return sketch_thumb_scale_; }
bool Editor::sketch_in_world() const { return false; }

// The original window ID can still occur in a saved layout.
void Editor::draw_draw_window(const Recti &r) { ui_.canvas.fill_rect(r, ui_.theme.panel); }
void Editor::pad_retire_hidden() {}
void Editor::pad_finish_input(bool) {}
bool Editor::draw_source_command(const std::string &) { return false; }

}  // namespace bl

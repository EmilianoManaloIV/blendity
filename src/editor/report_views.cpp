// SPDX-License-Identifier: GPL-2.0-or-later
#include "report_views.h"
#include "report_store.h"
#include "../core/diagnostic_events.h"

#include <ctime>

namespace bl::reports {
namespace {
struct View {
  bool showing = false, settings = false, deleting = false, reset = false;
  int height = 0;
  std::string status, selected;
  diagnostics::Limits limits;
  History reports;
};

View view;

void select(const std::string &id) {
  view.status.clear();
  view.deleting = false;
  view.selected = id;
  view.settings = false;
  view.reset = true;
}

void load() {
  view.reports.load();
  view.limits = diagnostics::limits();
  for (const auto &r : view.reports.records) {
    if (r.fresh) {
      select(r.id);
      break;
    }
  }
}

void copy(ui::Context &u, const std::string &text) {
  view.status = "Clipboard unavailable. Try copying again.";
  if (!u.clipboard_set || !u.clipboard_get || text.empty()) return;
  u.clipboard_set(text);
  if (u.clipboard_get() == text) view.status = "Copied";
}

void show_text(ui::Context &u, ui::Layout &layout, const std::string &text) {
  for (const auto &line : u.wrap_lines(text, std::max(1, layout.area.w - u.px(8))))
    u.label(layout.row(u.font.line_height()), text.substr(line.first, line.second - line.first));
}

void setting(ui::Context &u, ui::Layout &layout, const char *name, int &value, int min, int max) {
  u.label(layout.row(), name);
  u.int_field(u.id(name), layout.row(), value, min, max);
}

void settings(ui::Context &u, ui::Layout &layout) {
  auto &h = view.reports;
  setting(u, layout, "Keep reports (days)", h.days, 1, 3650);
  setting(u, layout, "Report storage (MiB)", h.mib, 1, 4096);
  show_text(u, layout, "Pinned reports stay until you remove them. New reports stay until dismissed.");
  auto &l = view.limits;
  setting(u, layout, "Recent operations (minutes)", l.minutes, 0, 1440);
  setting(u, layout, "Operation count", l.count, 0, 1000);
  setting(u, layout, "Operation storage (KiB)", l.kib, 0, 1024);
  setting(u, layout, "Diagnostic detail (0 to 2)", l.detail, 0, 2);
  show_text(u, layout, "Zero disables recording.");
  if (u.button(layout.row(), "Apply Limits")) {
    diagnostics::configure(l.minutes, l.count, l.kib, l.detail);
    h.save_limits();
    select({});
    view.status = h.failed ? "Could not save report limits" : "Limits applied";
  }
}

void report(ui::Context &u, ui::Layout &layout, Record &r) {
  const std::string text = redact(r.text);
  if (u.button(layout.row(), "Copy Report")) copy(u, text);
  // Consume only after a viewer has reached the selected report. A failed
  // window launch or the immediate helper must leave the alert pending.
  if (r.fresh && !view.reports.dismiss(r)) view.status = "Could not dismiss alert";
  if (u.button(layout.row(), r.pinned ? "Unpin" : "Pin")) {
    if (!view.reports.pin(r)) view.status = "Could not update pin";
    else view.status = r.pinned ? "Pinned" : "Unpinned";
  }
  if (u.button(layout.row(), view.deleting ? "Confirm Delete" : "Delete Report")) {
    if (!view.deleting) view.deleting = true;
    else if (!view.reports.erase(r)) view.status = "Could not delete report";
    else {
      select({});
      load();
      return;
    }
  }
  if (view.deleting && u.button(layout.row(), "Cancel Deletion")) view.deleting = false;
  show_text(u, layout, text);
  show_text(u, layout, "Names removed from saved reports cannot be recovered.");
}

void history(ui::Context &u, ui::Layout &layout) {
  const auto cells = u.button_cells(layout, {"History", "Limits", "Refresh"});
  if (u.button(cells[0], "History")) select({});
  if (u.button(cells[1], "Limits")) {
    select({});
    view.settings = true;
  }
  if (u.button(cells[2], "Refresh")) {
    select({});
    load();
  }
  auto &h = view.reports;
  if (h.over_budget) show_text(u, layout, "Pinned and new reports exceed the storage limit.");
  if (h.failed) show_text(u, layout, "Could not update report storage.");
  if (view.settings) return settings(u, layout);
  for (auto &r : h.records)
    if (r.id == view.selected) return report(u, layout, r);
  if (h.records.empty()) u.label(layout.row(), "No crash reports");
  for (const auto &r : h.records) {
    const auto date = std::time_t(r.timestamp);
    const auto *local = std::localtime(&date);
    char time[32] = {};
    if (local) std::strftime(time, sizeof(time), "%Y-%m-%d %H:%M", local);
    const std::string label = std::string(r.fresh ? "New  " : "") + (r.pinned ? "Pinned  " : "") +
                              time + "  " + r.id;
    if (u.button(layout.row(), label)) select(r.id);
  }
}
}  // namespace

void close() { view = {}; }

void open() {
  close();
  view.showing = view.reset = true;
  load();
}

bool pending() {
  History h;
  h.load();
  for (const auto &record : h.records)
    if (record.fresh) return true;
  return false;
}

bool visible() { return view.showing; }

void draw(ui::Context &u, Recti area) {
  if (!visible() || area.w < u.px(60) || area.h < 2 * u.row_h()) return;
  u.push_id("Reports");
  u.canvas.fill_rect(area, u.theme.panel);
  ui::Layout head{area, area.y, 0, u.row_h() + u.px(4), u.px(4)};
  const auto cells = u.button_cells(head, {"Close", "Crash reports"});
  u.label(cells[1], "Crash reports", u.theme.text_bright);
  if (u.button(cells[0], "Close") || u.in.chord(platform::KEY_ESCAPE, 0)) {
    u.stop_editing();
    close();
    u.redraw = true;
    u.pop_id();
    return;
  }
  if (!view.status.empty()) u.label(head.row(), view.status, u.theme.text_bright);
  const Recti body{area.x, head.y, area.w, area.bottom() - head.y};
  const auto scroll = u.id("Report body");
  if (view.reset) u.scroll_to(scroll, 0);
  const int offset = u.begin_scroll(scroll, body, view.height);
  ui::Layout layout{body, body.y - offset, 0, head.row_h, head.spacing};
  layout.area.w -= u.px(12);
  view.reset = false;
  history(u, layout);
  const int height = layout.y + offset - body.y;
  if (height != view.height || view.reset) u.redraw = true;
  view.height = height;
  u.end_scroll();
  u.pop_id();
}
}  // namespace bl::reports

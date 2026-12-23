// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_compare_ui.h"
#include "../../core/json.h"
#include "../ui.h"

#include <algorithm>
#include <cmath>

namespace bl::ll125 {
namespace {
constexpr const char *names[] = {"Blendity", "Unity", "Unreal", "Godot", "Blender"};

size_t application(LookProfile p) {
  using P = LookProfile;
  switch (p) {
  case P::Blendity:
    return 0;
  case P::UnityBuiltin:
  case P::UnityUrp:
  case P::UnityHdrp:
    return 1;
  case P::UnrealLumen:
  case P::UnrealStatic:
  case P::UnrealPath:
    return 2;
  case P::GodotForwardPlus:
  case P::GodotMobile:
  case P::GodotCompatibility:
    return 3;
  case P::BlenderEevee:
  case P::BlenderCycles:
    return 4;
  default:
    return 5;
  }
}

std::string result_label(const CameraDifference &d) {
  switch (d.status) {
  case CompareStatus::ColorOnly:
    return "Color only";
  case CompareStatus::Ready:
    return "Measured";
  case CompareStatus::Cancelled:
    return "Cancelled";
  case CompareStatus::Empty:
    return "Empty mask";
  case CompareStatus::Unsupported:
    return "Unsupported";
  case CompareStatus::Mismatch: {
    constexpr const char *why[] = {"match",  "invalid", "scene",    "time",    "crop",    "eye",
                                   "camera", "output",  "exposure", "filters", "sampling"};
    return std::string("Mismatch: ") + why[int(d.mismatch)];
  }
  default:
    return "Invalid image or mask";
  }
}

void metadata(JsonWriter &j, const LookCapture &a) {
  j.key("capture")
      .obj()
      .key("version")
      .integer(a.version)
      .key("profile")
      .integer(int(a.profile))
      .key("build")
      .str(a.build)
      .key("hardware")
      .str(a.hardware)
      .key("image")
      .str(a.image)
      .key("scene")
      .str(a.scene)
      .key("revision")
      .str(a.revision)
      .key("camera")
      .str(a.camera)
      .key("pose")
      .str(a.pose)
      .key("frame")
      .integer(a.frame)
      .key("time_us")
      .integer(a.time_us)
      .key("seed")
      .str(std::to_string(a.seed))
      .key("width")
      .integer(a.width)
      .key("height")
      .integer(a.height)
      .key("crop")
      .arr();
  for (int n : a.crop)
    j.integer(n);
  j.end()
      .key("eye")
      .integer(int(a.eye))
      .key("projection")
      .integer(int(a.projection))
      .key("near_m")
      .num(a.near_m)
      .key("far_m")
      .num(a.far_m)
      .key("lens")
      .num(a.lens)
      .key("sensor_mm")
      .num(a.sensor_mm)
      .key("pixel_aspect")
      .num(a.pixel_aspect)
      .key("shift_x")
      .num(a.shift_x)
      .key("shift_y")
      .num(a.shift_y)
      .key("output")
      .str(a.output == LookOutput::Linear ? "linear" : "display")
      .key("exposure_ev")
      .num(a.exposure_ev)
      .key("color_space")
      .str(a.color_space)
      .key("view")
      .str(a.view)
      .key("filters")
      .arr();
  for (const auto &f : a.filters)
    j.str(f);
  j.end().key("quality").str(a.quality).key("jitter").str(a.jitter).key("denoise").str(a.denoise).end();
}
} // namespace

void CompareWorkspace::prepare(std::array<CompareInput, 5> inputs, const std::atomic_bool *cancel) {
  views_ = {};
  copy_ = false;
  object_ = 0;
  const auto &ref = views_[0];
  for (size_t i = 0; i < views_.size(); ++i) {
    auto &v = views_[i];
    auto &in = inputs[i];
    v.frame = std::move(in.frame);
    const auto &a = v.frame.look;
    if (v.frame.pixels.empty())
      continue;
    v.label = "Invalid capture";
    if (!valid_look(a) || application(a.profile) != i || size_t(a.crop[2]) * a.crop[3] != v.frame.pixels.size())
      continue;
    if (in.stale ||
        (i && ref.visible && a.scene == ref.frame.look.scene && a.revision != ref.frame.look.revision)) {
      v.label = "Stale";
      continue;
    }
    if (i == 0) {
      v.visible = true;
      v.label = "Reference";
      continue;
    }
    if (!ref.visible) {
      v.label = "No current reference";
      continue;
    }
    v.difference = compare_frames(ref.frame, v.frame, in.mask, cancel);
    v.label = result_label(v.difference);
    v.visible = v.difference.status == CompareStatus::Ready || v.difference.status == CompareStatus::ColorOnly;
    if (!v.visible)
      continue;
    for (auto &o : in.objects) {
      if (o.source.profile == a.profile && !o.source.object.empty() && !o.receiver.empty())
        v.objects.push_back(std::move(o));
    }
  }
}

std::string CompareWorkspace::status(size_t i) const { return i < views_.size() ? views_[i].label : "Unknown"; }

std::string CompareWorkspace::report() const {
  JsonWriter j;
  j.obj().key("version").integer(1).key("views").arr();
  for (size_t i = 0; i < views_.size(); ++i) {
    const auto &v = views_[i];
    j.obj().key("app").str(names[i]).key("status").str(v.label);
    if (valid_look(v.frame.look))
      metadata(j, v.frame.look);
    const auto &d = v.difference;
    if (i && v.visible) {
      j.key("metrics").obj().key("samples").integer(d.samples);
      if (d.status == CompareStatus::Ready) {
        j.key("silhouette_fraction").num(d.silhouette_fraction).key("overlap").integer(d.overlap);
        if (d.overlap)
          j.key("mean_depth_m").num(d.mean_depth_m);
      }
      if (v.frame.look.output == LookOutput::Linear) {
        j.key("mean_abs_y").num(d.mean_abs_y).key("nonblack").integer(d.nonblack);
        if (d.nonblack)
          j.key("median_relative_y").num(d.median_relative_y);
      } else
        j.key("median_delta_e").num(d.median_delta_e);
      j.end().key("diagnostics").arr();
      // Object keys stay local to this project.
      for (const auto &o : v.objects)
        j.str(diagnostic_summary(o.source));
      j.end();
    }
    j.end();
  }
  j.end().end();
  return j.out;
}

uint32_t CompareWorkspace::pixel(size_t i, double x, double y) const {
  constexpr uint32_t blank = 0xff242730;
  if (i >= views_.size() || !views_[i].visible || !(x >= 0 && x < 1 && y >= 0 && y < 1))
    return blank;
  const auto &v = views_[i];
  const auto &c = v.frame.look.crop;
  const int col = std::clamp(int((x_ + (x - .5) / zoom_) * c[2]), 0, c[2] - 1);
  const int row = std::clamp(int((y_ + (y - .5) / zoom_) * c[3]), 0, c[3] - 1);
  const size_t k = size_t(row) * c[2] + col;
  const bool linear = v.frame.look.output == LookOutput::Linear;
  if (i && mode_ == Mode::Heat) {
    const auto &h = v.difference.heat[k];
    if (!h.selected)
      return blank;
    if (h.silhouette)
      return 0xffffff00;
    return Color::rgba(h.color / (linear ? 1.f : 10.f), 0, h.depth_m);
  }
  const auto &p = (mode_ == Mode::Wipe && x < wipe_ * .1 ? views_[0] : v).frame.pixels[k];
  auto channel = [linear](float a) {
    if (!std::isfinite(a))
      return 0.f;
    return linear ? std::sqrt(std::clamp(a, 0.f, 1.f)) : a;
  };
  return Color::rgba(channel(p.r), channel(p.g), channel(p.b));
}

const ObjectDifference *CompareWorkspace::selected() const {
  const auto &rows = views_[peer_].objects;
  return object_ < rows.size() ? &rows[object_] : nullptr;
}

bool CompareWorkspace::command(const std::string &a) {
  if (a == "toggle") {
    open_ = !open_;
    return true;
  }
  if (a == "copy") {
    copy_ = true;
    return true;
  }
  if (a == "zoom+")
    zoom_ = std::min(64, zoom_ * 2);
  else if (a == "zoom-")
    zoom_ = std::max(1, zoom_ / 2);
  else if (a == "left")
    x_ -= .5 / zoom_;
  else if (a == "right")
    x_ += .5 / zoom_;
  else if (a == "up")
    y_ -= .5 / zoom_;
  else if (a == "down")
    y_ += .5 / zoom_;
  else if (a == "reset") {
    zoom_ = 1;
    wipe_ = 5;
    mode_ = Mode::Normal;
  } else if (a == "heat")
    mode_ = Mode::Heat;
  else if (a == "normal")
    mode_ = Mode::Normal;
  else if (a == "wipe+" || a == "wipe-") {
    mode_ = Mode::Wipe;
    wipe_ = std::clamp(wipe_ + (a == "wipe+" ? 1 : -1), 0, 10);
  } else if (a == "next" || a == "previous") {
    const bool forward = a == "next";
    for (int step = 0; step < 4; ++step) {
      const size_t n = views_[peer_].objects.size();
      if (forward && object_ + 1 < n) {
        ++object_;
        break;
      }
      if (!forward && object_) {
        --object_;
        break;
      }
      peer_ = 1 + (peer_ - 1 + (forward ? 1 : 3)) % 4;
      const size_t count = views_[peer_].objects.size();
      object_ = forward || !count ? 0 : count - 1;
      if (count)
        break;
    }
  } else
    return false;
  x_ = std::clamp(x_, .5 / zoom_, 1 - .5 / zoom_);
  y_ = std::clamp(y_, .5 / zoom_, 1 - .5 / zoom_);
  open_ = true;
  return true;
}

void draw_compare_ui(ui::Context &u, ui::Layout &lay, CompareWorkspace &w) {
  using Mode = CompareWorkspace::Mode;
  if (u.button(lay.row(), "Compare captures", w.open_))
    w.command("toggle");
  if (w.open_ && u.button(lay.row(), u.clipboard_set ? "Copy JSON report" : "Clipboard unavailable") &&
      u.clipboard_set)
    w.command("copy");
  if (w.copy_) {
    w.copy_ = false;
    if (u.clipboard_set)
      u.clipboard_set(w.report());
  }
  if (!w.open_)
    return;
  const int width = std::max(1, lay.area.w - lay.indent);
  const int columns = std::clamp(width / std::max(1, u.px(86)), 1, 6);
  int col = 0;
  Recti row;
  auto control = [&](const char *label, const char *action, bool active = false) {
    if (!col)
      row = lay.row();
    const int stride = width / columns;
    Recti r{row.x + stride * col, row.y, std::max(1, stride - 2), row.h};
    if (u.button(r, label, active))
      w.command(action);
    col = (col + 1) % columns;
  };
  control("Zoom +", "zoom+");
  control("Zoom -", "zoom-");
  control("Left", "left");
  control("Right", "right");
  control("Up", "up");
  control("Down", "down");
  control("Normal", "normal", w.mode_ == Mode::Normal);
  control("Wipe -", "wipe-");
  control("Wipe +", "wipe+");
  control("Heat", "heat", w.mode_ == Mode::Heat);
  control("Reset", "reset");
  u.label(lay.row(),
          std::to_string(w.zoom_) + "x  " +
              (w.mode_ == Mode::Wipe ? "Reference left " + std::to_string(w.wipe_ * 10) + "%" : "Shared zoom"));
  if (w.mode_ == Mode::Heat) {
    u.label(lay.row(), "Red: color   Blue: depth");
    u.label(lay.row(), "Yellow: silhouette   Gray: masked");
  }

  const int across = std::clamp(width / std::max(1, u.px(200)), 1, 5);
  const int stride = width / across;
  const int height = std::clamp(stride * 9 / 16, 1, 180);
  Recti title, picture, info;
  Image preview;
  for (size_t i = 0; i < w.views_.size(); ++i) {
    if (i % across == 0) {
      title = lay.row();
      picture = lay.row(height);
      info = lay.row();
    }
    auto cell = [&](Recti r) {
      r.x += int(i % across) * stride;
      r.w = std::max(1, stride - 3);
      return r;
    };
    const auto &v = w.views_[i];
    if (i == 0)
      u.label(cell(title), names[i]);
    else if (u.button(cell(title),
                      std::string(names[i]) +
                          (v.difference.status == CompareStatus::ColorOnly ? " (color only)" : ""),
                      i == w.peer_)) {
      w.peer_ = i;
      w.object_ = 0;
    }
    const Recti box = cell(picture);
    u.panel_bg(box, 0xff16181d);
    if (!v.visible) {
      u.label(cell(info), v.label, u.theme.accent);
      continue;
    }
    const auto &a = v.frame.look;
    const auto &d = v.difference;
    const bool linear = a.output == LookOutput::Linear;
    u.label(cell(info), i ? (linear ? "Mean |Y| error " + std::to_string(d.mean_abs_y)
                                    : "Median dE00 " + std::to_string(d.median_delta_e))
                          : (linear ? "Linear (sqrt preview)" : "Display"));
    if (box.intersect(u.canvas.clip()).empty())
      continue;
    const double ratio = double(a.crop[2]) / a.crop[3] * a.pixel_aspect;
    const int pw = int(std::clamp(ratio * height, 1., double(std::min(box.w, 320))));
    const int ph = int(std::clamp(pw / ratio, 1., double(height)));
    preview.resize(pw, ph);
    for (int y = 0; y < ph; ++y)
      for (int x = 0; x < pw; ++x)
        preview.row(y)[x] = w.pixel(i, (x + .5) / pw, (y + .5) / ph);
    u.canvas.blit(preview, box.x + (box.w - pw) / 2, box.y + (box.h - ph) / 2);
  }
  col = 0;
  control("Previous", "previous");
  control("Next", "next");
  const auto *o = w.selected();
  u.label(lay.row(), std::string(names[w.peer_]) + (o ? " difference" : " - no object diagnostics"));
  if (!o)
    return;
  auto detail = [&](const std::string &line) {
    for (const auto &[begin, end] : u.wrap_lines(line, std::max(1, width - u.px(10))))
      u.label(lay.row(), line.substr(begin, end - begin));
  };
  detail("Source: " + o->source.object);
  detail("Receiver: " + o->receiver);
  detail(diagnostic_summary(o->source));
  for (const auto &remedy : o->source.remedies)
    detail(remedy);
}
} // namespace bl::ll125

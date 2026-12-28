// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_compare_ui.h"
#include "../../core/json.h"
#include "../ui.h"

#include "../../core/net.h"
#include <filesystem>
#include <fstream>
#include <set>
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

bool capture_file(const std::filesystem::path &path, size_t limit, std::string &out) {
  namespace disk = std::filesystem;
  std::error_code ec;
  if (!disk::is_regular_file(disk::symlink_status(path, ec))) return false;
  auto n = disk::file_size(path, ec);
  if (ec || !n || n > limit) return false;
  std::ifstream stream(path, std::ios::binary);
  out.resize(size_t(n));
  return stream.read(out.data(), std::streamsize(n)) && stream.peek() == EOF && !stream.bad();
}

bool conflicting_v1_fields(const Json &record) {
  std::set<std::string_view> keys;
  for (const auto &field : record.obj)
    if (field.first == "sampler" || field.first == "seed_state" || !keys.insert(field.first).second)
      return true;
  return false;
}

bool display_capture(const Json &j, const std::filesystem::path &file, CameraFrame &frame) {
  static constexpr const char *profiles[] = {"Unknown", "Blendity", "UnityBuiltin", "UnityUrp", "UnityHdrp",
      "UnrealLumen", "UnrealStatic", "UnrealPath", "GodotForwardPlus", "GodotMobile",
      "GodotCompatibility", "BlenderEevee", "BlenderCycles"};
  auto &c = frame.look;
  for (unsigned i = 1; i < std::size(profiles); ++i)
    if (j["profile"].str == profiles[i]) c.profile = LookProfile(i);
  if (j["version"].number() != 1 || j["output"].str != "Display" || j["color_space"].str != "sRGB" ||
      j["filters"].type != Json::Arr || j["crop"].size() != 4) return false;
  for (const char *key : {"width", "height", "frame", "time_us", "seed"}) {
    const double n = j[key].number(-1);
    if (!(n >= 0 && n <= 9007199254740991. && n == std::floor(n))) return false;
  }
  if (j["width"].num > 1920 || j["height"].num > 1080) return false;
  c.version = 1;
  c.width = j["width"].integer();
  c.height = j["height"].integer();
  c.crop = {0, 0, c.width, c.height};
  for (int i = 0; i < 4; ++i)
    if (j["crop"][i].number(-1) != c.crop[i]) return false;
  c.frame = int64_t(j["frame"].num);
  c.time_us = int64_t(j["time_us"].num);
  c.seed = uint64_t(j["seed"].num);
  c.build = j["build"].str;
  c.hardware = j["hardware"].str;
  c.scene = j["scene"].str;
  c.revision = j["revision"].str;
  c.image = j["image"].str;
  c.camera = j["camera"].str;
  c.pose = j["pose"].str;
  c.eye = j["eye"].str == "Mono" ? LookEye::Mono : j["eye"].str == "Left" ? LookEye::Left :
          j["eye"].str == "Right" ? LookEye::Right : LookEye::Unknown;
  if (j["projection"].str == "Perspective") c.projection = LookProjection::Perspective;
  if (j["projection"].str == "Orthographic") c.projection = LookProjection::Orthographic;
  for (const char *key : {"near_m", "far_m", "lens", "sensor_mm", "pixel_aspect", "shift_x", "shift_y", "exposure_ev"})
    if (j[key].type != Json::Num || !std::isfinite(j[key].num)) return false;
  c.near_m = j["near_m"].num;
  c.far_m = j["far_m"].num;
  c.lens = j["lens"].num;
  c.sensor_mm = j["sensor_mm"].num;
  c.pixel_aspect = j["pixel_aspect"].num;
  c.shift_x = j["shift_x"].num;
  c.shift_y = j["shift_y"].num;
  c.exposure_ev = j["exposure_ev"].num;
  c.output = LookOutput::Display;
  c.color_space = "sRGB";
  c.view = j["view"].str;
  c.quality = j["quality"].str;
  c.jitter = j["jitter"].str;
  c.denoise = j["denoise"].str;
  for (const auto &filter : j["filters"].arr) c.filters.push_back(filter.str);
  if (!valid_look(c)) return false;
  std::string rgb;
  const auto bytes = size_t(c.width) * c.height * 3;
  if (!capture_file(file, bytes, rgb) || rgb.size() != bytes || net::sha256(rgb) != c.image) return false;
  frame.has_depth = false;
  frame.pixels.reserve(bytes / 3);
  const auto *data = reinterpret_cast<const unsigned char *>(rgb.data());
  for (size_t i = 0; i < bytes; i += 3)
    frame.pixels.push_back({data[i] / 255.f, data[i + 1] / 255.f, data[i + 2] / 255.f});
  return true;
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

bool load_capture_pair(const std::string &dir, std::array<CompareInput, 5> &inputs) {
  auto path = std::filesystem::u8path(dir);
  std::string bytes;
  if (dir.empty() || !capture_file(path / "pair.json", 256 * 1024, bytes)) return false;
  JsonParser parser{bytes.data(), bytes.data() + bytes.size()};
  const auto pair = parser.value();
  parser.ws();
  if (!parser.ok || parser.p != parser.e || !pair["locked"].b || conflicting_v1_fields(pair)) return false;
  for (const char *side : {"reference", "destination"}) {
    const auto &entry = pair[side];
    if (conflicting_v1_fields(entry) || conflicting_v1_fields(entry["Display"]) || conflicting_v1_fields(entry["Linear"]))
      return false;
  }
  CameraFrame ref, dst;
  if (!display_capture(pair["reference"]["Display"], path / "reference.Display.rgb", ref) ||
      ref.look.profile != LookProfile::Blendity ||
      !display_capture(pair["destination"]["Display"], path / "destination.Display.rgb", dst)) return false;
  const auto slot = application(dst.look.profile);
  if (!slot || slot >= inputs.size() || !inputs[slot].frame.pixels.empty()) return false;
  auto &first = inputs[0].frame;
  if (first.pixels.empty()) first = std::move(ref);
  else if (first.look.image != ref.look.image || first.look.build != ref.look.build ||
           first.look.hardware != ref.look.hardware || compare_look(first.look, ref.look) != LookMismatch::Match)
    return false;
  inputs[slot].frame = std::move(dst);
  return true;
}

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
  u.tooltip("Show or hide the reference image and linked camera captures.");
  if (w.open_) {
    if (u.button(lay.row(), u.clipboard_set ? "Copy JSON report" : "Clipboard unavailable") && u.clipboard_set)
      w.command("copy");
    u.tooltip(u.clipboard_set ? "Copy the comparison report as JSON." : "This session has no clipboard service.");
  }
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
  auto control = [&](const char *label, const char *action, const char *hint, bool active = false) {
    if (!col)
      row = lay.row();
    const int stride = width / columns;
    Recti r{row.x + stride * col, row.y, std::max(1, stride - 2), row.h};
    if (u.button(r, label, active))
      w.command(action);
    u.tooltip(hint);
    col = (col + 1) % columns;
  };
  control("Zoom +", "zoom+", "Zoom in on all captures.");
  control("Zoom -", "zoom-", "Zoom out on all captures.");
  control("Left", "left", "Pan left.");
  control("Right", "right", "Pan right.");
  control("Up", "up", "Pan up.");
  control("Down", "down", "Pan down.");
  control("Normal", "normal", "View captures without overlays.", w.mode_ == Mode::Normal);
  control("Wipe -", "wipe-", "Move the comparison boundary left.");
  control("Wipe +", "wipe+", "Move the comparison boundary right.");
  control("Heat", "heat", "Highlight differences in color, depth and silhouette.", w.mode_ == Mode::Heat);
  control("Reset", "reset", "Reset the comparison view.");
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
  control("Previous", "previous", "Inspect the previous object difference.");
  control("Next", "next", "Inspect the next object difference.");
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

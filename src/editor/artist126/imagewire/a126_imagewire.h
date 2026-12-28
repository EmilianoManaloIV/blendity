// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../settings/a126_settings_store.h"
#include "../../../texture/artist126/a126_codec_prepare.h"
#include "../../../scene/ll125/ll125_protocol.h"

#include <cstdlib>

namespace bl::artist126::imagewire {

inline image::Role role(std::string_view slot, bool data) {
  if (slot == "Normal Map") return image::Role::Normal;
  if (slot == "Metallic Map" || slot == "Roughness Map") return image::Role::Mask;
  if (data) return image::Role::Packed;
  return slot == "Base Map" || slot == "Emission Map" ? image::Role::Color : image::Role::LinearColor;
}

inline codec::Request preferences(const settings::Store &store, const std::string &path, image::Role role) {
  codec::Request r;
  r.role = role;
  auto get = [&](const char *key) { return store.get(settings::Scope::Texture, path, key); };
  auto format = get("format"), edge = get("resolution"), compression = get("compression");
  if (format == "png") r.requested = image::Format::PNG;
  if (format == "jpeg") r.requested = image::Format::JPEG;
  if (format == "exr") r.requested = image::Format::EXR;
  if (edge == "original") r.preset = image::Preset::Original;
  else if (!edge.empty() && edge != "auto") {
    r.preset = image::Preset::Custom;
    r.custom_edge = std::atoi(edge.c_str());
  }
  if (!compression.empty() && compression != "auto") r.compression = std::atoi(compression.c_str());
  return r;
}

// texture126 carries PNG at the compatibility ceiling. Other encodings and
// larger limits require positive, versioned opt-ins from the same session.
inline bool receiver(codec::Request &r, const ll125::Offer &offer, const std::string &app) {
  auto has = [&](const char *feature) { return ll125::check(offer, feature, 1).supported; };
  if (!has("texture126")) return false;
  auto &o = r.receiver;
  if (app.find("Unity") == 0) o.destination = image::Destination::Unity;
  else if (app.find("Unreal") == 0) o.destination = image::Destination::Unreal;
  else if (app.find("Blender") == 0) o.destination = image::Destination::Blender;
  else if (app.find("Godot") == 0) o.destination = image::Destination::Godot;
  else return false;
  o.max_edge = has("edge8192") ? 8192 : has("edge4096") ? 4096 : 2048;
  o.jpeg = has("jpeg");
  o.exr = has("hdr126");
  r.exr_zip = has("exrzip");
  r.alpha_supported = has("alpha126");
  return true;
}
}  // namespace bl::artist126::imagewire

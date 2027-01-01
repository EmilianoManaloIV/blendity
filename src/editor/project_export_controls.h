// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "export_session.h"
#include "ui.h"
#include "../core/project_files.h"

namespace bl::project_export {

struct Controls {
  bool open = false, valid = false, attempted = false;
  int group = 0;
  std::string directory, original, error;
  export_session::Session settings;

  bool draw(ui::Context &u, const std::string &root, std::string &raw, bool ready) {
    auto row = [&] { return u.popup_row(u.row_h() + u.px(4)); };
    auto note = [&](const std::string &text) {
      const auto r = row();
      u.label({r.x + u.px(12), r.y, r.w - u.px(24), r.h}, text, u.theme.text_dim);
    };
    auto header = row();
    if (u.record_buttons) u.button_rects["pref:exports"] = header;
    if (!u.foldout(header, "Project exports", open)) {
      attempted = false;
      return false;
    }
    if (!attempted || directory != root || raw != original) {
      attempted = true;
      valid = ready && export_session::load(settings, raw);
      directory = root;
      original = raw;
    }
    if (!valid) {
      note(error.empty() ? "Settings unavailable. Check project and Hub preferences." : error);
      return false;
    }
    static const char *names[] = {"Textures", "Normal maps", "Material maps", "Lightmaps", "Meshes", "Animation", "Renders"};
    static const char *keys[] = {"texture_", "normal_", "material_", "lightmap_", "mesh_", "animation_", "render_"};
    static const char *notes[] = {"PNG keeps alpha. FLOAT EXR requires float pixels and automatic compression.",
      "Choose PNG for normal vectors. JPEG cannot preserve channel precision.",
      "Use PNG for packed alpha and masks. JPEG cannot preserve data channels.",
      "Live Link uses linear HDR. Rebake to reduce atlas size and preserve chart padding.",
      "Adds a shortcut in File > Export. Explicit formats still take priority.",
      "File > Export uses glTF skinning and animation. Live Link uses native clips.",
      "Save Render suggests this format. Use PNG or EXR for alpha, EXR for linear HDR."};
    const auto r = row();
    u.label({r.x + u.px(12), r.y, u.px(140), r.h}, "Asset type");
    u.combo(u.id("project_exports"), {r.x + u.px(160), r.y, u.px(168), r.h}, group, names, 7);
    const std::string prefix = keys[group];
    auto &project = settings.project;
    bool changed = false;
    auto field = [&](const char *label, const std::string &key, std::vector<const char *> options,
                     std::string inherited = {}) {
      const auto id = prefix + key;
      const auto value = project.get(id);
      int selected = 0;
      for (size_t i = 1; i < options.size(); ++i)
        if (value == options[i]) selected = int(i);
      if (!selected && !value.empty()) options[0] = "Custom (use Reset)";
      const auto line = row();
      u.label({line.x + u.px(12), line.y, u.px(148), line.h}, label);
      if (u.combo(u.id(id.c_str()), {line.x + u.px(160), line.y, u.px(168), line.h},
                  selected, options.data(), int(options.size())))
        changed |= selected ? project.set(id, options[selected]) : project.reset(id);
      const auto shared = group == 1 || group == 2 ? project.get("texture_" + key) : std::string{};
      const auto source = !value.empty() ? "Project" : !shared.empty() ? "Textures" : !inherited.empty() ? "Global" : "Exporter";
      const auto result = !value.empty() ? value : !shared.empty() ? shared : inherited;
      u.label({line.x + u.px(340), line.y, line.w - u.px(352), line.h},
              std::string(source) + " / " + (result.empty() ? "default" : result), u.theme.text_dim);
    };
    if (group == 4) field("File > Export", "format", {"Inherit","obj","fbx","glb","gltf","stl","ply","usda"});
    else if (group == 5) field("Rig and clips", "format", {"Inherit","glb","gltf"});
    else if (group == 6) field("Save Render", "format", {"Inherit","png","jpeg","hdr","exr"});
    else {
      const auto &base = group == 3 ? settings.global.lightmap : settings.global.texture;
      if (group == 3) field("Format", "format", {"Inherit","auto","hdr"}, base.format);
      else if (group == 0) field("Format", "format", {"Inherit","auto","png","jpeg","exr"}, base.format);
      else field("Format", "format", {"Inherit","auto","png"}, base.format);
      field("Max edge", "resolution", {"Inherit","auto","original","512","1024","2048","4096","8192"}, base.resolution);
      if (group == 3) field("Compression", "compression", {"Inherit","auto","0"}, base.compression);
      else field("PNG level / JPG quality", "compression", {"Inherit","auto","0","25","50","75","90","100"}, base.compression);
      note("Live Link engine, asset and platform overrides win. Import settings are separate.");
    }
    if (u.button({r.x + u.px(340), r.y, u.px(140), r.h}, "Reset category")) {
      for (const char *key : {"format", "resolution", "compression"})
        if (project.has_override(prefix + key)) changed |= project.reset(prefix + key);
    }
    note(notes[group]);
    if (!error.empty()) note(error);
    if (!changed) return false;
    auto next = project.save();
    if (!project_files::save_artist_settings(root, raw, next, false)) {
      error = "Settings changed or read-only. Reopen the project to refresh.";
      valid = false;
      return false;
    }
    error.clear();
    raw.swap(next);
    original = raw;
    return true;
  }
};

}  // namespace bl::project_export

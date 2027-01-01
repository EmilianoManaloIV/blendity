// SPDX-License-Identifier: GPL-2.0-or-later
#include "hub_versions.h"
#include "project_files.h"

#include <charconv>
#include <filesystem>
#include <string_view>

namespace bl::hub_versions {
namespace {

bool present(const std::string &path) {
  std::error_code error;
  const auto file = std::filesystem::u8path(path);
  if (!file.is_absolute() || !std::filesystem::is_regular_file(file, error)) return false;
  const auto size = std::filesystem::file_size(file, error);
  return !error && size != 0;
}

struct Version {
  unsigned major, minor, patch;
};

bool stable(std::string_view version, Version &out) {
  for (auto *part : {&out.major, &out.minor, &out.patch}) {
    const auto end = version.data() + version.size();
    const auto result = std::from_chars(version.data(), end, *part);
    if (result.ec != std::errc{}) return false;
    if (part == &out.patch) return result.ptr == end;
    if (result.ptr == end || *result.ptr != '.') return false;
    version.remove_prefix(result.ptr + 1 - version.data());
  }
  return false;
}

bool modern(const std::string &version) {
  Version v;
  if (!stable(version, v)) return false;
  if (v.major != 1) return v.major > 1;
  if (v.minor != 2) return v.minor > 2;
  return v.patch >= 7;
}

bool alternative(const std::string &preferred, const std::string &candidate) {
  Version from, to;
  if (!stable(candidate, to)) return false;
  if (preferred.empty()) return true;
  return stable(preferred, from) && from.major == to.major && from.minor == to.minor && to.patch > from.patch;
}

// The 1.2.6 reader rejects the entire project store on an unknown key. Use the
// same atomic settings publisher in a separate directory it never reads.
bool choice_folder(const std::string &project, bool create, std::string &folder) try {
  namespace disk = std::filesystem;
  const auto path = disk::u8path(project) / ".blendity-hub";
  if (create) disk::create_directory(path);
  const auto status = disk::symlink_status(path);
  if (!disk::exists(status)) return !create;
  if (!disk::is_directory(status) || disk::canonical(path) != disk::canonical(path.parent_path()) / path.filename())
    return false;
  folder = path.u8string();
  return true;
} catch (const std::filesystem::filesystem_error &) { return false; }

}  // namespace

Plan resolve(const std::string &project, const std::vector<hub_editors::Editor> &installed,
             const std::vector<releases::Release> &available) {
  Plan plan;
  if (!plan.settings_.read(project)) return plan;
  plan.project_ = project;
  plan.preferred = plan.settings_.get("preferred_version");
  std::string folder;
  if (!choice_folder(project, false, folder)) return plan;
  if (!folder.empty() && !project_files::read_artist_settings(folder, plan.sidecar_)) return plan;
  if (!plan.sidecar_.empty()) {
    project_settings::Store choice;
    if (!choice.load(plan.sidecar_) || !plan.preferred.empty()) return plan;
    plan.preferred = choice.get("preferred_version");
    if (plan.preferred.empty()) return plan;
  }
  const bool extended = plan.settings_.save() != plan.settings_.legacy_payload();
  plan.incompatible_original = extended && !plan.preferred.empty() && !modern(plan.preferred);
  plan.status = Status::Choose;
  for (const auto &editor : installed) {
    if (extended && !modern(editor.version)) continue;
    const bool exact = plan.preferred.empty() ? editor.current : editor.version == plan.preferred;
    if (!exact && !alternative(plan.preferred, editor.version)) continue;
    if (!present(editor.executable)) continue;
    plan.options.push_back(editor);
    if (exact && (plan.chosen_.empty() || editor.current)) {
      plan.chosen_ = editor.executable;
      plan.status = Status::Ready;
    }
  }
  plan.check_releases(available);
  return plan;
}

void Plan::check_releases(const std::vector<releases::Release> &available) {
  install_original = false;
  if (status != Status::Choose || preferred.empty() || incompatible_original) return;
  for (const auto *release : releases::installable(available, releases::platform(), false)) {
    if (release->tag == "v" + preferred && !release->prerelease && releases::checksums(*release)) {
      install_original = true;
      return;
    }
  }
}

const hub_editors::Editor *Plan::selected() const {
  for (const auto &editor : options)
    if (editor.executable == chosen_) return &editor;
  return nullptr;
}

bool Plan::select(const std::string &executable) {
  if (status == Status::Error) return false;
  chosen_ = executable;
  const auto *editor = selected();
  explicit_choice_ = editor && present(executable) &&
                     (preferred.empty() || preferred == editor->version || alternative(preferred, editor->version));
  if (!explicit_choice_) chosen_.clear();
  status = explicit_choice_ ? Status::Ready : Status::Choose;
  return explicit_choice_;
}

bool Plan::requires_backup_offer() const {
  const auto *editor = selected();
  return editor && (preferred.empty() ? !editor->current : preferred != editor->version);
}

bool Plan::remember() {
  const auto *editor = selected();
  if (!explicit_choice_ || !editor || !present(editor->executable)) return false;
  if (!sidecar_.empty() || settings_.save() == settings_.legacy_payload()) {
    project_settings::Store current, choice;
    if (!current.read(project_) || current.save() != settings_.save()) return false;
    if (!choice.load(sidecar_) || !choice.set("preferred_version", editor->version)) return false;
    std::string folder;
    if (!choice_folder(project_, true, folder) ||
        !project_files::save_artist_settings(folder, sidecar_, choice.save())) return false;
    sidecar_ = choice.save();
  } else if (!settings_.set("preferred_version", editor->version) || !settings_.write(project_)) {
    return false;
  }
  incompatible_original = false;
  preferred = editor->version;
  install_original = false;
  explicit_choice_ = false;
  return true;
}

}  // namespace bl::hub_versions

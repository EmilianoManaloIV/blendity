// SPDX-License-Identifier: GPL-2.0-or-later
#include "git_partial.h"
#include "scene.h"

#include <algorithm>
#include <map>
#include <set>
#include <tuple>

namespace bl::git_partial {
namespace {

using Keys = std::set<std::tuple<uint64_t, std::string, scene_git_diff::Kind>>;

Keys keys(const std::vector<Change> &changes) {
  Keys result;
  for (const auto &c : changes) result.emplace(c.object_id, c.component, c.kind);
  return result;
}

bool apply(Scene &target, const Scene &source, const Change &change) {
  auto *to = target.find(change.object_id);
  auto *from = source.find(change.object_id);
  if (!to || !from) return false;
  if (change.component.empty()) {
    if ((to->parent ? to->parent->id : 0) != (from->parent ? from->parent->id : 0)) return false;
    to->name = from->name;
    to->active = from->active;
    return true;
  }
  if (change.component == "$transform") {
    to->set_local(from->local());
    return true;
  }
  auto matches = [&](const auto &c) { return change.component == c->type_name(); };
  auto before = std::find_if(to->components.begin(), to->components.end(), matches);
  auto after = std::find_if(from->components.begin(), from->components.end(), matches);
  if (after == from->components.end()) {
    if (before == to->components.end()) return false;
    to->remove_component(before->get());
  } else if (before == to->components.end()) {
    to->add_component((*after)->clone());
  } else {
    *before = (*after)->clone();
    (*before)->owner = to;
  }
  return true;
}

// Diff rows are keyed by type. Modifier evaluation follows component order.
// For objects receiving additions, project the saved order onto the candidate.
// An unselected deletion has no saved position, so refuse that combination.
bool order_components(GameObject &target, const GameObject &source) {
  std::map<std::string, size_t> rank;
  for (size_t i = 0; i < source.components.size(); ++i)
    rank.emplace(source.components[i]->type_name(), i);
  for (const auto &part : target.components)
    if (!rank.count(part->type_name())) return false;
  std::sort(target.components.begin(), target.components.end(), [&](const auto &a, const auto &b) {
    return rank.at(a->type_name()) < rank.at(b->type_name());
  });
  return true;
}

bool matches_review(const std::string &index, const std::string &bytes, const std::string &saved,
                    const std::vector<Change> &selected) {
  const auto diff = scene_git_diff::compare(index, bytes, saved);
  const auto chosen = keys(selected);
  if (!diff.error.empty() || chosen.size() != selected.size() || keys(diff.staged) != chosen) return false;

  // The remainder must contain exactly the original unselected rows. In
  // particular a newly introduced reorder is an extra object-header change.
  const auto original = scene_git_diff::compare(index, index, saved);
  if (!original.error.empty()) return false;
  auto remaining = keys(original.unstaged);
  for (const auto &key : chosen)
    if (!remaining.erase(key)) return false;
  return keys(diff.unstaged) == remaining && (!remaining.empty() || bytes == saved);
}

bool compose(const std::string &index, const std::string &saved,
             const std::vector<Change> &selected, std::string &bytes) {
  Scene target, source;
  std::string error;
  if (!load_scene_text(index, target, error) || !load_scene_text(saved, source, error)) return false;
  // A permissive loader can drop future fields. Never rewrite a lossy input.
  if (save_scene_text(target, true) != index || save_scene_text(source, true) != saved) return false;
  std::set<uint64_t> additions;
  for (const auto &change : selected) {
    if (!apply(target, source, change)) return false;
    if (change.kind == scene_git_diff::Kind::Added) additions.insert(change.object_id);
  }
  for (auto id : additions)
    if (!order_components(*target.find(id), *source.find(id))) return false;
  bytes = save_scene_text(target, true);
  Scene check;
  if (bytes.empty() || !load_scene_text(bytes, check, error) || save_scene_text(check, true) != bytes)
    return false;

  return matches_review(index, bytes, saved, selected);
}
}  // namespace

project_git::Result stage(project_git::Request request, const std::string &index,
                          const std::string &saved, const std::vector<Change> &selected,
                          const std::atomic<bool> *cancel) {
  project_git::Result failure;
  failure.error = "Save the scene and review the selected changes first.";
  if (!request.editor_ready || request.snapshot.empty() || request.path.empty() || selected.empty())
    return failure;
  constexpr size_t limit = 8 * 1024 * 1024;
  if (index.size() > limit || saved.size() > limit) {
    failure.error = "Scene exceeds the preview limit. Review and stage the whole file instead.";
    return failure;
  }
  const auto review = git_dependencies::review(index, saved, selected);
  if (!review.required.empty()) {
    failure.error = "Review and select required dependencies first.";
    return failure;
  }
  if (!review.ready() || !compose(index, saved, selected, request.partial_candidate)) {
    failure.error = review.error.empty() ? "This selection cannot be staged separately." : review.error;
    failure.error += " Review and stage the whole file instead.";
    return failure;
  }
  request.operation = project_git::Operation::Stage;
  request.paths = {request.path};
  request.partial_index = index;
  request.partial_saved = saved;
  return project_git::execute(request, cancel);
}
}  // namespace bl::git_partial

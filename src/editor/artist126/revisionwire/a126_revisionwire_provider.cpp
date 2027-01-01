// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_revisionwire_provider.h"
#include "../../../core/project_files.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>
#include <utility>

namespace bl::artist126::revisionwire {
namespace {
namespace disk = std::filesystem;
using Path = disk::path;

std::string token() {
  std::random_device rng;
  std::string result;
  for (int i = 0; i < 32; ++i) result += "0123456789abcdef"[rng() & 15];
  return result;
}

bool opaque(const std::string &value) {
  return value.size() == 32 && value.find_first_not_of("0123456789abcdef") == value.npos;
}

std::string checksum(std::string_view bytes) {
  uint64_t hash = 14695981039346656037ULL;
  for (unsigned char c : bytes) hash = (hash ^ c) * 1099511628211ULL;
  return std::to_string(hash);
}

std::string line(const Path &file) {
  if (!disk::is_regular_file(disk::symlink_status(file)) || disk::file_size(file) > 4096) return {};
  std::ifstream input(file, std::ios::binary);
  std::string value;
  if (!std::getline(input, value) || input.bad() || input.peek() != EOF) return {};
  if (!value.empty() && value.back() == '\r') value.pop_back();
  return value;
}

bool valid_branch(std::string_view name) {
  if (name.empty() || name == "HEAD" || name.front() == '-' || name.back() == '.' ||
      name.back() == '/' || name.find("..") != name.npos || name.find("@{") != name.npos ||
      name.find_first_of("~^:?*[\\") != name.npos) return false;
  for (unsigned char c : name) if (c <= 32 || c == 127) return false;
  while (!name.empty()) {
    const auto end = name.find('/');
    auto part = name.substr(0, end);
    if (part.empty() || part.front() == '.' ||
        (part.size() >= 5 && part.substr(part.size() - 5) == ".lock")) return false;
    if (end == name.npos) break;
    name.remove_prefix(end + 1);
  }
  return true;
}

// Never accept a detached HEAD, a linked Git directory or an unreadable
// repository as a standalone project. A worktree pointer is not followed.
std::string branch(const Context &context) {
  const Path root = disk::canonical(disk::u8path(context.root));
  const Path file = disk::canonical(disk::u8path(context.file));
  const auto relative = file.lexically_relative(root);
  if (!disk::is_regular_file(file) || relative.empty() || *relative.begin() == "..") return {};
  auto marker = file;
  marker += ".ll125";
  if (!disk::is_directory(disk::symlink_status(marker)) ||
      line(marker / "identity") != context.scene || disk::file_size(marker / "identity") != 32) return {};
  for (auto dir = root;; dir = dir.parent_path()) {
    const auto git = dir / ".git";
    auto status = disk::symlink_status(git);
    if (disk::exists(status)) {
      if (!disk::is_directory(status)) return {};
      const auto head = line(git / "HEAD");
      if (head.compare(0, 16, "ref: refs/heads/") || !valid_branch(std::string_view(head).substr(16))) return {};
      return head.substr(5);
    }
    if (dir == dir.root_path()) return "standalone";
  }
}

std::string serialize(const Context &context, const std::string &project, uint64_t ceiling,
                      const std::map<std::string, std::string> &branches, const Roots &roots) {
  std::string body = "revision126\n" + context.root + "\n" + project + "\n" + std::to_string(ceiling) + "\n";
  for (const auto &[name, id] : branches) body += name + " " + id + "\n";
  for (const auto &[key, op] : roots) {
    const auto &[branch, scene, id] = key;
    body += "root " + branch + " " + scene + " " + std::to_string(id) + " " +
            std::to_string(op.revision) + (op.restore ? " restore\n" : " delete\n");
  }
  return body + "end " + checksum(body) + "\n";
}
}  // namespace

bool Context::operator==(const Context &o) const {
  return storage == o.storage && root == o.root && file == o.file && scene == o.scene && generation == o.generation;
}

bool Provider::open(const Context &context) {
  return load(context, false);
}

std::optional<identity::Scope> Provider::inspect(const Context &context) {
  Provider reader;
  if (!reader.load(context, true) || !reader.current()) return std::nullopt;
  return reader.scope();
}

bool Provider::load(const Context &context, bool inspect_only) try {
  *this = {};
  if (!context.generation || !opaque(context.scene) || context.root.empty() ||
      context.file.empty() || context.storage.empty()) return false;
  if (!disk::u8path(context.root).is_absolute() || !disk::u8path(context.file).is_absolute()) return false;
  context_ = context;
  context_.root = disk::canonical(disk::u8path(context.root)).u8string();
  if (context_.root.find_first_of("\r\n") != std::string::npos) return false;
  branch_ = branch(context_);
  if (branch_.empty()) return false;
  const auto base = disk::u8path(context.storage);
  if (!base.is_absolute()) return false;
  if (!inspect_only) disk::create_directories(base);
  if (!disk::is_directory(disk::symlink_status(base))) return false;
  // The local lookup bucket is never a wire ID. Check the full root on load.
  const auto dir = base / checksum(context_.root);
  const bool fresh = !inspect_only && disk::create_directory(dir);
  if (!disk::is_directory(disk::symlink_status(dir))) return false;
  directory_ = dir.u8string();
  if (!project_files::read_artist_settings(directory_, snapshot_, true)) return false;
  if (fresh) {
    if (!snapshot_.empty()) return false;
    scope_.project = token();
  } else {
    std::istringstream input(snapshot_);
    std::string header, root, name, id;
    if (!std::getline(input, header) || !std::getline(input, root) ||
        !(input >> scope_.project >> ceiling_) || !opaque(scope_.project) || !ceiling_) return false;
    while (input >> name >> id && name != "end") {
      if (name == "root") {
        std::string scene, op;
        uint64_t owner, revision;
        if (!(input >> scene >> owner >> revision >> op) || !opaque(id) || !opaque(scene) ||
            !owner || owner > INT64_MAX || !revision || revision > ceiling_ ||
            (op != "restore" && op != "delete") ||
            !roots_.emplace(std::make_tuple(id, scene, owner), Root{revision, op == "restore"}).second)
          return false;
        continue;
      }
      if (!opaque(id) || !branches_.emplace(name, id).second) return false;
    }
    if (branches_.empty() || serialize(context_, scope_.project, ceiling_, branches_, roots_) != snapshot_) return false;
  }
  if (inspect_only) {
    const auto found = branches_.find(branch_);
    if (found == branches_.end()) return false;
    scope_.branch = found->second;
    scope_.scene = context.scene;
    return true;
  }
  issued_ = ceiling_;
  auto &id = branches_[branch_];
  if (id.empty()) id = token();
  scope_.branch = id;
  scope_.scene = context.scene;
  if (extend()) return true;
  scope_ = {};
  return false;
} catch (...) {
  scope_ = {};
  return false;
}

bool Provider::extend() {
  // One project-wide sequence is also strictly increasing for every scoped
  // object, including shared maps, deletes and restores. Amortize disk sync.
  if (ceiling_ == UINT64_MAX) return false;
  const auto high = ceiling_ + std::min<uint64_t>(256, UINT64_MAX - ceiling_);
  auto next = serialize(context_, scope_.project, high, branches_, roots_);
  if (!project_files::save_artist_settings(directory_, snapshot_, next, true)) return false;
  snapshot_ = std::move(next);
  ceiling_ = high;
  return true;
}

// History lives longer than a link session. Include the local scene path so
// even a copied identity marker cannot carry an Undo step across Save As.
std::string Provider::history_scope(const std::string &root, const std::string &file,
                                    const std::string &scene, uint64_t generation) const try {
  if (!identity::valid_scope(scope_) || context_.generation != generation || context_.file != file ||
      context_.scene != scene || root.empty() || context_.root != disk::canonical(disk::u8path(root)).u8string()) return {};
  return scope_.project + "/" + scope_.branch + "/" + scope_.scene + "/" + file;
} catch (...) { return {}; }

// Persist the entire editor action with its high water in one local CAS.
bool Provider::record(const std::vector<uint64_t> &owners, bool restore) {
  if (owners.empty() || !current() || owners.size() > UINT64_MAX - issued_) return false;
  auto next = roots_;
  auto revision = issued_;
  for (auto owner : owners) {
    if (!owner || owner > 9007199254740991ULL) return false;
    auto key = std::make_tuple(scope_.branch, scope_.scene, owner);
    auto found = next.find(key);
    if (restore && (found == next.end() || found->second.restore)) return false;
    next[key] = {++revision, restore};
  }
  auto high = std::max(ceiling_, revision);
  auto bytes = serialize(context_, scope_.project, high, branches_, next);
  if (!project_files::save_artist_settings(directory_, snapshot_, bytes, true)) return false;
  snapshot_ = std::move(bytes);
  roots_ = std::move(next);
  issued_ = revision;
  ceiling_ = high;
  return true;
}

std::map<uint64_t, Root> Provider::roots() const {
  std::map<uint64_t, Root> result;
  for (const auto &[key, op] : roots_) {
    const auto &[branch, scene, owner] = key;
    if (branch == scope_.branch && scene == scope_.scene) result.emplace(owner, op);
  }
  return result;
}

bool Provider::current() const try {
  std::string bytes;
  return identity::valid_scope(scope_) && branch(context_) == branch_ &&
         disk::is_directory(disk::symlink_status(disk::u8path(directory_))) &&
         project_files::read_artist_settings(directory_, bytes, true) && bytes == snapshot_;
} catch (...) { return false; }

std::optional<uint64_t> Provider::reserve(const identity::Target &target) {
  if (!(target.scope == scope_) || !identity::valid_target(target) || !current() ||
      (issued_ == ceiling_ && !extend())) return {};
  auto next = identity::next_revision(issued_);
  if (next) issued_ = *next;
  return next;
}

bool Alias::operator==(const Alias &o) const {
  return owner == o.owner && material == o.material && channel == o.channel;
}

identity::Target Alias::target(const identity::Scope &scope, transport::Key key) const {
  if (!owner || !key.id || !identity::valid_scope(scope)) return {};
  const auto object = std::to_string(owner);
  if (key.stream == transport::Stream::Mesh && key.id == owner && material.empty() && channel.empty())
    return {scope, object, "mesh", {}};
  if (key.stream != transport::Stream::Map || !identity::valid_token(material) ||
      !identity::valid_token(channel)) return {};
  identity::Target result{scope, object, "map_" + std::to_string(material.size()) + "_" + material + "_" + channel, "material_" + material};
  return identity::valid_target(result) ? result : identity::Target{};
}
}  // namespace bl::artist126::revisionwire

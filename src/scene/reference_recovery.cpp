// SPDX-License-Identifier: GPL-2.0-or-later
#include "reference_recovery.h"

#include "../core/core.h"
#include "../core/hash.h"
#include "../core/project_files.h"

#include <charconv>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string_view>

namespace bl::reference_recovery {
namespace {
namespace disk = std::filesystem;
using reference_apply::References;
using reference_geometry::Geometry;
constexpr char deletion[] = "reference-deleted";
constexpr std::string_view magic = "BlendityReference1";
constexpr std::string_view extension = ".blref";

struct Copy {
  Entry entry;
  Geometry geometry;
};

std::string legacy_filename(const Entry &entry)
{
  const auto &key = entry.placement;
  return std::to_string(fnv1a(key.data(), key.size())) + "-" + std::to_string(entry.revision) + ".blref";
}

// Different removals of the same restored placement can have different deadlines.
// Keep the published scene's copy addressable while editing its successor.
std::string filename(const Entry &entry)
{
  return std::to_string(entry.expires) + "-" + legacy_filename(entry);
}

std::string path_for(const std::string &directory, const Entry &entry)
{
  const auto path = fs::join(directory, filename(entry));
  return fs::exists(path) ? path : fs::join(directory, legacy_filename(entry));
}

bool valid(const Geometry &geometry)
{
  const auto &p = geometry.placement;
  if (!geometry.mesh || p.placement.empty() || p.mesh.empty()) return false;
  for (float f : p.world.m)
    if (!finite_bits(f)) return false;
  if (p.world.m[3] || p.world.m[7] || p.world.m[11] || p.world.m[15] != 1) return false;
  const Mesh &mesh = *geometry.mesh;
  const auto n = mesh.corner_verts.size();
  if (mesh.positions.size() < 3 || mesh.positions.size() > UINT32_MAX || !n || n > UINT32_MAX ||
      n % 3 || mesh.face_offsets.size() != 1 + n / 3) return false;
  for (size_t i = 0; i < mesh.face_offsets.size(); ++i)
    if (mesh.face_offsets[i] != 3 * i) return false;
  for (uint32_t index : mesh.corner_verts)
    if (index >= mesh.positions.size()) return false;
  for (Vec3 v : mesh.positions) {
    const auto world = p.world.point(v);
    if (!finite_bits(world.x) || !finite_bits(world.y) || !finite_bits(world.z)) return false;
  }
  return true;
}

// Local cache only. Store the R2 domains explicitly, never a whole object or engine payload.
template<class T> void append(std::string &out, const T &value)
{
  out.append(reinterpret_cast<const char *>(&value), sizeof(value));
}

template<class T> void append_array(std::string &out, const T &array)
{
  append(out, uint64_t(array.size()));
  out.append(reinterpret_cast<const char *>(array.data()), array.size() * sizeof(array[0]));
}

std::string encode(const Copy &copy)
{
  static_assert(sizeof(Vec3) == 3 * sizeof(float));
  std::string bytes(magic);
  append(bytes, uint8_t(copy.entry.state));
  append(bytes, copy.entry.revision);
  append(bytes, copy.entry.expires);
  append_array(bytes, copy.entry.placement);
  append(bytes, fnv1a(bytes.data(), bytes.size()));
  append_array(bytes, copy.geometry.placement.mesh);
  append(bytes, copy.geometry.placement.world.m);
  append_array(bytes, copy.geometry.mesh->positions);
  append_array(bytes, copy.geometry.mesh->corner_verts);
  append(bytes, fnv1a(bytes.data(), bytes.size()));
  return bytes;
}

template<class T> bool take(std::string_view &bytes, T &value)
{
  if (bytes.size() < sizeof(value)) return false;
  std::memcpy(&value, bytes.data(), sizeof(value));
  bytes.remove_prefix(sizeof(value));
  return true;
}

template<class T> bool take_array(std::string_view &bytes, T &array)
{
  uint64_t count;
  if (!take(bytes, count) || !count || count > UINT32_MAX || count > bytes.size() / sizeof(array[0])) return false;
  array.resize(size_t(count));
  const size_t size = array.size() * sizeof(array[0]);
  std::memcpy(array.data(), bytes.data(), size);
  bytes.remove_prefix(size);
  return true;
}

// Read just the header for the review list, even for a large reference mesh.
constexpr size_t header_limit = 4096;

bool read_header(const std::string &path, std::string_view &bytes, Entry &e)
{
  const auto original = bytes;
  if (bytes.substr(0, magic.size()) != magic) return false;
  bytes.remove_prefix(magic.size());
  uint8_t state;
  if (!take(bytes, state) || state > uint8_t(State::Recoverable) ||
      !take(bytes, e.revision) || !e.revision || !take(bytes, e.expires) ||
      !take_array(bytes, e.placement) ||
      (filename(e) != fs::filename(path) && legacy_filename(e) != fs::filename(path))) return false;
  const auto expected = fnv1a(original.data(), original.size() - bytes.size());
  uint64_t checksum;
  if (!take(bytes, checksum) || checksum != expected) return false;
  e.state = State(state);
  return (e.state == State::Recoverable) == (e.expires != 0);
}

bool regular(const std::string &path)
{
  std::error_code error;
  return disk::is_regular_file(disk::symlink_status(disk::u8path(path), error));
}

bool read_entry(const std::string &path, Entry &entry)
{
  std::string header;
  if (!regular(path) || !fs::read_prefix(path, header_limit, header)) return false;
  std::string_view bytes(header);
  return read_header(path, bytes, entry);
}

bool read_copy(const std::string &path, Copy &copy)
{
  std::string data;
  if (!regular(path) || !fs::read_file(path, data) || data.size() < sizeof(uint64_t)) return false;
  std::string_view bytes(data);
  auto tail = bytes.substr(bytes.size() - sizeof(uint64_t));
  bytes.remove_suffix(tail.size());
  uint64_t checksum;
  if (!take(tail, checksum) || checksum != fnv1a(bytes.data(), bytes.size())) return false;
  Entry &e = copy.entry;
  auto &p = copy.geometry.placement;
  if (!read_header(path, bytes, e) || !take_array(bytes, p.mesh) || !take(bytes, p.world.m)) return false;
  p.placement = e.placement;
  auto mesh = std::make_shared<Mesh>();
  if (!take_array(bytes, mesh->positions) || !take_array(bytes, mesh->corner_verts) || !bytes.empty()) return false;
  for (size_t i = 3; i <= mesh->corner_verts.size(); i += 3) mesh->face_offsets.push_back(uint32_t(i));
  copy.geometry.mesh = std::move(mesh);
  return valid(copy.geometry);
}

// Reserve a fresh name exclusively. The project publisher flushes before atomic replacement.
bool create_copy(const std::string &path, const Copy &copy)
{
  const auto bytes = encode(copy);
#ifdef _WIN32
  FILE *file = _wfopen(disk::u8path(path).c_str(), L"wbx");
#else
  FILE *file = std::fopen(path.c_str(), "wbx");
#endif
  if (!file) return false;
  if (std::fclose(file) == 0 && project_files::replace_scene(path, bytes)) return true;
  fs::remove_file(path);
  return false;
}

bool current(const References &refs, const Entry &e)
{
  const auto *record = refs.record(e.placement);
  return record && record->confirmed.revision == e.revision && record->confirmed.content_id == deletion &&
         (refs.find(e.placement) != nullptr) == (e.state != State::Recoverable);
}

bool selected(const References &refs, const std::string &path, const Entry &e, Copy &copy)
{
  return current(refs, e) && read_copy(path, copy) && copy.entry.placement == e.placement &&
         copy.entry.revision == e.revision && copy.entry.state == e.state && copy.entry.expires == e.expires;
}

bool set_expiry(Entry &e, const project_settings::Store &settings, uint64_t now)
{
  const auto days = settings.get("reference_retention_days");
  uint64_t count;
  const auto end = days.data() + days.size();
  const auto parsed = std::from_chars(days.data(), end, count);
  if (parsed.ec != std::errc{} || parsed.ptr != end || count > (UINT64_MAX - now) / 86400) return false;
  e.expires = now + count * 86400;
  return true;
}

}  // namespace

Store::Store(References &refs, const std::string &directory) : refs_(refs), directory_(directory) {}

bool Store::load(const Entry &entry, const std::string &mesh)
{
  if (!current(refs_, entry) || mesh.empty() ||
      ((entry.state == State::Recoverable) != (entry.expires != 0))) return false;
  return selections_.emplace(entry.placement, Selection{entry, mesh}).second;
}

const Entry *Store::checkpoint(const std::string &placement) const
{
  const auto it = selections_.find(placement);
  return it == selections_.end() ? nullptr : &it->second.entry;
}

bool Store::matches(const Entry &e) const
{
  const auto *saved = checkpoint(e.placement);
  return current(refs_, e) && (!saved || (saved->revision == e.revision &&
         saved->state == e.state && saved->expires == e.expires));
}

// An interrupted save may leave the same staged removal. Only reuse identical bytes.
static bool stage(const std::string &path, const Copy &copy, bool &created)
{
  created = create_copy(path, copy);
  if (created) return true;
  std::string data;
  return regular(path) && fs::read_file(path, data) && data == encode(copy);
}

bool Store::confirm(reference_inventory::Result evidence, const ChangeRecord &source,
                    const Geometry &geometry, uint64_t revision,
                    const project_settings::Store &settings, uint64_t now)
{
  if (evidence != reference_inventory::Result::Deleted || !now || directory_.empty() ||
      source.stream.size() > header_limit - 64 || source.stream != geometry.placement.placement || revision <= source.revision) return false;
  const auto *record = refs_.record(source.stream);
  if (!record || record->confirmed.revision != source.revision || record->confirmed.content_id != source.content_id ||
      source.content_id == deletion || !refs_.find(source.stream) || !valid(geometry)) return false;

  Entry e{source.stream, revision};
  const auto policy = settings.get("reference_deletion");
  if (policy == "review") e.state = State::Review;
  else if (policy == "recover") {
    e.state = State::Recoverable;
    if (!set_expiry(e, settings, now)) return false;
  } else if (policy != "keep") return false;

  const bool remove_now = e.state == State::Recoverable;
  const auto path = fs::join(directory_, filename(e));
  bool created = false;
  if (!fs::make_dirs(directory_)) return false;
  if (remove_now && e.expires > now && !stage(path, {e, geometry}, created)) return false;
  const ChangeRecord change{e.placement, revision, deletion};
  if (refs_.confirm_deleted(change, remove_now) != RevisionResult::Applied) {
    if (created) fs::remove_file(path);
    return false;
  }
  selections_[e.placement] = {e, geometry.placement.mesh};
  changed_ = true;
  return true;
}

std::optional<uint64_t> Store::bytes(const Entry &e) const
{
  Entry actual;
  const auto path = path_for(directory_, e);
  if (directory_.empty() || !matches(e) || !read_entry(path, actual) ||
      actual.placement != e.placement || actual.revision != e.revision ||
      actual.state != e.state || actual.expires != e.expires) return std::nullopt;
  std::error_code error;
  const auto size = disk::file_size(disk::u8path(path), error);
  if (error) return std::nullopt;
  return size;
}

bool Store::keep(const Entry &e)
{
  if (directory_.empty() || e.state != State::Review || !matches(e)) return false;
  auto it = selections_.find(e.placement);
  if (it == selections_.end()) {
    Copy copy;
    if (!selected(refs_, path_for(directory_, e), e, copy)) return false;
    it = selections_.emplace(e.placement, Selection{e, copy.geometry.placement.mesh}).first;
  }
  it->second.entry.state = State::Missing;
  changed_ = true;
  return true;
}

bool Store::remove(const Entry &e, const project_settings::Store &settings, uint64_t now)
{
  if (!now || directory_.empty() || e.state == State::Recoverable || !matches(e)) return false;
  auto *object = refs_.find(e.placement);
  if (!object || !object->mesh_filter()) return false;
  auto it = selections_.find(e.placement);
  std::string mesh;
  if (it != selections_.end()) mesh = it->second.mesh;
  else {
    Copy legacy;
    if (!selected(refs_, path_for(directory_, e), e, legacy)) return false;
    mesh = legacy.geometry.placement.mesh;
  }
  // The attached R4 object is itself the durable geometry for review and missing states.
  Geometry geometry{{e.placement, mesh, object->world_matrix()}, object->mesh_filter()->mesh};
  Entry next{e.placement, e.revision, State::Recoverable};
  if (!valid(geometry) || !set_expiry(next, settings, now)) return false;
  const auto path = fs::join(directory_, filename(next));
  bool created = false;
  if (next.expires > now &&
      (!fs::make_dirs(directory_) || !stage(path, {next, geometry}, created))) return false;
  if (!refs_.detach(e.placement, e.revision)) {
    if (created) fs::remove_file(path);
    return false;
  }
  selections_[next.placement] = {next, mesh};
  changed_ = true;
  return true;
}

bool Store::restore_copy(const Entry &e, uint64_t now)
{
  return restore(e, now);
}

bool Store::restore(const Entry &e, uint64_t now)
{
  Copy copy;
  if (!now || directory_.empty() || e.state != State::Recoverable || now >= e.expires || !matches(e))
    return false;
  const auto path = path_for(directory_, e);
  if (!selected(refs_, path, e, copy) || !refs_.restore(e.placement, e.revision, copy.geometry)) return false;
  restored_file_ = path;
  selections_[e.placement] = {{e.placement, e.revision, State::Missing}, copy.geometry.placement.mesh};
  changed_ = true;
  return true;
}

bool Store::list(uint64_t now, std::vector<Entry> &entries) const
{
  if (!now || directory_.empty()) return false;
  std::vector<Entry> result;
  for (const auto &selection : selections_) {
    const auto &e = selection.second.entry;
    if (e.state != State::Recoverable && current(refs_, e)) result.push_back(e);
  }
  bool ok = true;
  for (const auto &file : fs::list(directory_)) {
    if (file.is_dir || fs::extension(file.name) != extension) continue;
    Entry e;
    if (!read_entry(fs::join(directory_, file.name), e)) { ok = false; continue; }
    if (checkpoint(e.placement) && e.state != State::Recoverable) continue;
    // A legacy scene has no selected deadline. Prefer its original file over
    // any unpublished later removals left by a discarded edit.
    if (!checkpoint(e.placement) && file.name != legacy_filename(e) &&
        fs::exists(fs::join(directory_, legacy_filename(e)))) continue;
    if (matches(e) && (!e.expires || now < e.expires)) result.push_back(e);
  }
  entries.swap(result);
  return ok;
}

bool Store::expire(uint64_t now, bool published)
{
  if (!now || directory_.empty()) return false;
  bool ok = true;
  for (const auto &file : fs::list(directory_)) {
    if (file.is_dir || fs::extension(file.name) != extension) continue;
    const auto path = fs::join(directory_, file.name);
    Entry e;
    if (!read_entry(path, e)) { ok = false; continue; }
    const auto *record = refs_.record(e.placement);
    if ((e.expires && now >= e.expires) || (published && record && record->confirmed.revision > e.revision)) {
      Copy copy;
      if (!read_copy(path, copy) || !fs::remove_file(path)) ok = false;
    }
  }
  return ok;
}

}  // namespace bl::reference_recovery

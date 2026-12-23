// SPDX-License-Identifier: GPL-2.0-or-later
#include "save.h"
#include "profiles.h"
#include "../scene.h"
#include "../../../extern/fast_float/fast_float.h"

#include <charconv>
#include <cmath>
#include <limits>
#include <locale>
#include <set>
#include <sstream>

namespace bl::vg124 {
namespace {

// One whitespace-free token for the scene reader. Strings are hex so newlines,
// quotes and future extension bytes survive both text and snapshot transports.
struct Writer {
  std::ostringstream out;

  Writer() {
    out.imbue(std::locale::classic());
    out.precision(std::numeric_limits<float>::max_digits10);
    out << "vg1";
  }

  template<class T> bool one(T v) {
    out << '|' << v;
    return true;
  }
  bool one(const std::string &s) {
    constexpr char digits[] = "0123456789abcdef";
    out.put('|');
    for (unsigned char c : s) out << digits[c >> 4] << digits[c & 15];
    return true;
  }
  bool one(Shape shape) { return one(static_cast<int>(shape)); }
  template<class... T> bool operator()(const T &...values) { return (one(values) && ...); }

  template<class T, class F> bool list(const std::vector<T> &items, F item) {
    one(items.size());
    for (const T &entry : items)
      if (!item(entry)) return false;
    return true;
  }
  bool one(const Fields &fields) {
    std::vector<FieldRecord> records;
    return encode_fields(fields, records) && list(records, [&](const FieldRecord &r) {
      return (*this)(r.name, r.type, r.value);
    });
  }
};

int nibble(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

struct Reader {
  std::string_view remaining;

  bool token(std::string_view &s) {
    size_t n = remaining.find('|');
    if (n == std::string_view::npos) return false;
    s = remaining.substr(0, n);
    remaining.remove_prefix(n + 1);
    return true;
  }
  template<class T> bool one(T &v) {
    std::string_view s;
    if (!token(s) || s.empty() || (s.size() > 1 && s.front() == '0')) return false;
    const char *end = s.data() + s.size();
    auto r = std::from_chars(s.data(), end, v);
    return r.ec == std::errc{} && r.ptr == end;
  }
  bool one(float &v) {
    std::string_view s;
    if (!token(s) || s.empty()) return false;
    const char *end = s.data() + s.size();
    auto r = fast_float::from_chars(s.data(), end, v);
    return r.ec == std::errc{} && r.ptr == end && std::isfinite(v);
  }
  bool one(bool &v) {
    unsigned i;
    if (!one(i) || i > 1) return false;
    v = i != 0;
    return true;
  }
  bool one(Shape &shape) {
    unsigned i;
    if (!one(i) || i > static_cast<unsigned>(Shape::AllTriggers)) return false;
    shape = static_cast<Shape>(i);
    return true;
  }
  bool one(std::string &s) {
    std::string_view hex;
    if (!token(hex) || hex.size() % 2) return false;
    for (size_t i = 0; i < hex.size(); i += 2) {
      int a = nibble(hex[i]), b = nibble(hex[i + 1]);
      if (a < 0 || b < 0) return false;
      s.push_back(static_cast<char>(a * 16 + b));
    }
    return true;
  }
  template<class... T> bool operator()(T &...values) { return (one(values) && ...); }

  // Never allocate based on a declared count. Require each entry to parse first.
  template<class T, class F> bool list(std::vector<T> &items, F item) {
    size_t count;
    if (!one(count) || count > remaining.size()) return false;
    for (size_t i = 0; i < count; ++i) {
      T entry{};
      if (!item(entry)) return false;
      items.push_back(std::move(entry));
    }
    return true;
  }
  bool one(Fields &fields) {
    std::vector<FieldRecord> records;
    return list(records, [&](FieldRecord &r) {
      return records.size() < 64 && (*this)(r.name, r.type, r.value);
    }) && decode_fields(records, fields);
  }
};

// Share field order between the writer and reader, including nested arrays.
template<class Archive, class Registry, class Catalog>
bool registry(Archive &io, Registry &model, Catalog &catalog) {
  auto point = [&](auto &p) { return io(p.x, p.y, p.z); };
  auto value = [&](auto &v) { return io(v); };
  auto member = [&](auto &m) {
    if (!io(m.id, m.owner, m.part, m.shape)) return false;
    for (auto &n : m.local.m)
      if (!io(n)) return false;
    return point(m.half_extents) && io.list(m.vertices, point) &&
           io(m.label, m.enabled, m.source_revision, m.provenance);
  };
  auto group = [&](auto &g) {
    auto &c = g.color;
    return io(g.id, g.label) && io.list(g.members, value) && io.list(g.profile_keys, value) &&
           io(g.enabled, g.locked, c.x, c.y, c.z, c.w, g.priority, g.weight, g.blend_distance,
              g.transition_seconds, g.layer_mask, g.actors, g.cameras, g.listeners);
  };
  auto profile = [&](auto &p) { return io(p.id, p.label, p.purpose, p.version, p.key, p.fields); };
  return io(model.revision) && io.list(model.members, member) && io.list(model.groups, group) &&
         io.list(catalog.profiles, profile);
}

bool read_bindings(Reader &in, ProfileCatalog &catalog) {
  size_t count;
  if (!in(count)) return false;
  for (size_t i = 0; i < count; ++i) {
    GroupId group;
    size_t n;
    if (!in(group, n)) return false;
    auto inserted = catalog.bindings.try_emplace(group);
    if (!inserted.second) return false;
    for (size_t j = 0; j < n; ++j) {
      std::string key;
      Binding b;
      if (!in(key, b.profile_id, b.enabled, b.overrides) ||
          !inserted.first->second.emplace(key, std::move(b)).second) return false;
    }
  }
  return true;
}

}  // namespace

std::string save_volumes(const Scene &scene) {
  const Model &model = scene.volume_groups;
  const ProfileCatalog &catalog = scene.volume_profiles;
  if (!model.revision && model.members.empty() && model.groups.empty() && catalog.profiles.empty() &&
      catalog.bindings.empty() && scene.volume_extensions.empty()) return {};
  if (!valid_model(model) || !valid_catalog(catalog)) return "invalid";
  Writer io;
  if (!registry(io, model, catalog)) return "invalid";
  io(catalog.bindings.size());
  for (const auto &[group, entries] : catalog.bindings) {
    io(group, entries.size());
    for (const auto &[key, b] : entries)
      if (!io(key, b.profile_id, b.enabled, b.overrides)) return "invalid";
  }
  io.list(scene.volume_extensions, [&](const std::string &s) { return io(s); });
  io.out << "|end";
  return io.out.str();
}

bool load_volumes(std::string_view data, Scene &scene, std::string &error) {
  Model model;
  ProfileCatalog catalog;
  std::vector<std::string> extensions;
  if (!data.empty()) {
    Reader in{data};
    std::string_view version;
    if (!in.token(version) || version != "vg1" || !registry(in, model, catalog) ||
        !read_bindings(in, catalog) || !in.list(extensions, [&](std::string &s) { return in(s); }) ||
        in.remaining != "end" || !valid_model(model) || !valid_catalog(catalog)) {
      error = "Invalid or unsupported Volume Groups data";
      return false;
    }
  }
  scene.volume_groups = std::move(model);
  scene.volume_profiles = std::move(catalog);
  scene.volume_extensions = std::move(extensions);
  scene.volume_runtime.reset();
  return true;
}

namespace {

struct IdPool {
  std::set<Id> used;
  Id next = 1;

  Id fresh() {
    while (used.count(next)) ++next;
    return next++;
  }
};

// Include dangling references in the reserved IDs. Otherwise a paste could
// unexpectedly activate an unrelated group or an unresolved override.
void reserve_ids(const Scene &s, IdPool &members, IdPool &groups, IdPool &profiles) {
  for (const Member &m : s.volume_groups.members) members.used.insert(m.id);
  for (const Group &g : s.volume_groups.groups) {
    groups.used.insert(g.id);
    members.used.insert(g.members.begin(), g.members.end());
    for (const auto &key : g.profile_keys) {
      Id id;
      if (parse_id(key, id)) profiles.used.insert(id);
    }
  }
  for (const auto &p : s.volume_profiles.profiles) profiles.used.insert(p.id);
  for (const auto &[id, entries] : s.volume_profiles.bindings) {
    groups.used.insert(id);
    for (const auto &entry : entries) profiles.used.insert(entry.second.profile_id);
  }
}

void remap_bake(std::string &provenance, const std::map<OwnerId, OwnerId> &owners) {
  std::string_view tail = provenance;
  std::string remapped;
  while (tail.substr(0, 8) == "vg-bake:") {
    size_t end = tail.find(':', 8);
    Id piece;
    if (end == std::string_view::npos || !parse_id(tail.substr(8, end - 8), piece)) break;
    auto found = owners.find(piece);
    if (found == owners.end()) {
      remapped += "unresolved-";
      break;
    }
    remapped += "vg-bake:" + std::to_string(found->second) + ":";
    tail.remove_prefix(end + 1);
  }
  if (!remapped.empty()) provenance = remapped + std::string(tail);
}

bool same_profile(const Profile &a, const Profile &b) {
  return a.label == b.label && a.purpose == b.purpose && a.version == b.version &&
         a.key == b.key && a.fields == b.fields;
}

}  // namespace

bool copy_volumes(const Scene &source, Scene &destination, const std::map<OwnerId, OwnerId> &owners,
                  std::string &error) {
  if (owners.empty() || source.volume_groups.members.empty()) return true;
  for (const auto &pair : owners) {
    if (!pair.first || !pair.second) {
      error = "Invalid volume owner remap";
      return false;
    }
  }
  if (!valid_model(source.volume_groups) || !valid_catalog(source.volume_profiles)) {
    error = "Invalid source volume registry";
    return false;
  }

  Model model = destination.volume_groups;
  ProfileCatalog catalog = destination.volume_profiles;
  IdPool members, groups, profiles;
  reserve_ids(destination, members, groups, profiles);
  const auto destination_keys = profiles.used;
  reserve_ids(source, members, groups, profiles);
  std::map<MemberId, MemberId> copied;
  for (const Member &m : source.volume_groups.members) {
    auto found = owners.find(m.owner);
    if (found == owners.end()) continue;
    Member clone = m;
    clone.owner = found->second;
    clone.id = members.fresh();
    remap_bake(clone.provenance, owners);
    copied.emplace(m.id, clone.id);
    model.members.push_back(std::move(clone));
  }
  if (copied.empty()) return true;

  std::map<Id, const Profile *> from, to;
  for (const Profile &p : source.volume_profiles.profiles) from.emplace(p.id, &p);
  for (const Profile &p : destination.volume_profiles.profiles) to.emplace(p.id, &p);
  std::map<Id, Id> mapped;
  auto remap_profile = [&](Id id) {
    auto existing = mapped.find(id);
    if (existing != mapped.end()) return existing->second;
    auto original = from.find(id), current = to.find(id);
    Id result = id;
    if (original == from.end()) {
      if (current != to.end()) result = profiles.fresh();
    }
    else if (current == to.end() || !same_profile(*original->second, *current->second)) {
      if (destination_keys.count(id)) result = profiles.fresh();
      catalog.profiles.push_back(*original->second);
      catalog.profiles.back().id = result;
    }
    mapped.emplace(id, result);
    return result;
  };

  for (const Group &group : source.volume_groups.groups) {
    std::vector<MemberId> subset;
    for (MemberId id : group.members) {
      auto found = copied.find(id);
      if (found != copied.end()) subset.push_back(found->second);
    }
    if (subset.empty()) continue;
    Group clone = group;
    clone.members = std::move(subset);
    clone.id = groups.fresh();
    for (auto &key : clone.profile_keys) {
      Id id;
      if (parse_id(key, id)) key = std::to_string(remap_profile(id));
    }
    auto entries = source.volume_profiles.bindings.find(group.id);
    if (entries != source.volume_profiles.bindings.end()) {
      for (const auto &entry : entries->second) {
        Binding b = entry.second;
        b.profile_id = remap_profile(b.profile_id);
        catalog.bindings[clone.id].emplace(std::to_string(b.profile_id), std::move(b));
      }
    }
    model.groups.push_back(std::move(clone));
  }
  if (model.revision == std::numeric_limits<Id>::max() || !valid_model(model) || !valid_catalog(catalog)) {
    error = "Cannot apply volume remap";
    return false;
  }
  ++model.revision;
  destination.volume_groups = std::move(model);
  destination.volume_profiles = std::move(catalog);
  return true;
}

}  // namespace bl::vg124

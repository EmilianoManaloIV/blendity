// SPDX-License-Identifier: GPL-2.0-or-later
#include "scene_git_diff.h"
#include "scene.h"
#include "vg124/model.h"
#include "../../extern/fast_float/fast_float.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <map>
#include <set>
#include <string_view>
#include <tuple>

namespace bl::scene_git_diff {
namespace {
using View = std::string_view;
using Resource = std::pair<std::string, int>;
using Binding = std::tuple<uint64_t, std::string, std::string, size_t>;

struct Object {
  std::string name;
  std::map<std::string, std::string> parts;
  std::vector<std::string> order;
};
struct Snapshot {
  std::map<uint64_t, Object> objects;
  std::vector<uint64_t> order;
  std::map<uint64_t, uint64_t> peers;
  std::string globals;
  std::map<Resource, View> resources;
  std::map<Binding, Resource> bindings;
};

// Read structure without interpreting geometry, including arbitrary newlines inside binary chunks.
struct Lines {
  View bytes;
  std::vector<std::pair<size_t, size_t>> spans;
  size_t pos = 0, chunk = 0;
  explicit Lines(const std::string &text) : bytes(text), spans(scene_binary_spans(text)) {}
  bool next(View &line) {
    if (chunk < spans.size() && spans[chunk].first == pos) pos = spans[chunk++].second;
    if (pos >= bytes.size()) return false;
    const size_t end = bytes.find('\n', pos);
    line = bytes.substr(pos, end - pos);
    pos = end == View::npos ? bytes.size() : end + 1;
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    return true;
  }
};

View word(View &line) {
  line.remove_prefix(std::min(line.size(), line.find_first_not_of(" \t")));
  const View token = line.substr(0, line.find_first_of(" \t"));
  line.remove_prefix(token.size());
  return token;
}

bool number(View token, int &result) {
  if (token.empty()) return false;
  const auto end = token.data() + token.size();
  auto parsed = std::from_chars(token.data(), end, result);
  return parsed.ec == std::errc{} && parsed.ptr == end;
}

// Ask the same components that write the file which numeric fields are datablock references.
// A mesh index is local to one serialization, and can change on an unrelated deletion.
struct References : Reflector {
  std::map<std::string, std::string> fields;
  bool all_fields() const override { return true; }
  bool serializing() const override { return true; }
  void field(const char *, float &, float, float, float) override {}
  void field(const char *, int &, int, int) override {}
  void field(const char *, bool &) override {}
  void field(const char *, Vec3 &) override {}
  void color(const char *, Vec3 &) override {}
  void enumeration(const char *, int &, const char *const *, int) override {}
  void text(const char *, std::string &) override {}
  void add(std::string key, const char *kind) {
    // Match scene_io.cpp key_of.
    for (char &c : key)
      if (c == ' ' || c == '(' || c == ')' || c == '-') c = '_';
    fields[key] = kind;
  }
  void mesh(const char *key, MeshPtr &) override { add(key, "mesh"); }
  void point_cloud(const char *key, PointCloudPtr &) override { add(key, "pointcloud"); }
  void material_list(const char *key, std::vector<MaterialPtr> &) override { add(key, "material"); }
};

bool read_resource(Lines &lines, Snapshot &s, View kind, View rest) {
  int id;
  if (!number(word(rest), id) || id < 0) return false;
  const size_t start = size_t(rest.data() - lines.bytes.data());
  View line;
  if (kind == "pointcloud") {
    if (lines.chunk >= lines.spans.size() || lines.spans[lines.chunk].first != lines.pos ||
        !lines.next(line) || !line.empty()) return false;
  } else {
    while (lines.next(line) && line != "end") {}
    if (line != "end") return false;
  }
  return s.resources.emplace(Resource{std::string(kind), id}, lines.bytes.substr(start, lines.pos - start)).second;
}

bool read_binding(Snapshot &s, uint64_t id, const std::string &type, const std::string &key,
                  const std::string &kind, View values, std::string &body) {
  int count = 1;
  if (kind == "material" && (!number(word(values), count) || count < 0)) return false;
  body += key + " " + std::to_string(count);
  for (int i = 0; i < count; ++i) {
    int local;
    if (!number(word(values), local) || local < -1) return false;
    body += local < 0 ? " -" : " +";
    if (local < 0) continue;
    Resource resource{kind, local};
    if (!s.resources.count(resource)) return false;
    s.bindings.emplace(Binding{id, type, key, size_t(i)}, resource);
  }
  body += '\n';
  return word(values).empty();
}

bool read_component(Lines &lines, Snapshot &s, GameObject &go, View header) {
  Object &obj = s.objects.at(go.id);
  if (obj.order.size() >= go.components.size()) return false;
  auto &component = go.components[obj.order.size()];
  const std::string type = component->type_name();
  const std::string prefix = "component " + type + " ";
  if (header.substr(0, prefix.size()) != prefix || obj.parts.count(type)) return false;
  View flags = header.substr(prefix.size());
  for (int i = 0; i < (component->is_modifier() ? 3 : 1); ++i) {
    const View flag = word(flags);
    if (flag != "0" && flag != "1") return false;
  }
  if (!word(flags).empty()) return false;
  obj.order.push_back(type);
  References refs;
  component->reflect(refs);
  auto &body = obj.parts[type];
  body = std::string(header) + "\n";
  std::set<std::string> seen;
  View line;
  while (lines.next(line)) {
    if (line == "end") return true;
    View rest = line;
    std::string key(word(rest));
    if (key.empty() || !seen.insert(key).second) return false;
    auto ref = refs.fields.find(key);
    if (ref == refs.fields.end()) body.append(line).push_back('\n');
    else if (!read_binding(s, go.id, type, key, ref->second, rest, body)) return false;
  }
  return false;
}

bool valid_transform(View line) {
  if (word(line) != "transform") return false;
  for (int i = 0; i < 13; ++i) {
    const View token = word(line);
    if (token.empty()) return false;
    float value;
    const auto end = token.data() + token.size();
    const auto parsed = fast_float::from_chars(token.data(), end, value);
    if (parsed.ec != std::errc{} || parsed.ptr != end || !std::isfinite(value)) return false;
  }
  return word(line).empty();
}

bool read_object(Lines &lines, Snapshot &s, Scene &scene, View header, View rest) {
  uint64_t id, parent = 0;
  if (!vg124::parse_id(word(rest), id) || s.objects.count(id)) return false;
  View pid = word(rest);
  if (pid != "0" && (!vg124::parse_id(pid, parent) || !s.objects.count(parent))) return false;
  auto *go = scene.find(id);
  if (!go || (go->parent ? go->parent->id : 0) != parent) return false;
  // The final unescaped quote ends the name, even when it contains spaces or escaped quotes.
  const auto close = rest.rfind('"');
  if (rest.substr(0, 2) != " \"" || close == View::npos || close < 2) return false;
  rest.remove_prefix(close + 1);
  if (rest.substr(0, 2) != (go->active ? " 1" : " 0")) return false;
  rest.remove_prefix(2);
  if (!rest.empty()) {
    uint64_t peer;
    if (rest.front() != ' ' || !vg124::parse_id(rest.substr(1), peer) || peer != go->blockout_peer ||
        peer == id || !scene.find(peer) || scene.find(peer)->blockout_peer != id) return false;
    s.peers.emplace(id, peer);
  }
  auto &obj = s.objects[id];
  s.order.push_back(id);
  obj.name = go->name;
  obj.parts[""] = header;
  View line;
  if (!lines.next(line) || !valid_transform(line)) return false;
  obj.parts["$transform"] = line;
  while (lines.next(line)) {
    if (line == "end") return obj.order.size() == go->components.size();
    if (!read_component(lines, s, *go, line)) return false;
  }
  return false;
}

bool read(const std::string &bytes, Snapshot &s, std::string &error) {
  Scene scene;
  if (!load_scene_text(bytes, scene, error)) return false;
  Lines lines(bytes);
  View line;
  if (!lines.next(line) || line != "blendity_scene 1") return false;
  if (!lines.next(line) || line.substr(0, 6) != "scene ") return false;
  s.globals = std::string(line) + "\n";
  std::set<View> settings;
  while (lines.next(line)) {
    View rest = line;
    const View kind = word(rest);
    if (kind == "world" || kind == "render" || kind == "lighting" || kind == "unity") {
      if (!settings.insert(kind).second || !word(rest).empty()) return false;
      s.globals.append(line).push_back('\n');
      while (lines.next(line) && line != "end") s.globals.append(line).push_back('\n');
      if (line != "end") return false;
      s.globals += "end\n";
    } else if (kind == "object") {
      if (!read_object(lines, s, scene, line, rest)) return false;
    } else if (kind == "mesh" || kind == "material" || kind == "pointcloud") {
      if (!read_resource(lines, s, kind, rest)) return false;
    } else {
      if (kind == "end" || kind == "component" || kind == "transform" || kind == "scene" || kind == "blendity_scene") return false;
      s.globals.append(line).push_back('\n');
    }
  }
  std::set<Resource> used;
  for (const auto &entry : s.bindings) used.insert(entry.second);
  return used.size() == s.resources.size();
}

// Compare sharing among surviving bindings only. A split or join affects every member,
// even if the two meshes have byte-identical geometry. Compare each payload pair once.
using Parts = std::set<std::pair<uint64_t, std::string>>;
Parts changed_resources(const Snapshot &a, const Snapshot &b) {
  std::map<Resource, std::set<Resource>> forward, reverse;
  std::map<std::pair<Resource, Resource>, bool> different;
  for (const auto &[binding, old] : a.bindings) {
    const auto it = b.bindings.find(binding);
    if (it == b.bindings.end()) continue;
    const auto &now = it->second;
    forward[old].insert(now);
    reverse[now].insert(old);
    auto entry = different.emplace(std::make_pair(old, now), false);
    if (entry.second) entry.first->second = a.resources.at(old) != b.resources.at(now);
  }
  Parts changed;
  for (const auto &[binding, old] : a.bindings) {
    const auto it = b.bindings.find(binding);
    if (it == b.bindings.end()) continue;
    const auto &now = it->second;
    if (forward.at(old).size() > 1 || reverse.at(now).size() > 1 || different.at({old, now}))
      changed.emplace(std::get<0>(binding), std::get<1>(binding));
  }
  return changed;
}

template<class T, class Map>
std::vector<T> surviving(const std::vector<T> &order, const Map &other) {
  std::vector<T> common;
  for (const auto &item : order)
    if (other.count(item)) common.push_back(item);
  return common;
}

void compare_object(uint64_t id, const Object &a, const Object &b, const Parts &resources,
                    std::vector<Change> &out) {
  const bool reordered = surviving(a.order, b.parts) != surviving(b.order, a.parts);
  for (const auto &[key, value] : a.parts) {
    const auto it = b.parts.find(key);
    if (it == b.parts.end()) out.push_back({id, key, Kind::Removed, a.name, b.name});
    else if (value != it->second || resources.count({id, key}) || (key.empty() && reordered))
      out.push_back({id, key, Kind::Modified, a.name, b.name});
  }
  for (const auto &part : b.parts)
    if (!a.parts.count(part.first)) out.push_back({id, part.first, Kind::Added, a.name, b.name});
}

void compare_pair(const Snapshot &a, const Snapshot &b, std::vector<Change> &out) {
  if (a.globals != b.globals || surviving(a.order, b.objects) != surviving(b.order, a.objects))
    out.push_back({0, "$scene", Kind::Modified, {}, {}});
  const Parts resources = changed_resources(a, b);
  for (const auto &[id, obj] : a.objects) {
    const auto it = b.objects.find(id);
    if (it == b.objects.end()) out.push_back({id, {}, Kind::Removed, obj.name, {}});
    else compare_object(id, obj, it->second, resources, out);
  }
  for (const auto &[id, obj] : b.objects)
    if (!a.objects.count(id)) out.push_back({id, {}, Kind::Added, {}, obj.name});
}
}  // namespace

Diff compare(const std::string &head, const std::string &index, const std::string &saved) {
  Snapshot committed, staged, disk;
  Diff result;
  std::string error;
  const char *source = nullptr;
  if (!read(head, committed, error)) source = "Last commit";
  else if (!read(index, staged, error)) source = "Staged scene";
  else if (!read(saved, disk, error)) source = "Saved scene";
  if (source) {
    result.error = std::string(source) + ": " + (error.empty() ? "ambiguous or unsupported scene data" : error);
    return result;
  }
  if (staged.peers != disk.peers) {
    result.error = "Blockout links changed. Review and stage the whole scene.";
    return result;
  }
  compare_pair(committed, staged, result.staged);
  compare_pair(staged, disk, result.unstaged);
  return result;
}

}  // namespace bl::scene_git_diff

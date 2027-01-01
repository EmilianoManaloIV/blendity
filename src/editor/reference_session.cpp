// SPDX-License-Identifier: GPL-2.0-or-later
#include "reference_session.h"
#include "ui.h"

#include "../core/core.h"
#include "../core/hash.h"
#include "../core/json.h"
#include "../scene/reference_exclusion.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <ctime>
#include <cstring>
#include <future>
#include <map>
#include <set>
#include <string_view>
#include <utility>

namespace bl::reference_session {
namespace {
using namespace reference_inventory;
using reference_geometry::Geometry;
using reference_filters::Decision;
using reference_filters::Capabilities;
using link_identity::Scope;
using link_identity::Target;
using Peer = artist126::syncsender::Peer;
using Settings = project_settings::Store;

constexpr size_t chunk = 2048, grant = 16, limit = 8 << 20, packed_limit = 256 << 20;

uint64_t number(const std::string &s)
{
  uint64_t n = 0;
  const auto end = s.data() + s.size();
  const auto r = std::from_chars(s.data(), end, n);
  return r.ec == std::errc{} && r.ptr == end && std::to_string(n) == s ? n : 0;
}

Capabilities capabilities(const std::string &engine)
{
  return {true, engine == "Blender" || engine == "Godot", engine == "Unity" || engine == "Godot", true};
}

bool names(const Json &list, std::vector<std::string> &out)
{
  if (list.type != Json::Arr && list.type != Json::Null) return false;
  for (const auto &item : list.arr) {
    if (item.type != Json::Str) return false;
    out.push_back(item.str);
  }
  return true;
}

struct Row {
  Target target;
  Geometry geometry;
  Decision decision = Decision::Skip;
  std::string content, name, group;
  Mat4 root;
  size_t count = 0;
  std::vector<std::string> members;
};

struct Batch {
  Source source;
  uint32_t skipped = 0;
  bool more = false;
  Settings settings;
  std::map<std::string, Row> rows;
  std::optional<Inventory> inventory;
};

std::string content_id(const Geometry &g)
{
  const auto &p = g.placement;
  const auto &mesh = *g.mesh;
  auto h = fnv1a(p.mesh.data(), p.mesh.size());
  h = mix_bytes(h, p.world.m, sizeof(p.world.m));
  h = mix_bytes(hash_mix(h, mesh.positions.size()), mesh.positions.data(), mesh.positions.size() * sizeof(Vec3));
  h = mix_bytes(h, mesh.corner_verts.data(), mesh.corner_verts.size() * sizeof(uint32_t));
  return std::to_string(h);
}

// BRF1: little-endian words followed by a short JSON identity/transform header
// and plain local xyz and triangle arrays per placement. No JSON node per scalar.
struct Packed {
  std::string_view input;

  uint32_t word()
  {
    const auto *p = reinterpret_cast<const unsigned char *>(input.data());
    input.remove_prefix(4);
    return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24);
  }

  float scalar()
  {
    uint32_t bits = word();
    float result;
    static_assert(sizeof(result) == sizeof(bits));
    std::memcpy(&result, &bits, sizeof(result));
    return result;
  }

  std::optional<Geometry> read(const reference_identity::Placement &id, uint32_t xyz, uint32_t indices)
  {
    if (xyz < 9 || xyz % 3 || !indices || indices % 3 || uint64_t(xyz) + indices > input.size() / 4)
      return {};
    auto mesh = std::make_shared<Mesh>();
    mesh->positions.reserve(xyz / 3);
    for (uint32_t i = 0; i < xyz; i += 3) {
      const Vec3 point{scalar(), scalar(), scalar()};
      const Vec3 placed = id.world.point(point);
      if (!finite_bits(point.x) || !finite_bits(point.y) || !finite_bits(point.z) ||
          !finite_bits(placed.x) || !finite_bits(placed.y) || !finite_bits(placed.z)) return {};
      mesh->positions.push_back(point);
    }
    mesh->corner_verts.reserve(indices);
    mesh->face_offsets.reserve(indices / 3 + 1);
    for (uint32_t i = 0; i < indices; i += 3) {
      const auto a = word();
      const auto b = word();
      const auto c = word();
      if (a >= xyz / 3 || b >= xyz / 3 || c >= xyz / 3 || a == b || b == c || a == c) return {};
      mesh->corner_verts.insert(mesh->corner_verts.end(), {a, b, c});
      mesh->face_offsets.push_back(i + 3);
    }
    return Geometry{id, std::move(mesh)};
  }
};

bool add(Batch &batch, const reference_filters::Filters &filters, const Json &j, bool deleted,
         Packed *packed = nullptr, uint32_t xyz = 0, uint32_t indices = 0)
{
  const auto &src = batch.source;
  Target target{src.scope, j["object"].str, j["component"].str, j["asset"].str};
  auto world = deleted ? std::optional<Mat4>(Mat4{}) : reference_geometry::read_world(j);
  if (!world) return false;
  auto id = reference_identity::identify(src.engine, src.scope, target, reference_identity::Origin::Native, *world);
  if (!id || batch.rows.count(id->placement)) return false;
  auto &row = batch.rows[id->placement];
  row.target = target;
  if (deleted) return true;
  row.name = j["name"].str;
  if (row.name.size() > 512 || row.name.find_first_of("\r\n\0", 0, 3) != std::string::npos) row.name.clear();
  row.group = j["group"].str;
  if (!row.group.empty()) {
    const auto count = j["groupCount"].number();
    if (!finite_bits(count) || count < 1 || count > 65536 || size_t(count) != count) return false;
    row.count = size_t(count);
    Json wrapper;
    if (j["groupWorld"].size() != 16) return false;
    wrapper.obj.emplace_back("world", j["groupWorld"]);
    auto matrix = reference_geometry::read_world(wrapper);
    if (!matrix) return false;
    row.root = *matrix;
    if (src.engine == "Unity") {
      for (const auto &alias : j["retired"].arr) {
        Target old{src.scope, alias["object"].str, alias["component"].str, {}};
        const auto route = route_key(old);
        if (route.empty() || old.component == "instance1544") return false;
        row.members.push_back(src.engine + "/" + route);
      }
    }
  }
  reference_filters::Metadata meta;
  if (!names(j["layers"], meta.layers) || !names(j["collections"], meta.collections)) return false;
  if (j["prefab"].type != Json::Null && j["prefab"].type != Json::Str) return false;
  if (j["visible"].type != Json::Bool) return false;
  meta.prefab = j["prefab"].str;
  meta.visible = j["visible"].b;
  row.decision = filters.evaluate(*id, meta);
  auto geometry = packed ? packed->read(*id, xyz, indices) : reference_geometry::extract(*id, j);
  if (!geometry || row.decision == Decision::Skip) return false;
  row.geometry = std::move(*geometry);
  if (!row.name.empty()) row.geometry.mesh->name = row.name;
  if (row.group.empty()) row.content = content_id(row.geometry);
  return true;
}

// Each engine sends renderer-local vertices. Place them relative to the placed
// instance once. Mirrored children need the opposite winding in the shared mesh.
bool append_member(Mesh &out, const Geometry &child, const Mat4 &inverse)
{
  const auto local = inverse * child.placement.world;
  const bool mirrored = dot(cross(local.column(0), local.column(1)), local.column(2)) < 0;
  const auto &mesh = *child.mesh;
  const uint32_t base = uint32_t(out.positions.size());
  for (const auto &p : mesh.positions) {
    const Vec3 v = local.point(p);
    if (!finite_bits(v.x) || !finite_bits(v.y) || !finite_bits(v.z)) return false;
    out.positions.push_back(v);
  }
  for (size_t i = 0; i < mesh.corner_verts.size(); i += 3) {
    out.corner_verts.push_back(base + mesh.corner_verts[i]);
    out.corner_verts.push_back(base + mesh.corner_verts[i + (mirrored ? 2 : 1)]);
    out.corner_verts.push_back(base + mesh.corner_verts[i + (mirrored ? 1 : 2)]);
    out.face_offsets.push_back(uint32_t(out.corner_verts.size()));
  }
  return true;
}

bool assemble(Batch &batch, const std::string &group, const std::vector<std::string> &members)
{
  const auto &first = batch.rows.at(members.front());
  if (members.size() != first.count) return false;
  Row row;
  row.name = first.name;
  row.target = Target{batch.source.scope, group, "instance1544", group};
  const Mat4 &root = first.root;
  const float det = dot(cross(root.column(0), root.column(1)), root.column(2));
  if (!finite_bits(det) || std::fabs(det) < 1e-30f) return false;
  auto id = reference_identity::identify(batch.source.engine, batch.source.scope, row.target,
                                         reference_identity::Origin::Native, root);
  if (!id || batch.rows.count(id->placement)) return false;
  auto inverse = root.inverse();
  auto mesh = std::make_shared<Mesh>();
  if (!row.name.empty()) mesh->name = row.name;
  row.decision = Decision::Filtered;
  for (const auto &key : members) {
    const auto &child = batch.rows.at(key);
    if (child.count != members.size() || child.name != row.name ||
        std::memcmp(child.root.m, root.m, sizeof(root.m)) != 0) return false;
    if (child.decision != Decision::Include) continue;
    if (!append_member(*mesh, child.geometry, inverse)) return false;
    row.decision = Decision::Include;
  }
  row.members = members;
  for (const auto &child : members) {
    for (const auto &alias : batch.rows.at(child).members) {
      if (batch.rows.count(alias)) return false;
      row.members.push_back(alias);
    }
  }
  std::sort(row.members.begin(), row.members.end());
  if (std::adjacent_find(row.members.begin(), row.members.end()) != row.members.end()) return false;
  // Earlier Godot and Unreal bridges described a renderer on the placed
  // root itself. Its stable object ID scopes the old route to this instance.
  if (batch.source.engine == "Godot" || batch.source.engine == "Unreal") {
    auto legacy = row.target;
    legacy.component = batch.source.engine == "Godot" ? "mesh" : "root";
    const auto key = batch.source.engine + "/" + route_key(legacy);
    if (!batch.rows.count(key)) row.members.push_back(key);
  }
  row.geometry = Geometry{*id, std::move(mesh)};
  row.content = content_id(row.geometry);
  for (const auto &key : members) batch.rows.erase(key);
  batch.rows.emplace(id->placement, std::move(row));
  return true;
}

std::optional<Batch> finish(Batch &&batch, Coverage coverage)
{
  // Group only after filtering. Map order keeps unchanged geometry stable if
  // sibling order changes. Never infer a deletion from an incomplete group.
  std::map<std::string, std::vector<std::string>> groups;
  for (const auto &[key, row] : batch.rows)
    if (!row.group.empty()) groups[row.group].push_back(key);
  for (const auto &[group, members] : groups) {
    // A bounded partial inventory may stop mid-instance. Keep that instance
    // untouched without blocking complete placements earlier in the packet.
    if (coverage == Coverage::Partial && members.size() < batch.rows.at(members.front()).count) {
      for (const auto &key : members) batch.rows.erase(key);
      ++batch.skipped;
      continue;
    }
    if (!assemble(batch, group, members)) return {};
  }
  batch.inventory.emplace(batch.source, coverage, batch.rows.size());
  for (const auto &[key, row] : batch.rows) {
    if (row.decision == Decision::Skip) batch.inventory->confirm_deleted(row.target);
    else batch.inventory->observe(row.target, row.decision);
  }
  return std::move(batch);
}

std::optional<Batch> decode_packed(Source source, const std::string &root, const std::string &bytes)
{
  if (source.engine != "Unity" || bytes.size() < 20) return {};
  Packed page{std::string_view(bytes).substr(4)};
  const auto count = page.word();
  const auto deleted = page.word();
  Batch batch;
  batch.skipped = page.word();
  const auto more = page.word();
  if (count > 32768 || deleted > 32768 || more > 1 || !batch.settings.read(root)) return {};
  batch.more = more != 0;
  batch.source = source;
  // Pages can omit inactive, unsupported or pending placements. Only explicit
  // engine deletion evidence is authoritative, including on the last page.
  reference_filters::Filters filters(batch.settings, capabilities(source.engine));
  for (uint32_t i = 0; i < count + deleted; ++i) {
    if (page.input.size() < (i < count ? 12u : 4u)) return {};
    const auto size = page.word();
    const auto xyz = i < count ? page.word() : 0;
    const auto indices = i < count ? page.word() : 0;
    if (size > 65536 || size > page.input.size()) return {};
    Json record;
    if (!ll125::parse_document(std::string(page.input.substr(0, size)), record)) return {};
    page.input.remove_prefix(size);
    if (!add(batch, filters, record, i >= count, &page, xyz, indices)) return {};
  }
  if (!page.input.empty()) return {};
  return finish(std::move(batch), Coverage::Partial);
}

// No Scene, editor or socket handles cross to the decoder.
std::optional<Batch> decode(Source source, const std::string &root, const std::string &bytes)
{
  if (bytes.compare(0, 4, "BRF1") == 0) return decode_packed(source, root, bytes);
  if (bytes.size() > limit) return {};
  Json doc;
  if (!ll125::parse_document(bytes, doc) || doc["complete"].type != Json::Bool ||
      doc["rows"].type != Json::Arr ||
      (doc["deleted"].type != Json::Arr && doc["deleted"].type != Json::Null)) return {};
  Batch batch;
  batch.source = source;
  if (!batch.settings.read(root)) return {};
  const auto coverage = doc["complete"].b ? Coverage::Complete : Coverage::Partial;
  const auto count = doc["rows"].size() + doc["deleted"].size();
  if (count > 65536) return {};
  reference_filters::Filters filters(batch.settings, capabilities(source.engine));
  for (const auto &row : doc["rows"].arr)
    if (!add(batch, filters, row, false)) return {};
  for (const auto &row : doc["deleted"].arr)
    if (!add(batch, filters, row, true)) return {};
  return finish(std::move(batch), coverage);
}

std::string directory(const std::string &storage, const Scope &scope)
{
  const auto key = artist126::syncsender::code(scope);
  if (key.empty() || storage.empty()) return {};
  return fs::join(storage, "references-" + std::to_string(fnv1a(key.data(), key.size())));
}

struct Tracked {
  std::string engine;
  Target target;
  bool deleted = false;
  std::string source_name;
  std::vector<std::string> members;
};

// Compact checkpoints travel with scene text, clones and undo, including detached
// tombstones. R7 owns only the expiring geometry copies in the private cache.
struct State {
  Scene &scene;
  Scope scope;
  reference_apply::References refs;
  reference_recovery::Store recovery;
  std::map<std::string, Tracked> tracked;
  std::vector<std::string> other;
  std::set<std::string> unresolved;

  State(Scene &s, const std::string &storage, const Scope &active)
      : scene(s), scope(active), refs(s), recovery(refs, directory(storage, active)) {}

  bool load(bool live_intake = false)
  {
    for (const auto &line : scene.reference_records) {
      Json j;
      if (line.size() > 4096 || !ll125::parse_document(line, j)) return false;
      // Keep child aliases outside the size-limited revision checkpoint. A
      // legacy peer can resend renderers after a restart without splitting a group.
      if (j["scope"].str == artist126::syncsender::code(scope) + "/members") {
        auto owner = tracked.find(j["parent"].str);
        if (owner == tracked.end()) other.push_back(line);
        else owner->second.members.push_back(j["child"].str);
        continue;
      }
      if (j["scope"].str != artist126::syncsender::code(scope)) {
        other.push_back(line);
        continue;
      }
      Target target{scope, j["object"].str, j["component"].str, j["asset"].str};
      const auto engine = j["engine"].str;
      auto id = reference_identity::identify(engine, scope, target, reference_identity::Origin::Native, {});
      if (!id || tracked.count(id->placement) || unresolved.count(id->placement)) return false;
      const auto &key = id->placement;
      RecoveryRecord record{{key, number(j["revision"].str), j["content"].str}, std::nullopt};
      if (j["previous"].type == Json::Str)
        record.previous = ChangeRecord{key, number(j["previous"].str), j["prior"].str};
      const bool deleted = record.confirmed.content_id == "reference-deleted";
      const auto object = number(j["id"].str);
      if (!object && j["id"].str != "0") return false;
      // Older scenes can contain a deleted or duplicated marked object. Keep
      // its checkpoint verbatim and block only that key, including creation.
      // U6 and recovery actions still require every binding to match.
      const auto *bound = refs.find(key);
      if (live_intake && object && (!bound || bound->id != object)) {
        if (!RevisionJournal(key).load(record)) return false;
        unresolved.insert(key);
        other.push_back(line);
        continue;
      }
      if (!refs.load(object, record, deleted)) return false;
      tracked.emplace(key, Tracked{engine, target, deleted, j["sourceName"].str, {}});
      // Undo and discarded edits reload the selection with the R4 object ID.
      // Legacy checkpoints without this field still use their original cache header.
      if (deleted && j["recovery"].type == Json::Str) {
        using Status = reference_recovery::State;
        const auto &value = j["recovery"].str;
        reference_recovery::Entry entry{key, record.confirmed.revision};
        if (value == "review") entry.state = Status::Review;
        else if (value != "missing") {
          entry.state = Status::Recoverable;
          entry.expires = number(value);
          if (!entry.expires) return false;
        }
        if (!recovery.load(entry, id->mesh)) return false;
      }
    }
    return true;
  }

  bool save()
  {
    auto records = other;
    for (const auto &[key, item] : tracked) {
      const auto &record = *refs.record(key);
      const auto *object = refs.find(key);
      JsonWriter w;
      w.obj().key("scope").str(artist126::syncsender::code(scope)).key("engine").str(item.engine)
          .key("object").str(item.target.object).key("component").str(item.target.component)
          .key("asset").str(item.target.asset).key("id").str(std::to_string(object ? object->id : 0))
          .key("revision").str(std::to_string(record.confirmed.revision)).key("content").str(record.confirmed.content_id);
      if (!item.source_name.empty()) w.key("sourceName").str(item.source_name);
      if (item.deleted) {
        using Status = reference_recovery::State;
        if (const auto *entry = recovery.checkpoint(key))
          w.key("recovery").str(entry->state == Status::Review ? "review" :
                                entry->state == Status::Missing ? "missing" : std::to_string(entry->expires));
      }
      if (record.previous)
        w.key("previous").str(std::to_string(record.previous->revision)).key("prior").str(record.previous->content_id);
      records.push_back(w.end().out);
      for (const auto &child : item.members) {
        JsonWriter alias;
        alias.obj().key("scope").str(artist126::syncsender::code(scope) + "/members")
            .key("parent").str(key).key("child").str(child);
        records.push_back(alias.end().out);
      }
    }
    if (scene.reference_records == records) return false;
    scene.reference_records.swap(records);
    return true;
  }

  bool erase(const std::string &key, Tracked &item, const Batch &batch, uint64_t revision, uint64_t now)
  {
    auto *object = refs.find(key);
    const auto *record = refs.record(key);
    if (!object || !object->mesh_filter() || !record || item.deleted) return false;
    auto id = reference_identity::identify(item.engine, scope, item.target, reference_identity::Origin::Native,
                                            object->world_matrix());
    if (!id) return false;
    // The placed mesh may already include shear. Its current local space and
    // matrix together reconstruct the exact reference after scene reload.
    Geometry copy{*id, object->mesh_filter()->mesh};
    item.deleted = recovery.confirm(Result::Deleted, record->confirmed, copy,
                                    revision, batch.settings, now);
    if (!item.deleted) Log::warn("Engine reference removal refused. The previous copy was retained.");
    return item.deleted;
  }

  bool migratable(const Row &row, uint64_t revision, std::string &label)
  {
    for (const auto &child : row.members) {
      if (unresolved.count(child)) return false;
      auto old = tracked.find(child);
      const auto *g = refs.find(child);
      if (old == tracked.end()) {
        if (g) return false;
        continue;
      }
      const auto *last = refs.record(child);
      if (!last || last->confirmed.revision >= revision || old->second.deleted || !g ||
          g->parent || !g->children.empty() || !g->mesh_filter() || !g->mesh_renderer() ||
          g->components.size() != 3) return false;
      if (g->name != "Engine Reference" && g->name != old->second.source_name && g->name != row.name) {
        if (!label.empty() && label != g->name) return false;
        label = g->name;
      }
    }
    return true;
  }

  bool apply(const Batch &batch, uint64_t revision, uint64_t now, bool &accepted)
  {
    bool changed = false;
    std::set<std::string> incoming, owned;
    for (const auto &[key, row] : batch.rows) {
      incoming.insert(row.members.begin(), row.members.end());
      if (row.decision == Decision::Filtered)
        for (const auto &member : row.members) changed |= refs.set_visible(member, revision, false);
    }
    for (auto &[key, item] : tracked) {
      if (item.engine != batch.source.engine || incoming.count(key)) continue;
      bool legacy = false;
      for (const auto &child : item.members) {
        owned.insert(child);
        const auto it = batch.rows.find(child);
        if (it != batch.rows.end() && it->second.decision != Decision::Skip) legacy = true;
      }
      if (legacy && !batch.rows.count(key)) continue;
      const auto *last = refs.record(key);
      const auto evidence = batch.inventory->evaluate(batch.source, item.target, last, revision);
      if (evidence == Result::Deleted && !item.deleted) {
        if (erase(key, item, batch, revision, now)) changed = true;
        else accepted = false;
      }
      if (evidence == Result::Hide) changed |= refs.set_visible(key, revision, false);
    }
    for (const auto &[key, row] : batch.rows) {
      if (row.decision != Decision::Include || unresolved.count(key) || owned.count(key)) continue;
      const auto *last = refs.record(key);
      if (last && revision <= last->confirmed.revision) continue;
      auto *object = refs.find(key);
      auto prior = tracked.find(key);
      std::string local;
      if (object && prior != tracked.end()) {
        const auto &name = prior->second.source_name;
        if (object->name != (name.empty() ? "Engine Reference" : name)) local = object->name;
      }
      if (!migratable(row, revision, local)) {
        // Keep the frozen group pending. A receipt here would suppress the
        // unchanged engine mesh even after the local conflict is resolved.
        accepted = false;
        Log::warn("Cannot consolidate engine references with conflicting local edits. Previous objects retained.");
        continue;
      }
      if (last && last->confirmed.content_id == row.content && object && reference_exclusion::excluded(*object) &&
          prior != tracked.end() && prior->second.members == row.members &&
          (row.name.empty() || prior->second.source_name == row.name)) {
        changed |= refs.set_visible(key, revision, true);
        continue;
      }
      if (row.name.empty() && prior != tracked.end() && !prior->second.source_name.empty())
        row.geometry.mesh->name = prior->second.source_name;
      const ChangeRecord change{key, revision, row.content};
      if (refs.apply(change, row.geometry) != RevisionResult::Applied) {
        accepted = false;
        Log::warn("Engine reference update refused. Check its saved placement.");
        continue;
      }
      auto &updated = tracked[key];
      updated.engine = batch.source.engine;
      updated.target = row.target;
      updated.deleted = false;
      updated.members = row.members;
      if (!row.name.empty()) updated.source_name = row.name;
      auto *root = refs.find(key);
      root->active = true;
      if (!local.empty()) root->name = local;
      else if (!updated.source_name.empty()) root->name = updated.source_name;
      // Retire only clean legacy markers once the complete replacement is live.
      for (const auto &child : row.members)
        if (tracked.erase(child)) scene.destroy(refs.find(child));
      changed = true;
    }
    if (changed) save();
    return changed;
  }
};

// A chunk is a separately padded base64 string. Reject noncanonical tail bits,
// padding inside a packet and byte counts that disagree with the grant.
bool append_chunk(std::string &out, const std::string &encoded, size_t bytes)
{
  constexpr std::string_view alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  if (encoded.size() != ((bytes + 2) / 3) * 4) return false;
  const auto chars = (bytes * 8 + 5) / 6;
  unsigned bits = 0, count = 0;
  for (size_t i = 0; i < chars; ++i) {
    const auto value = alphabet.find(encoded[i]);
    if (value == alphabet.npos) return false;
    bits = (bits << 6) | unsigned(value);
    count += 6;
    if (count < 8) continue;
    count -= 8;
    out.push_back(char((bits >> count) & 255));
  }
  return !(bits & ((1u << count) - 1)) && encoded.find_first_not_of('=', chars) == encoded.npos;
}

struct Channel {
  ll125::Binding binding;
  Source source;
  std::string bytes, request, status, path, storage, root;
  size_t total = 0, remaining = 0;
  double sent = 0, next = 0;
  uint64_t scene = 0, revision = 0;
  bool due = true;
  unsigned failures = 0;
  std::future<std::optional<Batch>> decoding;

  void reset(double now)
  {
    request.clear();
    bytes.clear();
    total = remaining = 0;
    next = now + 2;
  }

  bool append(const Json &j)
  {
    if (!remaining || j["offset"].type != Json::Num || j["offset"].num != double(bytes.size()) ||
        j["total"].type != Json::Num || !finite_bits(j["total"].num) ||
        j["total"].num < 1 || j["total"].num > (source.engine == "Unity" ? packed_limit : limit)) return false;
    if (!total) total = size_t(j["total"].num);
    if (j["total"].num != double(total) || bytes.size() >= total) return false;
    if (!append_chunk(bytes, j["data"].str, std::min(chunk, total - bytes.size()))) return false;
    if (total > limit && bytes.compare(0, 4, "BRF1") != 0) return false;
    --remaining;
    if (bytes.size() == total) remaining = 0;
    return true;
  }
};

}  // namespace

bool visit(Scene &scene, const std::string &storage, const Scope &scope, const Visitor &visitor, bool &changed, bool expire)
{
  changed = false;
  if (!visitor || directory(storage, scope).empty()) return false;
  State state(scene, storage, scope);
  if (!state.load()) return false;
  const auto now = std::time(nullptr);
  if (now <= 0 || (expire && !state.recovery.expire(uint64_t(now), false))) return false;
  const bool ok = visitor(state.recovery, [&](const reference_recovery::Entry &e) { return state.recovery.bytes(e); });
  if (state.recovery.changed()) changed = state.save();
  return ok;
}

struct Session::Impl {
  std::map<int, Channel> channels;
  // Only one large JSON tree at a time. Retire a cancelled decoder off the
  // frame path instead of waiting in the last async future's destructor.
  std::future<std::optional<Batch>> retired;
  void retire(Channel &channel)
  {
    if (channel.decoding.valid()) retired = std::move(channel.decoding);
  }
  bool busy()
  {
    if (retired.valid()) {
      if (retired.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return true;
      retired = {};
    }
    for (const auto &entry : channels)
      if (entry.second.decoding.valid()) return true;
    return false;
  }
  uint64_t serial = 0;
  double expire_at = 0;
  struct Panel {
    std::string scope, engine, notice, days;
    uint64_t session = 0;
    std::map<std::string, std::string> fields;
    std::vector<reference_recovery::Entry> entries;
    Settings settings;
    int policy = 0;
    bool open = false;
  } panel;
};

Session::Session() : impl_(std::make_unique<Impl>()) {}
Session::~Session() = default;
void Session::forget(int client)
{
  auto it = impl_->channels.find(client);
  if (it == impl_->channels.end()) return;
  impl_->retire(it->second);
  impl_->channels.erase(it);
}

bool Session::busy() const
{
  for (const auto &entry : impl_->channels) {
    const auto &c = entry.second;
    if (!c.request.empty() || c.decoding.valid() || c.due) return true;
  }
  return false;
}

void Session::clear()
{
  for (auto &entry : impl_->channels) impl_->retire(entry.second);
  impl_->channels.clear();
  impl_->panel = {};
}

bool Session::receive(int client, const std::string &line)
{
  if (line.size() <= 128 && line.find("saved1549") != std::string::npos) {
    Json event;
    auto it = impl_->channels.find(client);
    if (it != impl_->channels.end() && ll125::parse_document(line,event) && event["t"].str=="saved1549") {
      it->second.due=true;
      it->second.failures=0;
      it->second.next=0;
      return true;
    }
  }
  if (line.size() > 4096 || line.find("referenceChunk127") == std::string::npos) return false;
  Json j;
  if (!ll125::parse_document(line, j) || j["t"].str != "referenceChunk127") return false;
  auto it = impl_->channels.find(client);
  if (it == impl_->channels.end()) return true;
  auto &c = it->second;
  if (c.request.empty() || c.request != j["request"].str || c.binding.peer != j["peer"].str ||
      c.binding.session != j["session"].str || c.decoding.valid()) return true;
  if (!c.append(j)) {
    c.status = "Invalid reference data. Retrying.";
    c.reset(c.sent);
    c.due = ++c.failures < 3;
  }
  return true;
}

std::string Session::poll(Scene &scene, const std::string &storage, const std::string &root,
                          int client, const Peer &peer, const std::string &app,
                          double now, const Reserve &reserve, const std::function<bool()> &current, bool &changed, bool on_save)
{
  const auto engine = app.substr(0, app.find(' '));
  if (root.empty() || storage.empty() || !reserve || !current || !peer.accepts(peer.binding) ||
      (engine != "Unity" && engine != "Unreal" && engine != "Godot" && engine != "Blender")) {
    forget(client);
    return {};
  }
  // Never race two inventories of the same native scene.
  for (const auto &[other, channel] : impl_->channels)
    if (other != client && channel.source.engine == engine) return {};
  auto &c = impl_->channels[client];
  const bool same = ll125::matches(c.binding, peer.binding) && c.source.scope == peer.scope &&
                    c.source.engine == engine && c.path == scene.path && c.storage == storage && c.root == root;
  // Undo replaces the Scene instance. A quiet channel has no work to replay,
  // but an in-flight decode or a different document needs a fresh grant.
  if (same && on_save && !c.path.empty() && c.request.empty() && !c.decoding.valid())
    c.scene = scene.serial;
  if (!same || c.scene != scene.serial) {
    impl_->retire(c);
    c = Channel{};
    c.binding = peer.binding;
    c.source = {engine, peer.scope, ++impl_->serial};
    c.scene = scene.serial;
    c.path = scene.path;
    c.storage = storage;
    c.root = root;
  }
  if (c.decoding.valid()) {
    if (c.decoding.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return {};
    std::optional<Batch> batch;
    const auto completed = c.request;
    const bool signaled = c.due;
    c.due = ++c.failures < 3;
    try { batch = c.decoding.get(); }
    catch (const std::exception &) { Log::warn("Could not decode reference data."); }
    c.reset(now);
    if (!batch) {
      c.status = "Reference page rejected. Previous meshes retained.";
      return {};
    }
    if (batch->source.session != c.source.session || !current()) return {};
    State state(scene, storage, peer.scope);
    const auto timestamp = std::time(nullptr);
    if (timestamp <= 0 || !state.load(true)) {
      c.status = "Reference checkpoint mismatch. Sync skipped.";
      Log::warn("Reference checkpoint does not match the scene. Sync skipped.");
      return {};
    }
    Settings active;
    if (!active.read(root) || active.save() != batch->settings.save()) return {};
    // A no-op is a successful delivery, but a rejected update or a failed
    // recovery write must not advance the bridge's acknowledged baseline.
    bool accepted = true;
    changed |= state.apply(*batch, c.revision, uint64_t(timestamp), accepted);
    if (on_save && !accepted) {
      c.status = c.due ? "Reference update incomplete. Retrying." :
                         "Reference update incomplete. Resolve local conflicts or check recovery storage, then reconnect.";
      return {};
    }
    size_t included = 0, filtered = 0;
    for (const auto &pair : batch->rows) {
      included += pair.second.decision == Decision::Include;
      filtered += pair.second.decision == Decision::Filtered;
    }
    c.status = std::to_string(included) + " eligible, " + std::to_string(filtered) + " filtered";
    if (batch->skipped) c.status += ", " + std::to_string(batch->skipped) + " unsupported";
    c.failures = 0;
    c.due = signaled || batch->more;
    if (on_save) c.next = now;
    if (batch->more) {
      c.next = now;
      c.status += " (more pending)";
    }
    if (now >= impl_->expire_at) {
      if (!state.recovery.expire(uint64_t(timestamp), false)) Log::warn("Could not expire all reference recovery copies.");
      impl_->expire_at = now + 3600;
    }
    if (on_save) return "{\"t\":\"savedAck1549\",\"request\":\"" + completed + "\"}";
    return {};
  }
  if (on_save && c.request.empty() && !c.due) return {};
  if (now < c.next) return {};
  if (!c.request.empty() && c.remaining && now >= c.sent + 10) {
    c.due = ++c.failures < 3;
    c.status = c.due ? "Reference transfer interrupted. Retrying." : "Reference transfer paused. Save again or reconnect.";
    c.reset(now);
    return {};
  }
  if (c.remaining) return {};
  if (c.total && c.total == c.bytes.size()) {
    if (impl_->busy()) return {};
    c.decoding = std::async(std::launch::async, decode, c.source, root, std::move(c.bytes));
    return {};
  }
  if (c.request.empty()) {
    // The provider reserves beyond durable ceilings across reconnect, undo and restart.
    if (!current()) return {};
    const auto revision = reserve();
    if (!revision || !*revision) return {};
    c.due = false;
    c.revision = *revision;
    c.request = std::to_string(*revision);
  }
  c.sent = now;
  c.remaining = grant;
  JsonWriter w;
  w.obj().key("t").str("referencePoll127").key("project").str(peer.scope.project)
      .key("branch").str(peer.scope.branch).key("scene").str(peer.scope.scene)
      .key("peer").str(c.binding.peer).key("session").str(c.binding.session)
      .key("request").str(c.request).key("offset").integer(int64_t(c.bytes.size()));
  if (engine == "Unity") w.key("packed127").integer(1);
  return w.end().out;
}

bool Session::command(Scene &scene, const std::string &storage, const std::string &root,
                      const Scope &scope, const std::vector<std::string> &args, bool &changed)
{
  changed = false;
  Settings settings;
  if (!settings.read(root)) return false;
  if (args.size() == 5 && args[2] == "filter") {
    for (const auto &[client, channel] : impl_->channels) {
      if (channel.scene != scene.serial || !(scope == channel.source.scope)) continue;
      if (reference_filters::edit(settings, capabilities(channel.source.engine), args[3], args[4])) {
        if (!settings.write(root)) return false;
        clear();
        return true;
      }
    }
    return false;
  }
  return visit(scene, storage, scope, [&](reference_recovery::Store &store, const Size &size) {
    std::vector<reference_recovery::Entry> entries;
    const uint64_t now = uint64_t(std::time(nullptr));
    if (!store.list(now, entries)) return false;
    for (const auto &entry : entries) {
      if (args.size() <= 2) {
        using Status = reference_recovery::State;
        const auto action = entry.state == Status::Review ? "keep/remove" :
                            entry.state == Status::Recoverable ? "restore" : "remove";
        Log::info("Reference %s %s %s (%s bytes)", action, entry.placement.c_str(),
                  std::to_string(entry.revision).c_str(), std::to_string(size(entry).value_or(0)).c_str());
        continue;
      }
      if (args.size() != 5 || entry.placement != args[3] || entry.revision != number(args[4])) continue;
      if (args[2] == "restore") return store.restore(entry, now);
      if (args[2] == "keep") return store.keep(entry);
      if (args[2] == "remove") return store.remove(entry, settings, now);
    }
    return args.size() <= 2;
  }, changed);
}


bool Session::draw(ui::Context &u, ui::Layout &layout, Scene &scene, const std::string &storage,
                   const std::string &root, const Scope &scope, const std::function<bool()> &current,
                   bool *saved)
{
  if (saved) *saved = false;
  auto &panel = impl_->panel;
  const auto code = artist126::syncsender::code(scope);
  if (panel.scope != code) panel = {};
  if (code.empty() || !current) return false;
  auto refresh = [&](const Source &source) {
    const auto &engine = source.engine;
    Impl::Panel next;
    next.scope = code;
    next.session = source.session;
    next.engine = engine;
    if (!current() || !next.settings.read(root)) return false;
    bool changed = false;
    if (!visit(scene, storage, scope, [&](reference_recovery::Store &store, const Size &) {
          return store.list(uint64_t(std::time(nullptr)), next.entries);
        }, changed, false)) return false;
    const auto policy = next.settings.get("reference_deletion");
    next.policy = policy == "keep" ? 1 : policy == "review" ? 2 : 0;
    next.days = next.settings.get("reference_retention_days");
    const reference_filters::Filters filters(next.settings, capabilities(engine));
    for (const auto &option : filters.options()) next.fields[std::string(option.key)] = option.value;
    next.open = true;
    panel = std::move(next);
    return true;
  };
  // A reconnect can reuse both the client number and engine name. Bind edits to
  // the negotiated channel generation that supplied the visible fields.
  bool active = false;
  for (const auto &item : impl_->channels) {
    const auto &source = item.second.source;
    if (item.second.scene != scene.serial || !(scope == source.scope)) continue;
    if (u.button(layout.row(), "Review " + source.engine + " References") && !refresh(source)) {
      panel = {};
      Log::warn("Could not open the reference settings or recovery list.");
    }
    const auto &state = item.second;
    if (state.total && state.bytes.size() < state.total && !state.decoding.valid())
      u.label(layout.row(), source.engine + " reference page " +
              std::to_string(100 * state.bytes.size() / state.total) + "%");
    else if (!state.status.empty())
      u.label(layout.row(), state.status);
    active = active || panel.session == source.session;
  }
  if (!active) panel = {};
  if (!panel.open) return false;
  if (u.button(layout.row(), "Close Reference Settings")) { panel = {}; return false; }
  u.push_id(panel.session);
  u.label(layout.row(), panel.engine + " filters (project settings)");
  const auto caps = capabilities(panel.engine);
  const reference_filters::Filters filters(panel.settings, caps);
  for (const auto &option : filters.options()) {
    const std::string key(option.key);
    u.label(layout.row(), std::string(option.label) + (key == "reference_visibility" ? " (all, visible, hidden)" : ""));
    u.text_field(u.id(key), layout.row(), panel.fields[key], nullptr, option.label.data());
  }
  const char *const policies[] = {"Remove and back up", "Keep missing", "Review first"};
  u.label(layout.row(), "Confirmed deletions");
  u.combo(u.id("reference_deletion"), layout.row(), panel.policy, policies, 3);
  u.label(layout.row(), "Recovery days");
  u.text_field(u.id("reference_retention_days"), layout.row(), panel.days, nullptr, "Recovery days");
  if (u.button(layout.row(), "Save Reference Settings")) {
    auto next = panel.settings;
    const char *const values[] = {"recover", "keep", "review"};
    bool ok = current() && next.set("reference_deletion", values[panel.policy]) &&
              next.set("reference_retention_days", panel.days);
    for (const auto &[key, value] : panel.fields) ok = ok && reference_filters::edit(next, caps, key, value);
    if (ok && next.write(root)) {
      panel.settings = std::move(next);
      if (saved) *saved = true;
      // Discard outstanding grants and decoders without losing the negotiated peer.
      for (auto &entry : impl_->channels) {
        impl_->retire(entry.second);
        entry.second.reset(0);
      }
      panel.notice = "Saved. Filters apply on the next inventory.";
    }
    else panel.notice = "Check the values or refresh to reload changed settings.";
  }
  if (!panel.notice.empty()) u.label(layout.row(), panel.notice);
  u.label(layout.row(), "Missing and removed references in this scene");
  for (const auto &entry : panel.entries) {
    using Status = reference_recovery::State;
    u.push_id(entry.placement.c_str());
    u.label(layout.row(), entry.placement);
    u.tooltip(entry.placement);
    std::string action;
    if (entry.state == Status::Review && u.button(layout.row(), "Keep Missing")) action = "keep";
    if (entry.state == Status::Recoverable) {
      if (u.button(layout.row(), "Restore Reference")) action = "restore";
    }
    else if (u.button(layout.row(), "Remove Reference")) action = "remove";
    u.pop_id();
    if (action.empty()) continue;
    const std::vector<std::string> args{"livelink", "references", action, entry.placement, std::to_string(entry.revision)};
    bool changed = false;
    const bool ok = current() && command(scene, storage, root, scope, args, changed);
    u.pop_id();
    panel = {};
    if (!ok) Log::warn("Reference changed or expired. Refresh the recovery list.");
    return changed;
  }
  u.pop_id();
  return false;
}

}  // namespace bl::reference_session

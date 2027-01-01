// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_bake_adapter.h"
#include "ll125_charts.h"
#include "../../image/lightmap_export.h"
#include "../../core/hash.h"
#include "../../core/json.h"
#include "../../render/lightmapper.h"
#include "../../scene/scene.h"
#include "../../scene/link_update.h"
#include "../../scene/reference_exclusion.h"
#include "../../scene/bake_revision.h"
#include <cstring>

namespace bl::ll125 {
namespace {

struct PackedChart {
  std::vector<ChartCorner> corners;
  std::vector<Vec2> uv;
};

using Placements = std::map<uint64_t, Mat4>;
using Streams = std::map<uint64_t, std::vector<uint8_t>>;

// Field-by-field LE words. Receivers compare the ordered source triangle
// corners against the evaluated mesh before applying the corresponding UV2.
void word(std::vector<uint8_t> &bytes, uint32_t value) {
  for (int i = 0; i < 4; ++i) bytes.push_back(uint8_t(value >> (8 * i)));
}

void sample(std::vector<uint8_t> &bytes, float value) {
  uint32_t bits;
  std::memcpy(&bits, &value, sizeof(bits));
  word(bytes, bits);
}

// Preserve the bake's triangle order, including the UV permutation on mirrors.
bool append_owner(GameObject &object, const LightingData::Entry &entry, PackedChart &chart,
                  AtlasBinding &binding, std::vector<uint8_t> &stream) {
  const auto *renderer = object.get<MeshRenderer>();
  if (!renderer || !renderer->enabled || !renderer->contribute_gi || !renderer->show_in_renders ||
      renderer->receive_gi || !object.active_in_hierarchy() || object.get<SkinModifier>()) return false;
  const auto *mesh = object.evaluated_mesh(0);
  if (!mesh || !mesh->edit_basis.empty()) return false;
  const auto model = object.world_matrix();
  const uint64_t shape = lightmap_mesh_hash(*mesh);
  if (lightmap_placed_hash(shape, model) != entry.hash) return false;
  const auto &rm = mesh->render_mesh();
  const auto n = rm.indices.size();
  if (!n || n % 3 || n != entry.tri_uv.size() || rm.tri_corner.size() != n ||
      n > 300000 - chart.corners.size()) return false;
  const auto name = std::to_string(link_update::placement(object));
  const float det = dot(cross(model.dir({1,0,0}), model.dir({0,1,0})), model.dir({0,0,1}));
  if (!finite_bits(det) || det == 0) return false;
  uint64_t geometry = shape;
  stream.reserve(28 * n);
  for (size_t i = 0; i < n; ++i) {
    const size_t k = det < 0 && i % 3 ? i - i % 3 + (3 - i % 3) : i;
    const auto v = rm.indices[k], c = rm.tri_corner[k];
    if (v >= rm.positions.size() || c >= mesh->corner_verts.size() ||
        (!rm.uvs.empty() && v >= rm.uvs.size())) return false;
    chart.corners.push_back({model.point(rm.positions[v]), rm.uvs.empty() ? Vec2() : rm.uvs[v],
                             name, mesh->corner_verts[c], c});
    const Vec2 uv = entry.tri_uv[k];
    chart.uv.push_back(uv);
    const auto &p = rm.positions[v];
    word(stream, mesh->corner_verts[c]);
    word(stream, c);
    for (float value : {p.x, p.y, p.z, uv.x, uv.y}) sample(stream, value);
    geometry = mix_float(mix_float(hash_mix(geometry, c), uv.x), uv.y);
  }
  binding.geometry = geometry;
  binding.placement = lightmap_placed_hash(1, model);
  binding.texels_per_meter *= renderer->scale_in_lightmap;
  return true;
}

std::string snapshot(Scene &scene, const LightingData &data, BakeRequest request, float density,
                     uint32_t padding, std::vector<BakeOwner> &owners, Streams &streams, Placements &placements, bool color_only) {
  if (data.entries.empty()) return data.pages.empty() ? "" : "Incomplete lighting snapshot.";
  if (!data.scene_key || !request.current) return "Rebake stale lighting first.";
  std::map<int, PackedChart> charts;
  size_t total = 0;
  for (const auto &[id, entry] : data.entries) {
    if (size_t(entry.page) >= data.pages.size()) return "Missing atlas page.";
    if (entry.tri_uv.size() > 300000 - total) return "Atlas corner budget exceeded.";
    total += entry.tri_uv.size();
    auto *object = scene.find(id);
    const auto placement = object ? link_update::placement(*object) : 0;
    BakeOwner owner{placement, entry.page, {0, 0, 0, data.scene_key, density, {1,1,0,0}}};
    const auto *source = placement ? scene.find(placement) : nullptr;
    if (!source || reference_exclusion::excluded(*source) || reference_exclusion::excluded(*object) ||
        link_update::visible(scene, placement) != object ||
        !append_owner(*object, entry, charts[entry.page], owner.binding, streams[placement]))
      return "Recheck static geometry and placement for " + std::to_string(id) + ".";
    placements.emplace(placement, object->world_matrix());
    owners.push_back(owner);
  }

  request.flags = 0;
  if (!data.dir_pages.empty() && !color_only) request.flags |= AtlasDirection;
  if (!data.mask_pages.empty()) request.flags |= AtlasMask;
  for (auto [id, mode] : data.light_modes) {
    if (!id || mode < 1 || mode > 7) return "Invalid light membership.";
    if (mode == 2 || mode == 3) request.flags |= AtlasDirect;
    if (mode >= 4 && data.mask_pages.empty()) return "Missing shadow mask.";
  }
  size_t bytes = 0;
  for (const auto &[index, chart] : charts) {
    const auto &page = data.pages[index];
    request.width = page.width;
    request.height = page.height;
    const auto issue = image_export::atlas_issue(request.width, request.height, request.lightmap);
    if (!issue.empty()) return issue;
    const auto plan = plan_bake(request);
    if (plan.route != BakeRoute::Import) return plan.reason;
    if ((request.flags & AtlasDirection) && (size_t(index) >= data.dir_pages.size() ||
                                    data.dir_pages[index].alpha.empty()))
      return "Rebake to restore directional divisors.";
    const size_t stride = 12 + ((request.flags & AtlasDirection) ? 16 : 0) + (data.mask_pages.empty() ? 0 : 16);
    bytes += 48 + size_t(page.width) * page.height * stride;
    if (bytes > TransferLimits{}.bytes) return "Atlas snapshot exceeds the staging budget.";
    const auto checked = verify_baked_charts(chart.corners, chart.uv, page.width, page.height, padding);
    if (!checked.error.empty()) return "Atlas UV2 " + checked.error;
  }
  return {};
}

std::string message(const Scene &scene, const Binding &b, const BakeDelta &delta, const LightingData &data,
                    const Streams &streams, const Placements &placements, bool complete) {
  JsonWriter w;
  w.obj().key("t").str("ll125_atlas").key("feature").str("atlas").key("v").integer(1)
      .key("version").integer(1).key("peer").str(b.peer).key("scene").str(b.scene)
      .key("session").str(b.session).key("owner").str("0")
      .key("revision").str(std::to_string(delta.generation)).key("body").obj();
  auto records = [&](const char *name, const char *field, const auto &items) {
    w.key(name).arr();
    for (const auto &[id, bytes] : items)
      w.obj().key(field).str(std::to_string(id)).key("size").integer(int64_t(bytes.size())).end();
    w.end();
  };
  records("pages", "id", delta.pages);
  w.key("bindings").arr();
  for (const auto &[id, bytes] : delta.bindings) {
    w.obj().key("owner").str(std::to_string(id)).key("size").integer(int64_t(bytes.size()));
    // Unity rebuilds TRS, which can round differently. Preserve signed zero
    // and all other source bits so the receiver can check the original hash.
    if (complete && !placements.empty()) {
      w.key("worldBits").arr();
      for (float value : placements.at(id).m) {
        uint32_t bits;
        std::memcpy(&bits, &value, sizeof(bits));
        w.integer(bits);
      }
      w.end();
    }
    w.end();
  }
  w.end();
  records("corners", "owner", streams);
  w.key("clears").arr();
  for (auto id : delta.clears) w.str(std::to_string(id));
  std::vector<uint64_t> direct;
  w.end().key("directLights").arr();
  for (auto [id, mode] : data.light_modes)
    // Generated ordinals have no destination object ID. Their source
    // owns the direct-light state for the entire modifier stack.
    if ((mode == 2 || mode == 3) && (!(id >> 63) || scene.find(id))) {
      direct.push_back(id);
      w.str(std::to_string(id));
    }
  w.end();
  if (complete)
    w.key("bake127").str(bake_revision::content_id({delta.pages, delta.bindings, streams, delta.clears, direct}));
  w.end().end();
  // Older receivers cap the inner JSON header at 1 MiB. Preserve their
  // original exact hash path when optional proofs would exceed that budget.
  if (!placements.empty() && w.out.size() >= (1u << 20))
    return message(scene, b, delta, data, streams, {}, complete);
  w.out.push_back('\n');
  for (auto *items : {&delta.pages, &delta.bindings, &streams})
    for (const auto &item : *items)
      w.out.append(reinterpret_cast<const char *>(item.second.data()), item.second.size());
  return std::move(w.out);
}

}  // namespace

std::string BakeAdapter::submit(Scene &scene, const LightingData &data, const BakeRequest &request,
                                float density, uint32_t padding, const Binding &binding,
                                const Offer &offer, TransferQueue &queue,
                                const std::function<bool(uint64_t)> &allow) {
  if (session_line(offer, binding).empty() || !check(offer, "atlas", 1).supported ||
      !check(offer, "transport", 1).supported || !check(offer, "ack", 1).supported)
    return "Receiver lacks acknowledged atlas transport.";
  if (!matches(binding_, binding)) {
    *this = BakeAdapter{};
    binding_ = binding;
  }
  BakeRequest route = request;
  route.direction &= check(offer, "direction", 1).supported;
  route.mask &= check(offer, "mask", 1).supported;
  std::vector<BakeOwner> owners;
  Streams streams;
  Placements placements;
  const bool complete = check(offer, "bake127", 1).supported;
  // A full irradiance page is usable without the extra normal response.
  // Keep shadow-mask requirements intact and never rewrite the source bake.
  const bool color_only = complete && route.mode == BakeMode::Automatic &&
                          !route.direction && !data.dir_pages.empty();
  auto error = snapshot(scene, data, route, density, padding, owners, streams, placements, color_only);
  if (!error.empty()) return error;
  // Only publish the candidate state after the entire envelope fits the queue.
  auto next = transfer_;
  BakeDelta delta;
  if (complete && owners.empty() && (!data.dir_pages.empty() || !data.mask_pages.empty() || !data.light_modes.empty()))
    return "Incomplete lighting snapshot.";
  if (!next.prepare(data, owners, route.direction, route.mask, delta, complete, route.lightmap))
    return "Invalid baked atlas.";
  for (auto &owner : owners) {
    auto known = delta.page_content.find(owner.page);
    if (known == delta.page_content.end()) return "Missing atlas page identity.";
    owner.binding.page = known->second;
    // Equal pixels can move to a different index during repacking.
    auto old = confirmed_atlas_.find(owner.owner);
    if (old == confirmed_atlas_.end() || delta.bindings.count(owner.owner)) continue;
    const auto &ref = old->second.record().current;
    if (ref && ref->binding && ref->binding->page != uint32_t(owner.page) &&
        !encode_binding(owner.binding, delta.bindings[owner.owner])) return "Invalid repacked binding.";
  }
  if (delta.pages.empty() && delta.bindings.empty() && delta.clears.empty()) return {};
  artist126::lighting::AtlasHistory staged;
  if (!artist126::lighting::stage_atlas(binding.scene, owners, uint32_t(data.pages.size()), delta,
                                       {true, route.direction, route.mask}, confirmed_atlas_, staged, allow))
    return "Atlas bindings or lighting channels changed. Previous lighting kept.";
  std::map<uint64_t, uint64_t> geometry;
  for (const auto &owner : owners) {
    const auto known = confirmed_geometry_.find(owner.owner);
    geometry.emplace(owner.owner, owner.binding.geometry);
    if (!complete && (!delta.bindings.count(owner.owner) ||
        (!pending_ && known != confirmed_geometry_.end() && known->second == owner.binding.geometry)))
      streams.erase(owner.owner);
  }
  auto touched = delta.clears;
  for (const auto &entry : delta.bindings) touched.push_back(entry.first);
  if (!queue.push("atlas", delta.generation, message(scene, binding, delta, data, streams, placements, complete)))
    return "Atlas queue full. Retry after pending transfers.";
  // Only pages in the outgoing envelope count. A delta can reuse a confirmed page
  // or reference one encoded payload from several different chart indices.
  last_export_ = "Last atlas " + std::to_string(delta.generation) + " queued";
  if (color_only) last_export_ += "\nReceiver uses non-directional lighting. Blendity retains direction pages.";
  std::set<uint64_t> reported;
  for (const auto &[index, hash] : delta.page_content) {
    if (!delta.pages.count(hash) || !reported.insert(hash).second) continue;
    const auto found = delta.results.find(index);
    if (found == delta.results.end() || !found->second.transfer_bytes) continue;
    const auto &result = found->second;
    last_export_ += "\nPage " + std::to_string(index + 1) + "   " + result.fields.resolution +
                    "   " + result.fields.format + "   " + result.fields.compression;
    last_export_ += "\nTransfer payload   " + std::to_string(*result.transfer_bytes) + " bytes";
    if (result.runtime_bytes)
      last_export_ += "\nEstimated runtime memory   " + std::to_string(*result.runtime_bytes) +
                      " bytes (" + result.runtime_basis + ")";
  }
  pending_owners_ = std::move(touched);
  staged_atlas_ = std::move(staged);
  transfer_ = std::move(next);
  staged_geometry_ = std::move(geometry);
  pending_ = delta.generation;
  clearing_ = owners.empty();
  assigned_ = true;
  return {};
}

void BakeAdapter::check_pending(TransferQueue &queue, const std::function<bool(uint64_t)> &allow) {
  if (!pending_ || !allow) return;
  for (auto owner : pending_owners_) {
    if (allow(owner)) continue;
    // An already transmitted transaction must still receive its actual acknowledgement.
    const auto before = queue.depth();
    queue.cancel("atlas");
    if (queue.depth() < before) receipt(pending_, false);
    return;
  }
}

bool BakeAdapter::receipt(uint64_t revision, bool applied) {
  if (!pending_ || revision != pending_) return false;
  if (applied && !transfer_.confirm(revision)) return false;
  if (applied) confirmed_atlas_ = std::move(staged_atlas_);
  else staged_atlas_.clear();
  if (applied) confirmed_geometry_ = std::move(staged_geometry_);
  else confirmed_geometry_.clear(); // A superseded transaction may already have retired the old UVs.
  assigned_ = !applied || !clearing_;
  // The first line is visible even when the page details extend below the panel.
  last_export_.replace(0, last_export_.find('\n'), "Last atlas " + std::to_string(revision) +
                       (applied ? " applied" : " rejected or cancelled"));
  pending_owners_.clear();
  pending_ = 0;
  return true;
}

bool BakeAdapter::ack(const Json &line) {
  if (!pending_ || line["t"].str != "ll125_ack" || line["feature"].str != "atlas" ||
      line["v"].number() != 1 || line["owner"].str != "0" ||
      line["revision"].str != std::to_string(pending_) ||
      !matches(binding_, {line["peer"].str, line["scene"].str, line["session"].str})) return false;
  const auto &status = line["status"].str;
  return (status == "applied" || status == "rejected") && receipt(pending_, status == "applied");
}

bool BakeAdapter::tick(Scene &scene, const LightingData *data, const Offer &offer, const Binding &binding,
                       net::Server &, int, TransferQueue *queue, const std::function<bool(uint64_t)> &allow) {
  if (!matches(binding_, binding)) *this = BakeAdapter{};
  // Incomplete lighting is not a request to retire the previous bake.
  if (data && check(offer, "bake127", 1).supported &&
      (!data->pages.empty() || !data->dir_pages.empty() || !data->mask_pages.empty() ||
       !data->light_modes.empty())) return false;
  if (!queue || !assigned_ || (clearing_ && pending_) || (data && !data->entries.empty())) return false;
  return submit(scene, {}, {}, 0, 0, binding, offer, *queue, allow).empty() && pending_;
}

}  // namespace bl::ll125

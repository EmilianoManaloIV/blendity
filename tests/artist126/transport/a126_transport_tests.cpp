// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/transport/a126_transport.h"

namespace {
namespace transport = bl::artist126::transport;
using transport::Adaptive;
using transport::Budget;
using transport::Bytes;
using transport::Chunk;
using transport::Key;
using transport::MeshDelivery;
using transport::MeshMode;
using transport::Profile;
using transport::Queue;
using transport::Replica;
using transport::Result;
using transport::Stage;
using transport::Stream;
using transport::Transfer;

Bytes payload(std::string bytes) {
  return std::make_shared<const std::string>(std::move(bytes));
}

// Round 1175: Transfer queue.
void tests_round1175() {
  test("1175 transport: active mesh interrupts bulk and a stalled receiver can retry independently", [] {
    const Key map{1, Stream::Map}, active{1, Stream::Mesh}, background{2, Stream::Mesh};
    const auto map_bytes = payload("123456789");
    Queue stalled({64, 8, 4}), ready({64, 8, 4});
    CHECK(stalled.reset(1, true));
    CHECK(ready.reset(2, false));
    CHECK(stalled.enqueue({map, 7, Stage::Final, map_bytes}));
    CHECK(ready.enqueue({map, 7, Stage::Final, map_bytes}));

    const auto blocked = stalled.peek();
    const auto first_map = ready.peek();
    CHECK(blocked && blocked->offset == 0 && blocked->size == 4);
    CHECK(first_map && first_map->offset == 0 && first_map->size == 4);
    if (!blocked || !first_map) return;
    CHECK(stalled.finish(*blocked, Result::Blocked));
    CHECK(ready.finish(*first_map, Result::Sent));

    ready.set_active_mesh(active.id);
    CHECK(ready.enqueue({background, 1, Stage::Final, payload("other")}));
    CHECK(ready.enqueue({active, 7, Stage::Final, payload("edit")}));
    const auto first_mesh = ready.peek();
    CHECK(first_mesh && first_mesh->transfer.key == active && first_mesh->last());
    if (!first_mesh) return;
    CHECK(ready.finish(*first_mesh, Result::Sent));

    std::string received = first_map->transfer.bytes->substr(0, first_map->size);
    std::vector<Key> order;
    for (unsigned i = 0; i < 8; ++i) {
      const auto chunk = ready.peek();
      if (!chunk) break;
      order.push_back(chunk->transfer.key);
      if (chunk->transfer.key == map) received.append(*chunk->transfer.bytes, chunk->offset, chunk->size);
      CHECK(ready.finish(*chunk, Result::Sent));
    }
    const std::vector<Key> expected{background, background, map, map};
    CHECK(order == expected);
    CHECK(received == *map_bytes);
    CHECK(!ready.peek());
    CHECK(ready.queued_bytes() == 0);

    const auto retry = stalled.peek();
    CHECK(retry && retry->token == blocked->token && retry->offset == 0 && retry->session == 1);
    CHECK(stalled.finish(*blocked, Result::Sent));
    const auto remainder = stalled.peek();
    CHECK(remainder && remainder->offset == 4 && remainder->transfer.bytes == map_bytes);
    CHECK(!stalled.finish(*blocked, Result::Sent));
  });

  test("1175 transport: newer edit, deletion, and reconnect retire stale chunks", [] {
    const Key mesh{17, Stream::Mesh};
    Queue queue({32, 4, 3});
    CHECK(queue.reset(5, true));
    CHECK(queue.enqueue({mesh, 10, Stage::Preview, payload("old preview")}));
    const auto old_preview = queue.peek();
    CHECK(old_preview);
    if (!old_preview) return;
    CHECK(queue.finish(*old_preview, Result::Sent));
    const auto stale_chunk = queue.peek();
    CHECK(stale_chunk && stale_chunk->offset == 3);
    CHECK(queue.enqueue({mesh, 11, Stage::Preview, payload("new preview")}));
    CHECK(stale_chunk && !queue.finish(*stale_chunk, Result::Sent));
    CHECK(queue.size() == 1);
    CHECK(!queue.enqueue({mesh, 10, Stage::Final, payload("late exact")}));
    CHECK(queue.enqueue({mesh, 12, Stage::Delete, {}}));
    CHECK(!queue.enqueue({mesh, 11, Stage::Final, payload("deleted exact")}));
    const auto deletion = queue.peek();
    CHECK(deletion && deletion->transfer.stage == Stage::Delete && deletion->size == 0 && deletion->last());
    CHECK(deletion && queue.finish(*deletion, Result::Sent));
    CHECK(!queue.enqueue({mesh, 12, Stage::Preview, payload("deleted draw")}));
    CHECK(!queue.peek());
    CHECK(!queue.reset(5, true));
    CHECK(queue.reset(6, false));
    CHECK(deletion && !queue.finish(*deletion, Result::Sent));
    CHECK(!queue.enqueue({mesh, 1, Stage::Preview, payload("unsupported draw")}));
    CHECK(queue.enqueue({mesh, 1, Stage::Final, payload("new session exact")}));
    const auto exact = queue.peek();
    CHECK(exact && exact->session == 6 && exact->transfer.revision == 1 && exact->offset == 0);
  });

  test("1175 transport: bounded admission and failure preserve accepted work", [] {
    const Key mesh{3, Stream::Mesh}, map{3, Stream::Map}, other{4, Stream::Map};
    Queue queue({8, 1, 8, 2});
    CHECK(!queue.enqueue({mesh, 1, Stage::Final, payload("mesh")}));
    CHECK(queue.reset(4, true));
    const auto exact = payload("mesh");
    CHECK(queue.enqueue({mesh, 1, Stage::Final, exact}));
    CHECK(!queue.enqueue({mesh, 2, Stage::Final, payload("oversized")}));
    CHECK(!queue.enqueue({map, 1, Stage::Final, payload("tex")}));
    const auto first = queue.peek();
    CHECK(first && first->transfer.bytes == exact && queue.queued_bytes() == exact->size());
    if (!first) return;
    Chunk invalid = *first;
    ++invalid.size;
    CHECK(!queue.finish(invalid, Result::Sent));
    CHECK(queue.finish(*first, Result::Failed));
    CHECK(queue.queued_bytes() == 0 && !queue.peek());
    CHECK(!queue.enqueue({mesh, 1, Stage::Final, exact}));
    CHECK(queue.enqueue({mesh, 2, Stage::Final, exact}));
    const auto retry = queue.peek();
    CHECK(retry && retry->transfer.bytes == exact && retry->transfer.revision == 2);
    CHECK(retry && queue.finish(*retry, Result::Sent));
    CHECK(queue.enqueue({map, 1, Stage::Final, payload("tex")}));
    const auto second_key = queue.peek();
    CHECK(second_key && queue.finish(*second_key, Result::Sent));
    CHECK(!queue.enqueue({other, 1, Stage::Final, payload("third")}));
    CHECK(queue.reset(5, true));
    CHECK(queue.enqueue({other, 1, Stage::Final, payload("third")}));
  });

  test("1175 transport: canceling a newer preview retains the blocked exact edit", [] {
    const Key mesh{23, Stream::Mesh};
    const auto previous = payload("old mesh"), exact = payload("released edit");
    Queue sender({64, 4, 8});
    Replica receiver;
    CHECK(sender.reset(5, true));
    CHECK(receiver.reset(5, true));
    CHECK(receiver.apply(5, {mesh, 40, Stage::Final, previous}));
    CHECK(sender.enqueue({mesh, 41, Stage::Final, exact}));
    const auto first = sender.peek();
    CHECK(first && first->offset == 0 && first->size == 8 && !first->last());
    if (!first) return;
    std::string wire = first->transfer.bytes->substr(first->offset, first->size);
    CHECK(sender.finish(*first, Result::Sent));

    const auto blocked = sender.peek();
    CHECK(blocked && blocked->offset == first->size && blocked->last());
    if (!blocked) return;
    CHECK(sender.finish(*blocked, Result::Blocked));
    CHECK(!sender.enqueue({mesh, 42, Stage::Preview, payload("next edit")}));
    CHECK(!receiver.discard_preview(5, mesh, 42));
    CHECK(receiver.displayed(mesh) == previous && receiver.committed(mesh) == previous);

    const auto resume = sender.peek();
    CHECK(resume && resume->token == blocked->token && resume->offset == blocked->offset);
    CHECK(resume && resume->transfer.revision == 41 && resume->transfer.stage == Stage::Final);
    if (!resume) return;
    wire.append(*resume->transfer.bytes, resume->offset, resume->size);
    CHECK(wire == *exact);
    CHECK(sender.finish(*resume, Result::Sent));
    CHECK(!sender.peek());
    CHECK(receiver.apply(5, {mesh, resume->transfer.revision, Stage::Final, payload(wire)}));
    CHECK(receiver.displayed(mesh) && *receiver.displayed(mesh) == *exact);
    CHECK(receiver.committed(mesh) && *receiver.committed(mesh) == *exact);

    CHECK(sender.enqueue({mesh, 43, Stage::Final, payload("earlier exact")}));
    const auto earlier = sender.peek();
    CHECK(sender.enqueue({mesh, 44, Stage::Final, payload("latest exact")}));
    CHECK(earlier && !sender.finish(*earlier, Result::Sent));
    const auto latest = sender.peek();
    CHECK(latest && latest->transfer.revision == 44 && latest->transfer.stage == Stage::Final);
    CHECK(sender.enqueue({mesh, 45, Stage::Delete, {}}));
    CHECK(latest && !sender.finish(*latest, Result::Sent));
    const auto deletion = sender.peek();
    CHECK(deletion && deletion->transfer.revision == 45 && deletion->transfer.stage == Stage::Delete);
    CHECK(deletion && sender.finish(*deletion, Result::Sent));
    CHECK(!sender.peek());
  });
}

// Round 1176: Adaptive profiles.
void tests_round1176() {
  test("1176 transport: artist profiles trade preview rate and memory for quality", [] {
    Adaptive tuning;
    tuning.configure(Profile::Efficient);
    const Budget efficient = tuning.budget();
    tuning.configure(Profile::Balanced);
    const Budget balanced = tuning.budget();
    tuning.configure(Profile::Maximum);
    const Budget maximum = tuning.budget();
    CHECK(efficient.preview_interval_ms > balanced.preview_interval_ms);
    CHECK(balanced.preview_interval_ms > maximum.preview_interval_ms);
    CHECK(efficient.queue_bytes < balanced.queue_bytes && balanced.queue_bytes < maximum.queue_bytes);
    CHECK(efficient.preview_bytes < balanced.preview_bytes && balanced.preview_bytes < maximum.preview_bytes);
    CHECK(efficient.geometry_faces < balanced.geometry_faces && balanced.geometry_faces < maximum.geometry_faces);
    CHECK(efficient.texture_edge < balanced.texture_edge && balanced.texture_edge < maximum.texture_edge);

    tuning.configure(Profile::Custom, {75, 3u << 20, 1u << 18, 500, 64});
    const Budget custom = tuning.budget();
    CHECK(custom.preview_interval_ms == 75 && custom.queue_bytes == (3u << 20));
    CHECK(custom.preview_bytes == (1u << 18) && custom.geometry_faces == 500 && custom.texture_edge == 64);
    CHECK(tuning.allow_preview(Stream::Mesh, 0, custom.preview_bytes));
    tuning.note_preview(Stream::Mesh, 0);
    CHECK(!tuning.allow_preview(Stream::Mesh, 74, custom.preview_bytes));
    CHECK(tuning.allow_preview(Stream::Mesh, 75, custom.preview_bytes));
    CHECK(tuning.allow_preview(Stream::Map, 0, custom.preview_bytes));
    CHECK(!tuning.allow_preview(Stream::Map, 75, custom.preview_bytes + 1));

    tuning.configure(Profile::Custom, {0, 0, SIZE_MAX, SIZE_MAX, SIZE_MAX});
    CHECK(tuning.budget().preview_interval_ms > 0 && tuning.budget().queue_bytes > 0);
    CHECK(tuning.budget().preview_bytes <= tuning.budget().queue_bytes);
    CHECK(tuning.budget().geometry_faces < SIZE_MAX && tuning.budget().texture_edge < SIZE_MAX);
    CHECK(tuning.allow_preview(Stream::Mesh, 0, 1));
  });

  test("1176 transport: slow samples explain throttling and stable samples restore quality", [] {
    Adaptive tuning;
    for (Profile profile : {Profile::Balanced, Profile::Maximum, Profile::Efficient, Profile::Custom}) {
      tuning.configure(profile);
      const Budget base = tuning.budget();
      const auto slow = tuning.update({45.0, 0, SIZE_MAX});
      CHECK(slow.changed && std::string(slow.reason).find("frame") != std::string::npos);
      CHECK(slow.budget.preview_interval_ms > base.preview_interval_ms);
      CHECK(slow.budget.queue_bytes < base.queue_bytes && slow.budget.preview_bytes < base.preview_bytes);
      CHECK(slow.budget.geometry_faces < base.geometry_faces && slow.budget.texture_edge < base.texture_edge);
      const auto busy = tuning.update({15.0, slow.budget.queue_bytes, SIZE_MAX});
      CHECK(busy.changed && std::string(busy.reason).find("backlog") != std::string::npos);
      CHECK(busy.budget.queue_bytes < slow.budget.queue_bytes);
      const auto memory = tuning.update({15.0, 0, 1});
      CHECK(memory.changed && std::string(memory.reason).find("memory") != std::string::npos);
      CHECK(memory.budget.queue_bytes < busy.budget.queue_bytes);
      const auto invalid = tuning.update({kNaN, 0, 0});
      CHECK(!invalid.changed && invalid.budget.queue_bytes == memory.budget.queue_bytes);

      CHECK(!tuning.update({12.0, 0, SIZE_MAX}).changed);
      size_t recoveries = 0;
      for (unsigned i = 0; i < 48; ++i) {
        const auto calm = tuning.update({12.0, 0, SIZE_MAX});
        if (!calm.changed) continue;
        ++recoveries;
        CHECK(std::string(calm.reason).find("stable") != std::string::npos);
      }
      CHECK(recoveries > 0);
      CHECK(tuning.budget().queue_bytes == base.queue_bytes);
      CHECK(tuning.budget().preview_interval_ms == base.preview_interval_ms);
    }
  });

  test("1176 transport: exact edit still ships when previews are paused and the soft limit falls", [] {
    Adaptive tuning;
    tuning.configure(Profile::Custom, {500, 64u << 10, 0, 0, 0});
    CHECK(!tuning.allow_preview(Stream::Mesh, 500, 1));
    Queue queue({128u << 10, 4, 16u << 10});
    const Key mesh{12, Stream::Mesh};
    const auto exact = payload(std::string(96u << 10, 'm'));
    CHECK(queue.reset(2, true));
    queue.set_byte_budget(tuning.update({65.0, 0, 100}).budget.queue_bytes);
    CHECK(!queue.enqueue({mesh, 1, Stage::Preview, exact}));
    CHECK(queue.enqueue({mesh, 1, Stage::Final, exact}));
    queue.set_byte_budget(0);
    size_t offset = 0;
    for (unsigned i = 0; i < 6; ++i) {
      const auto next = queue.peek();
      CHECK(next && next->transfer.stage == Stage::Final && next->transfer.bytes == exact);
      if (!next) return;
      CHECK(next->offset == offset);
      offset += next->size;
      CHECK(queue.finish(*next, Result::Sent));
    }
    CHECK(offset == exact->size() && !queue.peek());
  });
}

// Round 1177: Geometry previews.
Mesh curved_mesh(float scale = 1.0f) {
  constexpr uint32_t side = 24;
  Mesh mesh;
  mesh.name = "Cabinet handle";
  for (uint32_t y = 0; y <= side; ++y) {
    for (uint32_t x = 0; x <= side; ++x) {
      const float u = float(x) / side, v = float(y) / side;
      mesh.positions.emplace_back(scale * u, scale * v, scale * u * v * 0.1f);
    }
  }
  for (uint32_t y = 0; y < side; ++y) {
    for (uint32_t x = 0; x < side; ++x) {
      const uint32_t corner = y * (side + 1) + x;
      const uint32_t face[] = {corner, corner + 1, corner + side + 2, corner + side + 1};
      const int32_t material = x < side / 2 ? 0 : 2;
      mesh.face_material.push_back(material);
      for (uint32_t vertex : face) {
        mesh.corner_verts.push_back(vertex);
        // Each slot uses its own UV tile, including both sides of the seam.
        mesh.uvs.emplace_back(float(material) + float(vertex % (side + 1)) / side,
                              float(vertex / (side + 1)) / side);
      }
      mesh.face_offsets.push_back(static_cast<uint32_t>(mesh.corner_verts.size()));
    }
  }
  return mesh;
}

void tests_round1177() {
  test("1177 transport: per-object modes choose a proxy, held accurate view, or full display", [] {
    CHECK(transport::mesh_delivery(MeshMode::Simplified, true, true) == MeshDelivery::Proxy);
    CHECK(transport::mesh_delivery(MeshMode::LastAccurate, true, true) == MeshDelivery::Skip);
    CHECK(transport::mesh_delivery(MeshMode::Full, true, true) == MeshDelivery::AccuratePreview);
    for (MeshMode mode : {MeshMode::Simplified, MeshMode::LastAccurate, MeshMode::Full}) {
      CHECK(transport::mesh_delivery(mode, true, false) == MeshDelivery::Skip);
      CHECK(transport::mesh_delivery(mode, false, false) == MeshDelivery::Exact);
      CHECK(transport::mesh_delivery(mode, false, true) == MeshDelivery::Exact);
    }

    const Key active{8, Stream::Mesh}, other{9, Stream::Mesh};
    const auto before = payload("saved handle"), proxy = payload("temporary handle"), end = payload("edited handle");
    Replica receiver;
    CHECK(receiver.reset(7, true));
    CHECK(receiver.apply(7, {active, 1, Stage::Final, before}));
    CHECK(receiver.apply(7, {other, 1, Stage::Final, payload("other object")}));
    const auto other_mesh = receiver.committed(other);
    CHECK(receiver.apply(7, {active, 2, Stage::Preview, proxy}));
    CHECK(receiver.displayed(active) == proxy && receiver.committed(active) == before);
    CHECK(receiver.displayed(other) == other_mesh && receiver.committed(other) == other_mesh);
    CHECK(!receiver.discard_preview(7, active, 1));
    CHECK(receiver.discard_preview(7, active, 2));
    CHECK(receiver.displayed(active) == before);
    CHECK(!receiver.apply(7, {active, 2, Stage::Preview, proxy}));
    CHECK(receiver.apply(7, {active, 3, Stage::Final, end}));
    CHECK(!receiver.apply(7, {active, 2, Stage::Final, before}));
    CHECK(receiver.displayed(active) == end && receiver.committed(active) == end);

    CHECK(receiver.reset(8, false));
    CHECK(!receiver.apply(7, {active, 3, Stage::Final, end}));
    CHECK(!receiver.apply(8, {active, 1, Stage::Preview, proxy}));
    CHECK(receiver.apply(8, {active, 1, Stage::Final, before}));
    CHECK(receiver.displayed(active) == before && receiver.committed(active) == before);
  });

  test("1177 transport: curved proxy keeps the material slots and UV tiles of the original", [] {
    const Mesh source = curved_mesh();
    const size_t original_faces = source.face_count();
    constexpr size_t target = 48;
    const auto proxy = transport::simplify_mesh(source, target);
    CHECK(proxy && proxy->face_count() > 0 && proxy->face_count() <= target);
    if (!proxy) return;
    CHECK(proxy->name == source.name);
    CHECK(structurally_valid(*proxy));
    CHECK(proxy->positions.size() < source.positions.size());
    CHECK(proxy->has_uvs());
    CHECK(std::find(proxy->face_material.begin(), proxy->face_material.end(), 0) != proxy->face_material.end());
    CHECK(std::find(proxy->face_material.begin(), proxy->face_material.end(), 2) != proxy->face_material.end());
    bool correct_tiles = proxy->has_uvs();
    for (size_t face = 0; correct_tiles && face < proxy->face_count(); ++face) {
      const int32_t slot = proxy->material_of(face);
      for (size_t corner = proxy->face_offsets[face]; corner < proxy->face_offsets[face + 1]; ++corner) {
        const Vec2 uv = proxy->uvs[corner];
        correct_tiles = correct_tiles && uv.x >= slot && uv.x <= slot + 1 && uv.y >= 0 && uv.y <= 1;
      }
    }
    CHECK(correct_tiles);
    CHECK(source.face_count() == original_faces && original_faces > target);
    CHECK(source.has_uvs());
    CHECK(source.positions.back().x == 1.0f && source.positions.back().y == 1.0f);
  });

  test("1177 transport: unsafe geometry leaves accurate data eligible for delivery", [] {
    constexpr size_t target = 48;
    CHECK(!transport::simplify_mesh(Mesh{}, target));
    Mesh no_area = curved_mesh();
    for (Vec3 &point : no_area.positions) point = Vec3(point.x, 0.0f, 0.0f);
    CHECK(!transport::simplify_mesh(no_area, target));
    Mesh invalid = curved_mesh();
    invalid.positions.back().z = kNaN;
    CHECK(!transport::simplify_mesh(invalid, target));
    invalid = curved_mesh();
    invalid.corner_verts.back() = static_cast<uint32_t>(invalid.positions.size());
    CHECK(!transport::simplify_mesh(invalid, target));
    invalid = curved_mesh();
    invalid.uvs.pop_back();
    CHECK(!transport::simplify_mesh(invalid, target));
    CHECK(transport::mesh_delivery(MeshMode::Simplified, false, true) == MeshDelivery::Exact);

    for (float scale : {1e-20f, 1e20f}) {
      const auto proxy = transport::simplify_mesh(curved_mesh(scale), target);
      CHECK(!proxy || (proxy->face_count() > 0 && proxy->face_count() <= target && structurally_valid(*proxy)));
    }
  });
}

// Round 1179: Texture previews.
Bitmap two_color_map() {
  Bitmap map;
  map.width = 8;
  map.height = 4;
  const uint8_t left[] = {0, 17, 88, 220}, right[] = {200, 90, 22, 50};
  for (int y = 0; y < map.height; ++y) {
    for (int x = 0; x < map.width; ++x) {
      const uint8_t *pixel = x < map.width / 2 ? left : right;
      map.rgba8.insert(map.rgba8.end(), pixel, pixel + 4);
    }
  }
  return map;
}

// Use uncompressed TGA to verify the encoded dimensions, channel order and
// alpha bytes. The joined tests exercise the editor's production codecs.
std::string encode_test_map(const Bitmap &map) {
  std::string bytes(18, '\0');
  bytes[2] = 2;  // Uncompressed true color.
  bytes[12] = static_cast<char>(map.width & 255);
  bytes[13] = static_cast<char>(map.width >> 8);
  bytes[14] = static_cast<char>(map.height & 255);
  bytes[15] = static_cast<char>(map.height >> 8);
  bytes[16] = 32;
  bytes[17] = 0x28;  // Top-left origin, 8 bits of alpha.
  for (size_t pixel = 0; pixel < map.rgba8.size(); pixel += 4) {
    bytes += static_cast<char>(map.rgba8[pixel + 2]);
    bytes += static_cast<char>(map.rgba8[pixel + 1]);
    bytes += static_cast<char>(map.rgba8[pixel]);
    bytes += static_cast<char>(map.rgba8[pixel + 3]);
  }
  return bytes;
}

void tests_round1179() {
  test("1179 transport: a small RGBA map appears before the chosen exact bytes", [] {
    const Bitmap artist_map = two_color_map();
    const auto final = payload(encode_test_map(artist_map));
    const Key map{11, Stream::Map};
    Queue sender({1024, 4, 256});
    Replica receiver;
    CHECK(sender.reset(13, true) && receiver.reset(13, true));
    CHECK(transport::queue_texture(sender, map, 1, artist_map, final, 2, encode_test_map));
    const auto preview = sender.peek();
    CHECK(preview && preview->transfer.stage == Stage::Preview && preview->last());
    if (!preview || !preview->transfer.bytes) return;
    const uint8_t expected_preview[] = {
        0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2, 0, 1, 0, 32, 0x28,
        88, 17, 0, 220, 22, 90, 200, 50};
    const std::string expected(reinterpret_cast<const char *>(expected_preview), sizeof(expected_preview));
    CHECK(*preview->transfer.bytes == expected);
    CHECK(preview->size < final->size());
    CHECK(receiver.apply(preview->session, preview->transfer));
    CHECK(receiver.displayed(map) == preview->transfer.bytes && !receiver.committed(map));
    CHECK(sender.finish(*preview, Result::Sent));

    const auto exact = sender.peek();
    CHECK(exact && exact->last() && exact->transfer.stage == Stage::Final);
    if (!exact) return;
    CHECK(exact->transfer.revision == preview->transfer.revision && exact->transfer.key == map);
    CHECK(exact->transfer.bytes == final);
    CHECK(receiver.apply(exact->session, exact->transfer));
    CHECK(sender.finish(*exact, Result::Sent));
    CHECK(!sender.peek());
    CHECK(!receiver.apply(preview->session, preview->transfer));
    CHECK(receiver.displayed(map) == final && receiver.committed(map) == final);
  });

  test("1179 transport: failed texture preview and unsupported peer keep exact quality", [] {
    const Key map{5, Stream::Map};
    const Bitmap source = two_color_map();
    const auto previous = payload("previous exact");
    const auto final = payload(encode_test_map(source));
    Queue sender({1024, 4, 256});
    Replica receiver;
    CHECK(sender.reset(9, true) && receiver.reset(9, true));
    CHECK(receiver.apply(9, {map, 6, Stage::Final, previous}));
    CHECK(transport::queue_texture(sender, map, 7, source, final, 2, encode_test_map));
    const auto failed_preview = sender.peek();
    CHECK(failed_preview && failed_preview->transfer.stage == Stage::Preview);
    if (!failed_preview) return;
    CHECK(sender.finish(*failed_preview, Result::Failed));
    CHECK(receiver.displayed(map) == previous && receiver.committed(map) == previous);
    const auto chosen = sender.peek();
    CHECK(chosen && chosen->transfer.stage == Stage::Final && chosen->transfer.bytes == final);
    if (!chosen) return;
    CHECK(receiver.apply(chosen->session, chosen->transfer));
    CHECK(sender.finish(*chosen, Result::Sent));

    const auto redraft = transport::texture_preview(source, 2, encode_test_map);
    CHECK(receiver.apply(9, {map, 8, Stage::Preview, redraft}));
    CHECK(receiver.displayed(map) == redraft && receiver.committed(map) == final);
    CHECK(receiver.discard_preview(9, map, 8));
    CHECK(!receiver.apply(9, {map, 8, Stage::Preview, redraft}));
    CHECK(!receiver.apply(failed_preview->session, failed_preview->transfer));
    CHECK(receiver.displayed(map) == final && receiver.committed(map) == final);

    size_t encode_calls = 0;
    const auto failed_encoder = [&](const Bitmap &) {
      ++encode_calls;
      return std::string{};
    };
    CHECK(transport::queue_texture(sender, map, 8, source, final, 2, failed_encoder));
    CHECK(encode_calls == 1 && sender.size() == 1);
    const auto fallback = sender.peek();
    CHECK(fallback && fallback->transfer.stage == Stage::Final && fallback->transfer.bytes == final);

    CHECK(sender.reset(10, false));
    CHECK(transport::queue_texture(sender, map, 1, source, final, 2, failed_encoder));
    CHECK(encode_calls == 1 && sender.size() == 1);
    const auto unsupported = sender.peek();
    CHECK(unsupported && unsupported->transfer.stage == Stage::Final && unsupported->transfer.bytes == final);
  });

  test("1179 transport: float data maintains HDR channels and invalid input can use the final", [] {
    Bitmap data;
    data.width = 1;
    data.height = 4;
    data.is_float = true;
    data.rgbaf = {8.5f, -0.5f, 0.4f, 0.9f, 8.5f, -0.5f, 0.4f, 0.9f,
                  9.25f, 0.6f, -2.0f, 1.0f, 9.25f, 0.6f, -2.0f, 1.0f};
    const std::vector<float> expected{8.5f, -0.5f, 0.4f, 0.9f, 9.25f, 0.6f, -2.0f, 1.0f};
    size_t calls = 0;
    const auto encoder = [&](const Bitmap &small) {
      ++calls;
      CHECK(small.is_float && small.width == 1 && small.height == 2);
      CHECK(small.rgba8.empty() && small.rgbaf == expected);
      return std::string(reinterpret_cast<const char *>(small.rgbaf.data()), small.rgbaf.size() * sizeof(float));
    };
    CHECK(transport::texture_preview(data, 2, encoder));
    CHECK(!transport::texture_preview(data, 4, encoder));
    CHECK(calls == 1);
    data.rgbaf.pop_back();
    CHECK(!transport::texture_preview(data, 2, encoder));
    const auto exact = payload("selected float map");
    Queue sender;
    CHECK(sender.reset(1, true));
    CHECK(transport::queue_texture(sender, {1, Stream::Map}, 1, data, exact, 2, encoder));
    CHECK(calls == 1);
    const auto fallback = sender.peek();
    CHECK(fallback && fallback->transfer.stage == Stage::Final && fallback->transfer.bytes == exact);
  });
}

}  // namespace

void test_a126_transport() {
  tests_round1175();
  tests_round1176();
  tests_round1177();
  tests_round1179();
}

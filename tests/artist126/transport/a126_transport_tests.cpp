// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "editor/artist126/transport/a126_transport.h"

namespace {
namespace transport = bl::artist126::transport;
using transport::Adaptive;
using transport::Budget;
using transport::Bytes;
using transport::Chunk;
using transport::Key;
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

}  // namespace

void test_a126_transport() {
  tests_round1175();
  tests_round1176();
}

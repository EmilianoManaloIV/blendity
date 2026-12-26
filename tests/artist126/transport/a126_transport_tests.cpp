// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "editor/artist126/transport/a126_transport.h"

namespace {
namespace transport = bl::artist126::transport;
using transport::Bytes;
using transport::Chunk;
using transport::Key;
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

}  // namespace

void test_a126_transport() {
  tests_round1175();
}

// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone CPU stress probe. Build with a126_transport_queue.cpp and -Isrc.
#include "editor/artist126/transport/a126_transport_queue.h"

#include <array>
#include <cstdio>
#include <random>

using namespace bl::artist126::transport;

int main() {
  std::mt19937 random(1175);
  constexpr size_t capacity = 32768;
  Queue queue({capacity, 24, 127, 16});
  if (!queue.reset(1, true)) return 1;
  std::array<uint64_t, 16> latest{};
  size_t blocked = 0, admitted = 0, completed = 0;
  for (uint64_t tick = 1; tick <= 100000 || queue.size(); ++tick) {
    if (tick > 101000) return 2;
    if (tick <= 100000 && random() % 3 == 0) {
      const size_t index = random() % latest.size();
      Key key{index + 1, index % 2 ? Stream::Mesh : Stream::Map};
      if (key.stream == Stream::Mesh) queue.set_active_mesh(key.id);
      auto exact = std::make_shared<const std::string>(1 + random() % 4096, 'x');
      auto small = std::make_shared<const std::string>(64, 'p');
      if (queue.enqueue_pair({key, tick, Stage::Preview, small}, {key, tick, Stage::Final, exact})) {
        latest[index] = tick;
        ++admitted;
      }
      if (latest[index] && queue.enqueue({key, latest[index], Stage::Preview, small})) return 3;
    }
    if (queue.queued_bytes() > capacity || queue.size() > 24) return 4;
    auto c = queue.peek();
    if (!c) continue;
    auto &t = c->transfer;
    if (latest.at(t.key.id - 1) != t.revision || !c->size || c->size > 127) return 5;
    const bool stall = tick <= 100000 && random() % 5 == 0;
    if (!queue.finish(*c, stall ? Result::Blocked : Result::Sent)) return 6;
    if (stall) {
      ++blocked;
      const auto retry = queue.peek();
      if (!retry || retry->token != c->token || retry->offset != c->offset) return 7;
    } else {
      if (queue.finish(*c, Result::Sent)) return 8;
      if (c->last() && t.stage == Stage::Final) ++completed;
    }
  }
  std::printf("100000 steps, %zu admitted pairs or finals, %zu blocked attempts, %zu completed finals\n",
              admitted, blocked, completed);
  return queue.queued_bytes() || !blocked || !completed;
}

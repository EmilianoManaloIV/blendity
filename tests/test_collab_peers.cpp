// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_peers.h"

namespace {

bool pass_frames(bl::collab::PeerProject &sender, const std::string &target,
                 bl::collab::PeerProject &receiver, const std::string &source, bool &moved) {
  for (std::string frame = sender.next(target); !frame.empty(); frame = sender.next(target)) {
    moved = true;
    if (!receiver.receive(source, frame)) return false;
    sender.sent(target);
  }
  return true;
}

bool settle(bl::collab::PeerProject &host, bl::collab::PeerProject &first, bl::collab::PeerProject &second) {
  for (int cycle = 0; cycle < 64; ++cycle) {
    bool moved = false;
    if (!pass_frames(host, "first", first, "host", moved) || !pass_frames(first, "host", host, "first", moved) ||
        !pass_frames(host, "second", second, "host", moved) || !pass_frames(second, "host", host, "second", moved)) return false;
    if (!moved) return true;
  }
  return false;
}

}  // namespace

void run_collab_peer_tests() {
  using namespace bl::collab;
  test("Collaboration: chunked messages reassemble in order and reject offset changes", [] {
    MessageChunks send, receive, invalid;
    const std::string payload(150000, 'q');
    CHECK(send.queue({MessageKind::Revision, {payload}}));
    std::optional<Message> result;
    std::string first = send.next();
    CHECK(first.size() == MessageChunks::frame_limit);
    CHECK(receive.receive(first, result) && !result);
    auto corrupt = first;
    corrupt[7] = 1;
    CHECK(!invalid.receive(corrupt, result));
    for (send.sent();; send.sent()) {
      const std::string next = send.next();
      if (next.empty()) break;
      CHECK(receive.receive(next, result));
    }
    CHECK(result.has_value() && result->fields[0] == payload);
  });

  test("Collaboration: three replicas converge after independent edits and an offline conflict", [] {
    const std::filesystem::path root = std::filesystem::u8path(test_dir()) / ("collab-" + new_collaboration_id());
    PeerProject host(root / "host"), first(root / "first"), second(root / "second");
    std::string error;
    CHECK(host.project().open(error) && first.project().open(error) && second.project().open(error));
    CHECK(host.project().create("1234567890abcdef1234567890abcdef", "Replica test", error));
    host.host();
    CHECK(host.add("first", false) && first.add("host", true));
    CHECK(host.add("second", false) && second.add("host", true));
    if (!settle(host, first, second)) {
      CHECK(false);
      return;
    }
    CHECK(host.project().head() == first.project().head() && first.project().head() == second.project().head());
    CHECK(first.submit({{{"scenes/a/scene/transform/1", {}, "one"}}}, error));
    CHECK(second.submit({{{"scenes/b/scene/transform/1", {}, "two"}}}, error));
    CHECK(settle(host, first, second));
    CHECK(!first.editing() && !second.editing());
    CHECK(first.project().records() == second.project().records() && host.project().records() == first.project().records());
    CHECK(record_value(host.project().records(), "scenes/a/scene/transform/1") == "one");
    CHECK(record_value(host.project().records(), "scenes/b/scene/transform/1") == "two");
    first.remove("host");
    host.remove("first");
    CHECK(first.submit({{{"notes/project.md", {}, "Offline copy\n"}}}, error));
    CHECK(host.submit({{{"notes/project.md", {}, "Host copy\n"}}}, error));
    CHECK(settle(host, first, second));
    CHECK(host.add("first", false) && first.add("host", true));
    CHECK(settle(host, first, second));
    CHECK(host.conflict() && host.conflict()->conflicts.count("notes/project.md") == 1);
    CHECK(host.resolve({{"notes/project.md", "Reviewed copy\n"}}, error));
    CHECK(settle(host, first, second));
    CHECK(host.project().head() == first.project().head() && first.project().head() == second.project().head());
    CHECK(record_value(first.project().records(), "notes/project.md") == "Reviewed copy\n");
  });
}

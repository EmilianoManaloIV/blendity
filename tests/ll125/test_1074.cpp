// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/net_server.h"
#include "../../src/editor/ll125/ll125_transport.h"

#include <chrono>
#include <thread>

void run_ll125_1074_tests() {
  using namespace bl::ll125;
  test("Live Link reconnect resumes exactly the staged prefix at 10, 50 and 99 percent", [] {
    const Binding first{"unity-a", "room", "s1"}, second{"unity-a", "room", "s2"};
    std::string data;
    for (int i = 0; i < 100; ++i) data += std::string(300, char(i));
    for (size_t cut : {10u, 50u, 99u}) {
      TransferQueue tx(first, {30000, 1, 300}), rx(first, {30000, 1, 300});
      CHECK(tx.push("atlas", 8, data));
      std::string visible;
      TransferChunk part;
      for (size_t i = 0; i < 100; ++i) {
        if (i == cut) {
          TransferCursor old, fresh;
          CHECK(rx.prefix("atlas", old) && old.offset == cut * 300);
          CHECK(tx.peek(part));
          CHECK(!rx.rebind({"unity-b", "room", "s2"}));
          CHECK(!rx.rebind({"unity-a", "hall", "s2"}));
          CHECK(rx.rebind(second) && tx.rebind(second));
          CHECK(!rx.receive(part, visible) && !tx.resume(old));
          CHECK(rx.prefix("atlas", fresh));
          auto bad = fresh;
          ++bad.revision;
          CHECK(!tx.resume(bad));
          bad = fresh;
          ++bad.crc;
          CHECK(!tx.resume(bad));
          CHECK(tx.resume(fresh));
        }
        CHECK(tx.peek(part) && part.cursor.offset == i * 300);
        CHECK(part.codec == "rle" && part.bin.size() == 4);
        CHECK(rx.receive(part, visible));
        CHECK(tx.advance(part));
        CHECK(i == 99 ? visible == data : visible.empty());
      }
      CHECK(!rx.bytes() && !tx.bytes() && !rx.depth() && !tx.depth());
    }
  });

  test("Live Link retains staged data on bad encoding, gap or corrupt tail", [] {
    const Binding b{"unity-a", "room", "s1"};
    TransferQueue tx(b, {9, 1, 5}), rx(b, {9, 1, 5});
    CHECK(tx.push("map", 1, "123456789"));
    TransferChunk part;
    CHECK(tx.peek(part) && part.codec == "raw" && part.cursor.crc == 3421780262u);
    std::string out;
    auto bad = part;
    bad.codec = "rle";
    bad.bin = std::string(1, char(6)) + "a";
    CHECK(!rx.receive(bad, out) && !rx.depth());
    CHECK(rx.receive(part, out) && out.empty() && rx.bytes() == 9);
    CHECK(tx.advance(part) && tx.peek(part));
    bad = part;
    --bad.cursor.offset;
    CHECK(!rx.receive(bad, out));
    bad = part;
    bad.cursor.key = "other";
    CHECK(!rx.receive(bad, out));
    bad = part;
    bad.bin = "6780";
    CHECK(!rx.receive(bad, out) && out.empty());
    CHECK(rx.receive(part, out) && out == "123456789");
  });

  test("Live Link prioritizes input between chunks and accounts for replacements and cancellation", [] {
    const Binding b{"peer", "room", "s"};
    TransferQueue tx(b, {12, 2, 4}), rx(b, {12, 2, 4});
    TransferChunk part;
    std::string out;
    CHECK(tx.push("bulk", 1, "abcdefgh"));
    CHECK(tx.peek(part) && rx.receive(part, out) && tx.advance(part));
    CHECK(tx.push("lamp", 2, "on", true));
    CHECK(!tx.push("lamp", 1, "old", true));
    CHECK(!tx.push("extra", 1, "x"));
    CHECK(!tx.push("lamp", 3, "oversize", true));
    CHECK(tx.bytes() == 10 && tx.depth() == 2);
    CHECK(tx.push("lamp", 3, "off!", true) && tx.bytes() == 12);
    CHECK(tx.peek(part) && part.cursor.key == "lamp" && part.cursor.revision == 3);
    CHECK(rx.receive(part, out) && out == "off!" && tx.advance(part));
    CHECK(tx.peek(part) && part.cursor.offset == 4);
    CHECK(tx.push("bulk", 2, "new data"));
    CHECK(!tx.advance(part));
    CHECK(tx.peek(part) && part.cursor.offset == 0 && rx.receive(part, out) && out.empty());
    tx.cancel();
    rx.cancel();
    CHECK(!rx.depth() && !rx.bytes() && !tx.depth() && !tx.bytes());
  });

  test("Live Link retries a busy socket and bounds even a coalesced legacy replacement", [] {
    net::Server server;
    net::LineClient client;
    CHECK(server.start(0));
    server.pause_sending_for_test(true);
    CHECK(client.connect(server.port()));
    std::vector<int> ids;
    for (int i = 0; i < 200 && ids.empty(); ++i) {
      ids = server.take_new_clients();
      if (ids.empty()) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    CHECK(ids.size() == 1);
    if (ids.empty()) return;
    const int id = ids.front();
    server.send_to(id, "{}", "xy");
    TransferQueue tx({"peer", "room", "s"});
    CHECK(tx.push("map", 1, "123456789"));
    CHECK(!tx.pump(server, id) && tx.bytes() == 9);
    server.pause_sending_for_test(false);
    std::string line, bin;
    CHECK(client.read(line, bin) && line == R"({"bin":2})" && bin == "xy");
    CHECK(tx.pump(server, id) && !tx.depth());
    CHECK(client.read(line, bin) && net::line_bin_size(line) == 9 && bin == "123456789");
    server.pause_sending_for_test(true);
    server.set_queue_limit(32);
    server.send_to(id, "{}", {}, 7);
    server.send_to(id, "{}", std::string(40, 'x'), 7);
    CHECK(server.stats().dropped == 1 && server.stats().queued_bytes <= 32);
  });
}

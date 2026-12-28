// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/core/net_server.h"
#include "../../src/editor/ll125/ll125_transport.h"
#include "../../src/editor/ll125/ll125_session.h"

#include <chrono>
#include <thread>

namespace {
template<class Predicate> bool wait_for_return(Predicate ready) {
  for (int i = 0; i < 400; ++i) {
    if (ready()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(5));
  }
  return ready();
}

int return_peer(net::Server &server, net::LineClient &client, const std::string &hello) {
  if (!client.connect(server.port()) || !client.send(hello)) return -1;
  int id = -1;
  const bool received = wait_for_return([&] {
    if (id < 0) {
      auto ids = server.take_new_clients();
      if (!ids.empty()) id = ids.front();
    }
    return id >= 0 && server.client_hello(id) == hello;
  });
  return received ? id : -1;
}

const std::string return_hello = R"({"t":"client","ll125":"1|unity-a|ready|ack=1,lights=1,edits=1"})";
const std::string receipt = R"({"t":"ll125_ack","feature":"lights","v":1,"peer":"unity-a","scene":"room","session":"s1",)"
                            R"("revision":"5","owner":"42","status":"applied"})";
}  // namespace

void run_ll125_1074_tests() {
  using namespace bl::ll125;
  test("1081: peer chunk pacing includes framing and does not drain a second job immediately", [] {
    net::Server server;
    net::LineClient client;
    CHECK(server.start(0));
    const std::string hello = R"({"t":"client","ll125":"1|slow|ready|assets=1,transport=1,ack=1"})";
    const int id = return_peer(server, client, hello);
    CHECK(id >= 0);
    if (id < 0) return;
    Sessions sessions;
    CHECK(!sessions.observe(id, hello, "room").empty());
    if (!sessions.binding(id)) return;
    const Binding b = *sessions.binding(id);
    presets::Preset preset;
    preset.bandwidth_kib_s = 1;
    CHECK(sessions.preset(id, b, preset));
    CHECK(sessions.push(id, b, "assets", 1, "one", 1, "first", false));
    CHECK(sessions.push(id, b, "assets", 1, "two", 1, "second", false));
    sessions.pump(server);
    sessions.pump(server);
    CHECK(sessions.status().front().depth == 1);
    CHECK(wait_for_return([&] {
      sessions.pump(server);
      return sessions.status().front().depth == 0;
    }));
  });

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
    size_t wire = 99;
    CHECK(!tx.pump(server, id, &wire) && !wire && tx.bytes() == 9);
    server.pause_sending_for_test(false);
    std::string line, bin;
    CHECK(client.read(line, bin) && line == R"({"bin":2})" && bin == "xy");
    CHECK(tx.pump(server, id, &wire) && !tx.depth());
    CHECK(client.read(line, bin) && net::line_bin_size(line) == 9 && bin == "123456789");
    CHECK(wire == line.size() + 1 + bin.size());
    server.pause_sending_for_test(true);
    server.set_queue_limit(32);
    server.send_to(id, "{}", {}, 7);
    server.send_to(id, "{}", std::string(40, 'x'), 7);
    CHECK(server.stats().dropped == 1 && server.stats().queued_bytes <= 32);
  });

  test("Live Link accepts bound receipt and proposal envelopes only", [] {
    const Binding b{"unity-a", "room", "s1"};
    const std::string proposal = R"({"t":"ll125_proposal","feature":"edits","v":1,"version":1,"peer":"unity-a",)"
                                 R"("scene":"room","session":"s1","kind":"proposal","project":"room","sequence":"1",)"
                                 R"("origin":"unity-a","changes":[{"field":"transform","base":"1","value":"0"}]})";
    CHECK(valid_return_line(receipt, b));
    CHECK(valid_return_line(proposal, b));
    CHECK(!valid_return_line(receipt, {"unity-b", "room", "s1"}));
    CHECK(!valid_return_line(receipt, {"unity-a", "hall", "s1"}));
    CHECK(!valid_return_line(proposal, {"unity-a", "room", "s2"}));
    CHECK(!valid_return_line(return_hello, b));
    CHECK(!valid_return_line(receipt + "{}", b));
    CHECK(!valid_return_line(receipt.substr(0, receipt.size() - 1), b));
    for (const char *field : {R"("bin":0)", R"("version":2)", R"("v":1)", R"("se\u0073sion":"s1")"})
      CHECK(!valid_return_line(receipt.substr(0, receipt.size() - 1) + "," + field + "}", b));
    CHECK(!valid_return_line(std::string(receipt).replace(receipt.find("applied"), 7, "queued"), b));
    CHECK(!valid_return_line(std::string(receipt).replace(receipt.find("\"5\""), 3, "\"18446744073709551616\""), b));
    CHECK(!valid_return_line(std::string(proposal).replace(proposal.find("edits"), 5, "lights"), b));
    const auto padded = receipt + std::string(4096 - receipt.size(), ' ');
    CHECK(valid_return_line(padded, b));
    CHECK(!valid_return_line(padded + " ", b));
  });

  test("Live Link closes only the returning peer on inbound overflow", [] {
    net::Server server;
    net::LineClient legacy;
    CHECK(server.start(0));
    const int old = return_peer(server, legacy, R"({"t":"client"})");
    CHECK(old >= 0);
    CHECK(legacy.send(std::string(5000, 'x')));
    for (int limit : {0, 1, 2}) {
      net::LineClient peer;
      const int id = return_peer(server, peer, return_hello);
      CHECK(id >= 0);
      if (id < 0) return;
      server.reset_lines(id);
      const auto before = server.stats().dropped;
      std::string burst;
      if (limit == 0) burst.assign(4097, 'x');
      if (limit == 1) for (int i = 0; i < 65; ++i) burst += "{}\n";
      if (limit == 2) {
        for (int i = 0; i < 32; ++i) burst += std::string(4096, 'x') + "\n";
        burst += 'x';
      }
      CHECK(peer.send_bytes(burst));
      CHECK(wait_for_return([&] { return server.stats().dropped == before + 1 && server.client_count() == 1; }));
      CHECK(server.take_lines(id).empty());
      CHECK(server.client_count() == 1);
      CHECK(server.take_lines(old).empty());
    }
  });

  test("Live Link fragments, resets, counters and exact inbound budgets", [] {
    net::Server server;
    net::LineClient peer;
    CHECK(server.start(0));
    const int id = return_peer(server, peer, return_hello);
    CHECK(id >= 0);
    if (id < 0) return;
    server.reset_lines(id);
    auto staged = [&](size_t n, size_t count = 0) {
      return wait_for_return([&] {
        const auto stats = server.client_stats(id);
        return stats.inbound_bytes == n && stats.inbound_lines == count;
      });
    };
    CHECK(peer.send_bytes(receipt.substr(0, 20)));
    CHECK(staged(20));
    CHECK(server.take_lines(id).empty());
    CHECK(peer.send(receipt.substr(20) + "\n{}"));
    CHECK(staged(receipt.size() + 2, 2));
    auto lines = server.take_lines(id);
    CHECK(lines.size() == 2 && lines[0] == receipt && lines[1] == "{}");
    CHECK(staged(0));

    CHECK(peer.send_bytes(receipt + "\nstale-prefix"));
    CHECK(staged(receipt.size() + 12, 1));
    server.reset_lines(id);
    CHECK(staged(0));
    CHECK(peer.send("stale-suffix\n" + receipt));
    CHECK(staged(receipt.size(), 1));
    lines = server.take_lines(id);
    CHECK(lines.size() == 1 && lines.front() == receipt);

    std::string batch;
    for (int i = 0; i < 64; ++i) batch += std::string(2048, 'x') + "\n";
    CHECK(peer.send_bytes(batch));
    CHECK(staged(131072, 64));
    CHECK(server.take_lines(id).size() == 64);
    CHECK(peer.send(std::string(4096, 'y')));
    CHECK(staged(4096, 1));
    server.pause_sending_for_test(true);
    server.send_to(id, "{}");
    CHECK(server.client_stats(id).queued_bytes == 3);
    server.pause_sending_for_test(false);
    std::string line, bin;
    CHECK(peer.read(line, bin) && line == "{}");
    CHECK(wait_for_return([&] { return server.client_stats(id).messages == 1; }));
    CHECK(server.client_stats(id).bytes == 3);
    peer.close();
    CHECK(wait_for_return([&] { return server.client_count() == 0; }));
    CHECK(server.take_lines(id).empty());
    CHECK(server.client_stats(id).inbound_bytes == 0);
  });
}

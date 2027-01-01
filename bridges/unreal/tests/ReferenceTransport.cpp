// SPDX-License-Identifier: GPL-2.0-or-later
// Link with BlendityLinkProtocol.cpp. Exercise the native grant and byte slicing
// independently of FBase64, whose output is checked in the editor fixture.
#include "BlendityReferenceWire.h"
#include <cstdlib>
#include <iostream>

using namespace blendity_link;
using namespace blendity_link::project126;

namespace {
int checks = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { std::cerr << __LINE__ << ": " #expr "\n"; std::exit(1); } } while (false)
Json parse(const std::string& line) {
  Json value;
  CHECK(parse_json(line.data(),line.size(),value));
  return value;
}
}

int main() {
  const std::string project(32,'a'), branch(32,'b'), scene(32,'c');
  State state;
  state.pair = project + "/" + branch + "/" + scene;
  ReceiverSession receiver;
  const std::string peer(32,'f');
  const auto hello = offer(receiver,"Unreal 5.8.0",peer,{{"materials",1},{"ack",1},{"assets",1},{"atlas",1},
      {"transport",1},{"edits",1},{"environment",1},{"probes",1},{"lights",1}},state.pair);
  CHECK(!hello.empty() && hello.size() < 512 && parse(hello)["ll125"].str.find("references127=1") != std::string::npos);
  CHECK(parse(hello)["ll125"].str.find("save1549=1") != std::string::npos);
  CHECK(ReceiverSession().offer("Unreal",peer,{}).find("references127") == std::string::npos);
  const auto scope = "\"project\":\"" + project + "\",\"branch\":\"" + branch + "\",\"scene\":\"" + scene +
      "\",\"peer\":\"" + peer + "\",\"session\":\"session1\"";
  receiver.bind(parse("{\"t\":\"ll125\",\"v\":1,\"ready\":true," + scope + "}"));
  ReferenceDocument evidence;
  CHECK(evidence.confirm(R"({"object":"a","component":"root","asset":"mesh_b"})"));
  CHECK(!evidence.confirm(std::string(ReferenceDocument::limit,'x')));
  evidence.finish();
  CHECK(evidence.bytes == R"({"complete":false,"rows":[],"deleted":[{"object":"a","component":"root","asset":"mesh_b"}]})");
  ReferenceTransfer transfer;
  std::string payload = "{\"layers\":[\"" + std::string(34000,'x') + "\xc3\xa9\"]}";
  std::string received;
  int captures = 0;
  auto capture = [&](ReferenceDocument& doc) {
    ++captures;
    CHECK(!doc.add(payload.data(),ReferenceDocument::limit + 1));
    return doc.add(payload.data(),payload.size());
  };
  auto inspect = [&](const char* data, size_t n) {
    CHECK(n && n <= 2048);
    received.append(data,n);
    return std::string((n+2)/3*4,'A');
  };
  auto poll = [&](std::string ticket, std::string offset, std::string fields) {
    auto j = parse("{\"t\":\"referencePoll127\",\"request\":\"" + ticket + "\",\"offset\":" + offset + "," + fields + "}");
    return transfer.reply(state,receiver.current(),j,capture,inspect);
  };
  CHECK(poll("1","0",scope).empty());
  CHECK(state.bind(parse("{\"t\":\"sync126\",\"mode\":\"protect\"," + scope + "}"),receiver.current()));
  CHECK(poll("1","0",scope + ",\"offset\":0").empty());
  CHECK(poll("1","0",std::string(scope).replace(scope.find(branch),32,project)).empty());
  CHECK(poll("1","0",std::string(scope).replace(scope.find("session1"),8,"session2")).empty());
  CHECK(poll("01","0",scope).empty() && poll("1","0.0",scope).empty() && poll("1","-1",scope).empty());
  CHECK(poll("1","32768",scope).empty() && captures == 0);
  auto first = poll("1","0",scope);
  CHECK(captures == 1 && received.size() == 32768 && std::count(first.begin(),first.end(),'\n') == 16);
  const auto original = payload;
  payload = "{}";
  CHECK(poll("1","0",scope).empty() && poll("1","2048",scope).empty());
  auto last = poll("1","32768",scope);
  CHECK(captures == 1 && received == "{\"complete\":false,\"rows\":[" + original + "],\"deleted\":[]}");
  std::istringstream lines(first + last);
  size_t offset = 0;
  for (std::string line; std::getline(lines,line); offset += 2048) {
    const auto chunk = parse(line);
    CHECK(line.size() < 4096 && chunk["t"].str == "referenceChunk127" && chunk["offset"].num == offset &&
          chunk["total"].num == received.size() && chunk["peer"].str == peer &&
          chunk["session"].str == "session1" && chunk["request"].str == "1");
  }
  CHECK(transfer.document.empty() && poll("1","32768",scope).empty());
  CHECK(!poll("2","0",scope).empty() && captures == 2 && poll("1","0",scope).empty());
  transfer = {};
  CHECK(poll("2","32768",scope).empty());
  std::cout << checks << " checks, 0 failures\n";
}

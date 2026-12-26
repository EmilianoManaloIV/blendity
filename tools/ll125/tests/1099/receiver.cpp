// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone C++17 fixture. Link with Private/BlendityLinkProtocol.cpp.
#include "BlendityLinkProtocol.h"

#include <cstdlib>
#include <iostream>

namespace {
using namespace blendity_link;

void check(bool ok, const char *description) {
  if (!ok) {
    std::cerr << description << '\n';
    std::exit(1);
  }
}

Json decode(const std::string &line) {
  Stream wire;
  Message message;
  for (unsigned char byte : line) wire.feed(&byte, 1);
  check(!wire.next(message), "do not consume an unfinished line");
  const uint8_t lf = 10;
  wire.feed(&lf, 1);
  check(wire.next(message) && !message.type.empty() && !wire.pending(), "decode a fragmented frame");
  return message.json;
}

std::string replace(std::string line, const std::string &before, const std::string &after) {
  return line.replace(line.find(before), before.size(), after);
}
}  // namespace

int main() {
  using namespace blendity_link;
  ReceiverSession receiver;
  const ReceiverSession::Features lights{{"lights", 1}};
  auto line = receiver.offer("Unreal 5.8", "unreal-a", lights);
  check(!line.empty() && line.back() == '\n' && line.size() < 512, "bounded discovery");
  auto hello_json = decode(line.substr(0, line.size() - 1));
  check(hello_json["bridge"].str == "1.2.5" && hello_json["vg"].num == 1 &&
        hello_json["ac"]["parts"].num == 65535, "legacy VG1 and AC2 discovery");
  check(hello_json["ll125"].str == "1|unreal-a|ready|lights=1", "only offer installed features");

  const std::string ready = R"({"t":"ll125","v":1,"peer":"unreal-a","scene":"room","session":"s1","ready":true})";
  const std::string data = R"({"t":"light_update","feature":"lights","version":1,"peer":"unreal-a","scene":"room","session":"s1"})";
  const auto update = decode(data);
  check(!receiver.accepts(update), "wait for a valid announcement");
  receiver.bind(decode(ready));
  check(receiver.accepts(update), "negotiated light update");
  for (auto invalid : {replace(data, "s1", "s2"), replace(data, "room", "room2"),
                       replace(data, "unreal-a", "unreal-b"), replace(data, "lights", "atlas"),
                       replace(data, "version\":1", "version\":2"), replace(data, "version\":1", "version\":1.0"),
                       replace(data, "}", R"(,"session":"s2"})")})
    check(!receiver.accepts(decode(invalid)), "deny mismatches and ambiguous binding");

  receiver.bind(decode(replace(ready, "true", "false")));
  check(!receiver.accepts(update), "busy invalidates previous grant");
  receiver.bind(decode(replace(ready, "s1", "s2")));
  check(!receiver.accepts(update) && receiver.accepts(decode(replace(data, "s1", "s2"))), "session rollover");
  check(!receiver.accepts(decode(replace(replace(data, "s1", "s2"), "}", R"(,"v":2})"))), "conflicting versions");
  receiver.bind(decode(ready));
  check(!receiver.accepts(update), "retired session cannot be restored on the same socket");
  check(!receiver.offer("Unreal", "unreal-b", lights).empty(), "new connection");
  receiver.bind(decode(ready));
  check(!receiver.accepts(update), "old announcement cannot restore previous connection");
  receiver.bind(decode(replace(ready, "unreal-a", "unreal-b")));
  check(receiver.accepts(decode(replace(data, "unreal-a", "unreal-b"))), "reconnected");
  check(receiver.offer("Unreal", "ue", {{"lights", 1}, {"lights", 2}}).empty(), "deny duplicate features");
  check(receiver.offer("Unreal", "ue", {{"lights", 65536}}).empty(), "deny version overflow");
  check(receiver.offer(std::string(512, 'x'), "ue", lights).empty(), "deny oversized hello");
  std::cout << "1099 receiver protocol passed\n";
}

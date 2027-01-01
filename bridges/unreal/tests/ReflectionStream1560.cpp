// SPDX-License-Identifier: GPL-2.0-or-later
// C++17 standalone protocol test. Link with Private/BlendityLinkProtocol.cpp.
#include "BlendityLinkProtocol.h"
#include <iostream>

namespace {
using namespace blendity_link;
int checks = 0, failures = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failures; std::cerr << __LINE__ << ": " #expr "\n"; } } while (false)

std::string capture() {
  std::string line = R"({"t":"ll125_lights","v":1,"feature":"lights","owner":"8","revision":"7",)"
                     R"("body":{"type":"probe","kind":1,"owner":"8","resolution":128,"revision":"7",)"
                     R"("capture":{"source":"blendity","revision":"7","format":"cube_rgb","count":98304,)"
                     R"("size":128,"data":[)";
  for (int i = 0; i < 6 * 128 * 128; ++i) line += "0.5,0.6,0.7,";
  line.pop_back();
  return line + "]}}}";
}

void feed(Stream &stream, const std::string &text) {
  stream.feed(reinterpret_cast<const uint8_t *>(text.data()), text.size());
}

void check_stream(const std::string &line) {
  Stream stream;
  Message msg;
  feed(stream, line.substr(0, 1 << 20));
  CHECK(!stream.next(msg) && !stream.framing_error());
  feed(stream, line.substr(1 << 20) + "\n{\"t\":\"sync_end\"}\n");
  CHECK(stream.next(msg) && msg.type == "ll125_lights" &&
        msg.json["body"]["capture"]["data"].size() == 6 * 128 * 128 * 3);
  CHECK(stream.next(msg) && msg.type == "sync_end");
  CHECK(!stream.pending() && !stream.framing_error());
}

bool rejected(const std::string &line) {
  Stream stream;
  Message msg;
  feed(stream, line + "\n");
  return !stream.next(msg) && stream.framing_error();
}
}  // namespace

int main() {
  auto line = capture();
  CHECK(line.size() > (1 << 20) && line.size() < (4 << 20));
  check_stream(line);
  auto change = [&](const std::string &from, const std::string &to) {
    return rejected(std::string(line).replace(line.find(from), from.size(), to));
  };
  CHECK(change("98304", "98303"));
  CHECK(change("0.5", "true"));
  CHECK(change("0.5", "1e500"));
  CHECK(change("cube_rgb", "sh9_rgb"));
  CHECK(change("\"size\":128", "\"size\":64"));
  CHECK(change("\"kind\":1", "\"kind\":1,\"retire\":true"));
  CHECK(change("\"revision\":\"7\"", "\"revision\":\"6\""));
  CHECK(change("\"body\":", "\"bin\":0,\"body\":"));
  CHECK(change("ll125_lights", "ll125_assets"));
  line.resize(4 << 20, ' ');
  check_stream(line);
  CHECK(rejected(line + " "));
  std::cout << checks << " checks, " << failures << " failures\n";
  return failures ? 1 : 0;
}

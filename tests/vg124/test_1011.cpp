// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/vg124/wire.h"

namespace {
using namespace bl::vg124;

WireEvent hall() {
  WireEvent e;
  e.group = UINT64_MAX;
  e.seq = 1;
  e.settings.label = "Hall\n\"A\"";
  e.settings.profile_keys = {"42", "missing"};
  e.effects.push_back({42, "Bell", "custom", 1, "ring",
                       {{"priority", true}, {"n", int32_t(-3)}, {"gain", 0.123456789012345},
                        {"tag", std::string("front")}}});
  Member m;
  m.id = 1;
  m.owner = 9;
  m.shape = Shape::TriggerPart;
  m.source_revision = 23;
  m.part = 7;
  e.members.push_back(m);
  m.id++;
  m.owner++;
  m.shape = Shape::AllTriggers;
  m.enabled = false;
  m.part = 0;
  e.members.push_back(m);
  m.id++;
  m.shape = Shape::Box;
  m.local.m[12] = -3;
  e.members.push_back(m);
  return e;
}
} // namespace

void run_vg124_1011_tests() {
  using namespace bl::vg124;
  test("Volume Groups require an explicit bounded client offer", [] {
    std::string hello = R"({"t":"client","vg":1,"ac":{"versions":[2]}})";
    hello.resize(511, ' ');
    CHECK(wire_offered(hello));
    CHECK(!wire_offered(hello + " "));
    CHECK(!wire_offered(R"({"t":"client"})"));
    CHECK(!wire_offered(R"({"t":"client","vg":1,"vg":1})"));
    CHECK(!wire_offered(R"({"t":"client","vg":1)"));
  });
  test("Volume Groups keep trigger subsets, box space and typed effects across owners", [] {
    auto e = hall();
    WireReceiver r(e.group);
    WireEvent out;
    const auto lines = wire_encode(e);
    CHECK(lines.size() == 1);
    if (lines.empty()) return;
    const auto &line = lines.front();
    CHECK(line.find('\n') == std::string::npos);
    CHECK(r.accept(line, out) == WireStatus::Complete && r.active());
    for (const std::string token : {"\"version\":1", "\"value\":-3"}) {
      std::string malformed = line;
      malformed.insert(malformed.find(token) + token.size(), ".00000000000000001");
      WireReceiver fresh(e.group);
      CHECK(fresh.accept(malformed, out) == WireStatus::Rejected);
    }
    CHECK(out.settings.members == std::vector<Id>({1, 2, 3}));
    CHECK(out.settings.label == e.settings.label && out.settings.profile_keys == e.settings.profile_keys);
    CHECK(out.effects.size() == 1 && out.effects.front().fields == e.effects.front().fields);
    CHECK(wire_encode(out) == lines);
    CHECK(r.accept(line, out) == WireStatus::Rejected);
    e.seq++;
    e.op = WireOp::Unavailable;
    CHECK(r.accept(wire_encode(e).at(0), out) == WireStatus::Complete && !r.active());
    CHECK(r.accept(line, out) == WireStatus::Rejected && out.op == WireOp::Unavailable);
    e.op = WireOp::Set;
    e.members[0].source_revision = 0;
    CHECK(wire_encode(e).empty());
    e = hall();
    e.members[1].id = 1;
    CHECK(wire_encode(e).empty());
    e = hall();
    e.settings.weight = kNaN;
    CHECK(wire_encode(e).empty());
    e = hall();
    e.effects[0].id = 99;
    CHECK(wire_encode(e).empty());
  });
  test("Volume Groups retire inactive sets and reject conflicting owner revisions", [] {
    auto e = hall();
    WireReceiver r(e.group);
    WireEvent out;
    for (auto &m : e.members) m.enabled = false;
    CHECK(r.accept(wire_encode(e).at(0), out) == WireStatus::Complete && !r.active());
    e.seq++;
    e.members.clear();
    CHECK(r.accept(wire_encode(e).at(0), out) == WireStatus::Complete && !r.active());
    e.seq++;
    e.op = WireOp::Remove;
    CHECK(r.accept(wire_encode(e).at(0), out) == WireStatus::Complete && out.op == WireOp::Remove);
    e = hall();
    e.members[1].owner = e.members[0].owner;
    e.members[1].source_revision++;
    CHECK(wire_encode(e).empty());
  });
  test("Volume Groups never publish interrupted or repeated chunks", [] {
    auto e = hall();
    for (Id i = 4; i <= 13000; ++i) {
      auto m = e.members.front();
      m.id = m.part = i + 100;
      e.members.push_back(m);
    }
    const auto lines = wire_encode(e);
    CHECK(lines.size() >= 2);
    if (lines.size() < 2) return;
    WireEvent out;
    WireReceiver r(e.group), broken(e.group), reordered(e.group), repeated(e.group);
    CHECK(reordered.accept(lines.back(), out) == WireStatus::Rejected);
    CHECK(reordered.accept(lines.front(), out) == WireStatus::Rejected);
    CHECK(repeated.accept(lines.front(), out) == WireStatus::Pending);
    CHECK(repeated.accept(lines.front(), out) == WireStatus::Rejected);
    CHECK(broken.accept(lines.front(), out) == WireStatus::Pending);
    CHECK(broken.accept(lines[1].substr(0, lines[1].size() - 1), out) == WireStatus::Rejected);
    CHECK(broken.accept(lines[1], out) == WireStatus::Rejected);
    CHECK(!out.group && !broken.active());
    for (size_t i = 0; i < lines.size(); ++i) {
      CHECK(lines[i].size() <= 1048576);
      CHECK(r.accept(lines[i], out) == (i + 1 == lines.size() ? WireStatus::Complete : WireStatus::Pending));
    }
    CHECK(out.members.size() == e.members.size());
  });
}

// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include <chrono>
#if __has_include("../../src/scene/vg124/wire.h")
#include "../../src/scene/vg124/wire.h"
#else
#include "scene/vg124/wire.h"
#endif
#include "../../bridges/unreal/BlendityLiveLink/Source/BlendityLiveLink/Private/BlendityVolumeWire.h"

namespace {
namespace ue = blendity_link;
ue::Message vg_frame(std::string line) {
  ue::Stream stream;
  line += '\n';
  stream.feed(reinterpret_cast<const uint8_t *>(line.data()), line.size());
  ue::Message message;
  CHECK(stream.next(message));
  return message;
}
} // namespace

void run_vg124_1044_tests() {
  namespace vg = bl::vg124;
  test("Unreal vg1: negotiated producer chunks, interruption, identity, typed fields and retirement", [] {
    const auto offer = ue::hello("Unreal");
    CHECK(vg::wire_offered(offer.substr(0, offer.size() - 1)));
    vg::WireEvent e;
    e.group = UINT64_MAX;
    e.seq = 1;
    e.settings.priority = -7;
    e.settings.blend_distance = 1000001.f;
    e.settings.profile_keys = {"42"};
    e.effects.push_back({42, "Hall", "custom", 1, "hall", {{"note", std::string("a\n\"b")}}});
    vg::Member m;
    m.owner = 4;
    m.id = 1;
    m.enabled = false;
    e.members.push_back(m);
    ue::vg1::Receiver r;
    const auto first = vg::wire_encode(e);
    CHECK(first.size() == 1);
    if (first.empty()) return;
    r.apply(vg_frame(first.front()));
    const auto id = std::to_string(e.group);
    CHECK(r.groups.count(id) == 1);
    if (!r.groups.count(id)) return;
    const auto &j = r.groups.at(id);
    CHECK(j["distance"].num == 1000001);
    CHECK(!j["members"][0]["enabled"].b);
    CHECK(ue::vg1::encode(j["effects"][0]["fields"]) == R"({"note":{"type":"string","value":"a\u000a\"b"}})");
    e.settings.label = "Renamed";
    e.seq++;
    for (m.id = 2; m.id <= 9000; ++m.id) e.members.push_back(m);
    const auto chunks = vg::wire_encode(e);
    CHECK(chunks.size() > 1);
    if (chunks.size() < 2) return;
    r.apply(vg_frame(chunks.front()));
    CHECK(r.has_pending() && r.groups.empty());
    r.apply(vg_frame(first.front()));
    for (size_t i = 1; i < chunks.size(); ++i) r.apply(vg_frame(chunks[i]));
    CHECK(!r.has_pending() && r.groups.size() == 1);
    CHECK(r.groups[id]["members"].size() == 9000 && r.groups[id]["name"].str == "Renamed");
    e.op = vg::WireOp::Remove;
    e.seq++;
    for (const auto &line : vg::wire_encode(e)) r.apply(vg_frame(line));
    r.apply(vg_frame(first.front()));
    CHECK(r.groups.empty() && r.retired.count(id));
    r.reset();
    r.apply(vg_frame(chunks.front()));
    r.apply(vg_frame(chunks.front()));
    r.apply(vg_frame(chunks.back()));
    CHECK(r.groups.empty() && !r.has_pending() && r.retired.empty());
    auto bad = first.front();
    auto at = bad.find("\"half\":[");
    CHECK(at != std::string::npos);
    if (at == std::string::npos) return;
    bad.insert(at + 8, "-");
    r.reset();
    r.apply(vg_frame(bad));
    CHECK(r.groups.empty());
    CHECK(vg_frame(first.front() + "x").type.empty());
    CHECK(vg_frame(first.front() + std::string(1u << 20, ' ')).type.empty());
    e.op = vg::WireOp::Set;
    e.members.resize(2);
    const auto pair = vg::wire_encode(e);
    CHECK(pair.size() == 1);
    if (pair.empty()) return;
    auto duplicate = pair.front();
    auto second = duplicate.find("\"id\":\"2\"");
    CHECK(second != std::string::npos);
    if (second == std::string::npos) return;
    duplicate[second + 6] = '1';
    r.apply(vg_frame(duplicate));
    CHECK(r.groups.empty());
    r.apply(vg_frame(pair.front()));
    CHECK(r.groups.empty());  // A rejected generation cannot be replayed.
    r.reset();
    r.apply(vg_frame(pair.front()));
    CHECK(r.groups.size() == 1);
    e.op = vg::WireOp::Unavailable;
    ++e.seq;
    for (const auto &line : vg::wire_encode(e)) r.apply(vg_frame(line));
    CHECK(r.groups.empty() && r.retired.count(id));
  });

  test("Unreal vg1: incompatible chunks leave other groups and legacy frames intact", [] {
    vg::WireEvent e;
    e.group = 19;
    e.seq = 1;
    e.settings.label = "Inactive";
    e.settings.enabled = false;
    const auto empty = vg::wire_encode(e);
    CHECK(empty.size() == 1);
    if (empty.empty()) return;

    ue::vg1::Receiver receiver;
    ue::Stream stream;
    const auto apply = [&](const std::string &line, const std::string &type) {
      const auto frame = line + '\n';
      stream.feed(reinterpret_cast<const uint8_t *>(frame.data()), frame.size());
      ue::Message message;
      CHECK(stream.next(message) && message.type == type);
      receiver.apply(message);
    };
    CHECK(!vg::wire_offered(R"({"t":"client","name":"Unreal","ac":2})"));
    apply(R"({"t":"object","id":4,"name":"Legacy mesh","kind":"mesh"})", "object");
    // An attachment has no valid boundary in vg1. Discard the ambiguous stream
    // before accepting any later frame, then resume on a new connection.
    const std::string corrupt = R"({"t":"vg1","op":"set","bin":4})" "\nabc\n" + empty.front() + "\n";
    stream.feed(reinterpret_cast<const uint8_t *>(corrupt.data()), corrupt.size());
    ue::Message rejected;
    CHECK(!stream.next(rejected) && stream.framing_error() && !stream.pending());
    CHECK(!stream.next(rejected));
    stream = ue::Stream{};
    apply(empty.front(), "vg1");
    CHECK(receiver.groups.size() == 1);
    if (!receiver.groups.count("19")) return;
    CHECK(!receiver.groups.at("19")["enabled"].b && receiver.groups.at("19")["members"].size() == 0);

    e.group = 20;
    e.settings.label = "Original";
    e.settings.enabled = true;
    vg::Member member;
    member.id = 1;
    member.owner = 4;
    e.members = {member};
    const auto single = vg::wire_encode(e);
    CHECK(single.size() == 1);
    if (single.empty()) return;
    auto first = single.front();
    const auto count = first.find("\"count\":1");
    CHECK(count != std::string::npos);
    if (count == std::string::npos) return;
    first[count + 8] = '2';

    member.id = 2;
    e.members = {member};
    e.settings.label = "Changed";
    const auto changed = vg::wire_encode(e);
    CHECK(changed.size() == 1);
    if (changed.empty()) return;
    auto inconsistent = changed.front();
    const auto index = inconsistent.find("\"index\":0");
    const auto next_count = inconsistent.find("\"count\":1");
    CHECK(index != std::string::npos && next_count != std::string::npos);
    if (index == std::string::npos || next_count == std::string::npos) return;
    inconsistent[index + 8] = '1';
    inconsistent[next_count + 8] = '2';

    apply(first, "vg1");
    CHECK(receiver.has_pending() && !receiver.groups.count("20"));
    apply(R"({"t":"object","id":4,"name":"Legacy rename","kind":"mesh"})", "object");
    CHECK(receiver.has_pending() && receiver.groups.count("19") == 1);
    apply(inconsistent, "vg1");
    CHECK(!receiver.has_pending() && !receiver.groups.count("20") && receiver.groups.count("19") == 1);
    apply(single.front(), "vg1");
    CHECK(receiver.groups.size() == 1);

    ++e.seq;
    const auto latest = vg::wire_encode(e);
    CHECK(latest.size() == 1);
    if (latest.empty()) return;
    apply(latest.front(), "vg1");
    CHECK(receiver.groups.size() == 2);
    receiver.reset();
    CHECK(receiver.groups.empty() && !receiver.has_pending());

    apply(empty.front(), "vg1");
    apply(first, "vg1");
    CHECK(receiver.has_pending());
    receiver.expire(std::chrono::steady_clock::now() + std::chrono::seconds(31));
    CHECK(!receiver.has_pending() && receiver.groups.count("19") == 1);
    apply(first, "vg1");
    CHECK(!receiver.has_pending() && !receiver.groups.count("20"));
    apply(latest.front(), "vg1");
    CHECK(receiver.groups.size() == 2);
    e.group = 21;
    e.members.front().enabled = false;
    for (const auto &line : vg::wire_encode(e)) apply(line, "vg1");
    const auto conflicts = receiver.conflicts();
    CHECK(conflicts.size() == 2 && conflicts.count("20") && conflicts.count("21"));
    ++e.seq;
    e.members.front().enabled = true;
    for (const auto &line : vg::wire_encode(e)) apply(line, "vg1");
    CHECK(receiver.conflicts().empty());
  });

  test("Unreal vg1: exact AC2 trigger subset, disabled solids and source mismatch", [] {
    std::string set = R"({"t":"colliderSet","v":2,"id":4,"seq":"1","op":"set","motion":"static","source":"9","parts":[)";
    for (int i = 1; i <= 156; ++i) {
      if (i > 1) set += ',';
      set += "{\"part\":\"" + std::to_string(i) + R"(","trigger":true,"material":"","layer":0,"mask":7,"shape":"box","center":[0,0,0],"rotation":[0,0,0,1],"size":[1,2,3]})";
    }
    auto collider = vg_frame(set + "]}");
    const auto one = vg_frame(R"({"id":"1","owner":"4","part":"41","shape":"part","source":"9","enabled":true})");
    const auto all = vg_frame(R"({"id":"2","owner":"4","part":"0","shape":"all","source":"9","enabled":true})");
    std::vector<const ue::Json *> parts;
    CHECK(ue::vg1::parts(one.json, collider.json, parts) && parts.size() == 1 && (*parts[0])["part"].str == "41");
    CHECK(ue::vg1::parts(all.json, collider.json, parts) && parts.size() == 156);
    auto wrong_owner = set;
    wrong_owner.replace(wrong_owner.find("\"id\":4"), 6, "\"id\":5");
    CHECK(!ue::vg1::parts(one.json, vg_frame(wrong_owner + "]}").json, parts));
    auto stale = set;
    stale.replace(stale.find("\"9\""), 3, "\"8\"");
    CHECK(!ue::vg1::parts(all.json, vg_frame(stale + "]}").json, parts) && parts.empty());
    for (size_t at = 0; (at = set.find("true", at)) != std::string::npos;) set.replace(at, 4, "false");
    CHECK(!ue::vg1::parts(one.json, vg_frame(set + "]}").json, parts));
  });
}

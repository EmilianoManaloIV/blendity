// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include <algorithm>
#include "../../src/editor/ac123/sender.h"

namespace {
using namespace bl::ac123;

constexpr char kNative[] = R"({"t":"client","app":"Test","ac":{"versions":[2],"mode":"native","features":[],"parts":64,"vertices":0,"triangles":0}})";
constexpr char kClear[] = R"({"t":"collider","id":41,"shape":"none"})";
constexpr char kSingle[] = R"({"t":"collider","id":41,"shape":"sphere","center":[0,0,0],"size":[1,1,1],"radius":0.5,"height":1})";
constexpr char kLegacyJambs[] = R"({"t":"collider","id":41,"shape":"none","parts":[{"part":"1","shape":"box","center":[-1,1,0],"size":[0.5,2,0.25],"rotation":[0,0,0,1],"radius":0,"height":0},{"part":"2","shape":"box","center":[1,1,0],"size":[0.5,2,0.25],"rotation":[0,0,0,1],"radius":0,"height":0}]})";

SenderSnapshot opening(uint64_t owner = 41) {
  SenderSnapshot snapshot;
  snapshot.event.owner = owner;
  snapshot.event.source = 701;
  for (int i = 0; i < 2; ++i) {
    Part part;
    part.id = i + 1;
    part.center = {i ? -1.f : 1.f, 1, 0};
    part.size = {0.5f, 2, 0.25f};
    snapshot.event.parts.push_back(part);
  }
  snapshot.legacy = kClear;
  return snapshot;
}

SenderSnapshot retirement(WireOp op = WireOp::Remove) {
  SenderSnapshot snapshot;
  snapshot.event.owner = 41;
  snapshot.event.op = op;
  if (op == WireOp::Unavailable) snapshot.event.reason = "stale";
  snapshot.legacy = kClear;
  return snapshot;
}

WireEvent checked_event(const SenderUpdate &update) {
  CHECK(update.lines.size() == 1);
  WireEvent event;
  std::string error;
  if (update.lines.size() == 1) CHECK(wire_decode(update.lines.front(), event, error));
  return event;
}
}  // namespace

void run_ac123_sender_tests() {
  test("1007: large sets respect each peer and replace or retire as a unit", [] {
    ColliderSender modern, older;
    CHECK(modern.offer(R"({"t":"client","ac":{"versions":[2],"mode":"native","features":[],"parts":65535,"vertices":0,"triangles":0}})"));
    CHECK(older.offer(kNative));
    auto scene = opening();
    for (int i = 3; i <= 156; ++i) {
      Part part = scene.event.parts.front();
      part.id = i;
      part.center.x = float(i);
      scene.event.parts.push_back(part);
    }
    CHECK(checked_event(modern.update(scene)).parts.size() == 156);
    CHECK(checked_event(older.update(scene)).op == WireOp::Unavailable);
    CHECK(modern.update(scene).lines.empty());
    scene.event.parts.resize(70);
    const auto reduced = checked_event(modern.update(scene));
    CHECK(reduced.seq == 2 && reduced.parts.size() == 70);
    CHECK(checked_event(modern.update(retirement(WireOp::Remove))).op == WireOp::Remove);
    CHECK(checked_event(modern.update(scene)).parts.size() == 70);
    scene.event.parts.resize(64);
    CHECK(checked_event(older.update(scene)).parts.size() == 64);
  });
  test("0978: trigger primitives survive on compatible peers and never downgrade to solids", [] {
    ColliderSender supported, unsupported, legacy;
    CHECK(supported.offer(R"({"t":"client","app":"Test","ac":{"versions":[2],"mode":"native","features":["trigger"],"parts":64,"vertices":0,"triangles":0}})"));
    CHECK(unsupported.offer(kNative));
    auto sensor = opening();
    sensor.event.parts.resize(1);
    sensor.event.parts[0].trigger = true;
    auto event = checked_event(supported.update(sensor));
    CHECK(event.op == WireOp::Set && event.parts.size() == 1 && event.parts[0].trigger &&
          event.parts[0].shape == Shape::Box && event.parts[0].size.x == 0.5f);
    CHECK(checked_event(unsupported.update(sensor)).op == WireOp::Unavailable);
    CHECK(legacy.update(sensor).lines == std::vector<std::string>{kClear});
    CHECK(checked_event(supported.update(retirement())).op == WireOp::Remove);
    CHECK(supported.update(retirement()).lines.empty());
  });
  test("0961: late compatible offers refresh generated owners without altering legacy peers", [] {
    ColliderSender legacy, upgrading;
    auto door = opening();
    door.legacy = kLegacyJambs;
    door.legacy_parts = true;
    CHECK(legacy.update(door).lines == std::vector<std::string>{kLegacyJambs});
    CHECK(upgrading.update(door).lines == std::vector<std::string>{kLegacyJambs});
    upgrading.offer(R"({"t":"client","app":"Unity","ac":{"versions":[2]}})");
    CHECK(upgrading.update(door).lines.empty());
    upgrading.offer(kNative);
    const auto first = upgrading.update(door);
    const auto decoded = checked_event(first);
    CHECK(decoded.op == WireOp::Set && decoded.owner == 41 && decoded.seq == 1 && decoded.source == 701);
    CHECK(decoded.parts.size() == 2 && decoded.parts[0].center.x == 1 && decoded.parts[1].center.x == -1);
    CHECK(first.status.find("unconfirmed") != std::string::npos);
    CHECK(legacy.update(door).lines.empty());
    CHECK(upgrading.update(door).lines.empty());

    ColliderSender reconnect;
    reconnect.offer(kNative);
    const auto resync = reconnect.update(door);
    CHECK(resync.lines == first.lines);
    if (resync.lines.size() == 1) CHECK(reconnect.compare_applied(resync.lines.front()) == SenderEvidence::Match);
  });

  test("0961: only changed owners send complete replacements and retained sequences after reuse", [] {
    ColliderSender sender;
    sender.offer(kNative);
    auto door = opening();
    const auto other = opening(42);
    CHECK(checked_event(sender.update(door)).seq == 1);
    CHECK(checked_event(sender.update(other)).seq == 1);
    std::reverse(door.event.parts.begin(), door.event.parts.end());
    CHECK(sender.update(door).lines.empty());
    door.event.parts.front().center.x = -1.5f;
    const auto changed = checked_event(sender.update(door));
    CHECK(changed.owner == 41 && changed.op == WireOp::Set && changed.seq == 2);
    CHECK(changed.parts.size() == 2 && changed.parts[0].center.x == 1 && changed.parts[1].center.x == -1.5f);
    CHECK(sender.update(other).lines.empty());
    const auto removed = checked_event(sender.update(retirement()));
    CHECK(removed.op == WireOp::Remove && removed.owner == 41 && removed.seq == 3 && removed.parts.empty());
    CHECK(sender.update(retirement()).lines.empty());
    CHECK(checked_event(sender.update(opening())).seq == 4);
    CHECK(checked_event(sender.update(opening(), true)).seq == 5);
  });

  test("0961: unsupported and stale compounds retire without fallback geometry", [] {
    ColliderSender legacy, native;
    native.offer(kNative);
    auto door = opening();
    const auto bare = legacy.update(door);
    CHECK(bare.lines == std::vector<std::string>{kClear});
    CHECK(bare.status.find("unconfirmed") != std::string::npos);
    const auto diagnosis = legacy.update(retirement(WireOp::Unavailable));
    CHECK(diagnosis.lines.empty() && diagnosis.status.find("stale") != std::string::npos);
    CHECK(legacy.update(retirement(WireOp::Unavailable)).status.empty());
    CHECK(checked_event(native.update(door)).op == WireOp::Set);
    for (auto &part : door.event.parts) part.trigger = true;
    const auto unsupported = native.update(door);
    const auto refusal = checked_event(unsupported);
    CHECK(refusal.op == WireOp::Unavailable && refusal.seq == 2 && refusal.reason == "unsupported" && refusal.parts.empty());
    CHECK(unsupported.status.find("unconfirmed") != std::string::npos);
    CHECK(native.update(door).lines.empty());
    const auto stale = checked_event(native.update(retirement(WireOp::Unavailable)));
    CHECK(stale.op == WireOp::Unavailable && stale.seq == 3 && stale.reason == "stale" && stale.parts.empty());
    CHECK(native.update(retirement(WireOp::Unavailable)).lines.empty());
    CHECK(checked_event(native.update(opening())).seq == 4);
  });

  test("0961: receiver evidence distinguishes match, duplicate, conflict and stale records", [] {
    ColliderSender sender;
    sender.offer(kNative);
    CHECK(sender.compare_applied(kClear) == SenderEvidence::Unknown);
    const auto initial = sender.update(opening());
    CHECK(initial.lines.size() == 1 && initial.status.find("unconfirmed") != std::string::npos);
    if (initial.lines.size() != 1) return;
    const auto &applied = initial.lines.front();
    CHECK(sender.compare_applied(applied) == SenderEvidence::Match);
    CHECK(sender.compare_applied(applied) == SenderEvidence::Duplicate);
    CHECK(sender.compare_applied(R"({"t":"colliderSet","v":2,"id":42,"seq":"1","op":"remove"})") == SenderEvidence::Unknown);
    CHECK(sender.compare_applied(R"({"t":"colliderSet","v":2,"id":41,"seq":"1","op":"remove"})") == SenderEvidence::Conflict);
    CHECK(sender.compare_applied(R"({"t":"colliderSet","v":2,"id":41,"seq":"3","op":"remove"})") == SenderEvidence::Conflict);
    const auto removed = sender.update(retirement());
    CHECK(removed.lines.size() == 1 && removed.status.find("unconfirmed") != std::string::npos);
    if (removed.lines.size() != 1) return;
    CHECK(sender.compare_applied(applied) == SenderEvidence::Stale);
    CHECK(sender.compare_applied(removed.lines.front()) == SenderEvidence::Match);
    CHECK(sender.compare_applied(removed.lines.front()) == SenderEvidence::Duplicate);
  });

  test("0961: switching colliders clears the previous representation before installing the next", [] {
    ColliderSender sender;
    sender.offer(kNative);
    auto single = retirement();
    single.single = true;
    single.legacy = kSingle;
    CHECK(sender.update(single).lines == std::vector<std::string>{kSingle});
    single.conflict = true;
    const auto conflict = sender.update(single);
    CHECK(conflict.lines.empty() && conflict.status.find("single overrides") != std::string::npos);
    CHECK(sender.update(single).status.empty());
    const auto combined = sender.update(opening());
    CHECK(combined.lines.size() == 2);
    if (combined.lines.size() == 2) {
      CHECK(combined.lines.front() == kClear);
      const auto event = checked_event({{combined.lines.back()}, combined.status});
      CHECK(event.op == WireOp::Set && event.seq == 1);
    }

    single.conflict = true;
    const auto replaced = sender.update(single);
    CHECK(replaced.lines.size() == 2 && replaced.status.find("unconfirmed") != std::string::npos);
    if (replaced.lines.size() == 2) {
      CHECK(replaced.lines.back() == kSingle);
      const auto event = checked_event({{replaced.lines.front()}, replaced.status});
      CHECK(event.op == WireOp::Remove && event.seq == 2);
      CHECK(sender.compare_applied(replaced.lines.front()) == SenderEvidence::Match);
      CHECK(sender.compare_applied(replaced.lines.front()) == SenderEvidence::Duplicate);
    }
    CHECK(sender.update(single).lines.empty());
  });
}

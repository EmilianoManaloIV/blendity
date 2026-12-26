// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/syncsender/a126_syncsender.h"

namespace {
namespace identity = bl::artist126::identity;
namespace sender = bl::artist126::syncsender;

const identity::Scope scope{"project-a", "main", "scene-a"};
const ll125::Binding binding{"receiver-a", "scene-a", "session-a"};

std::string hello(const ll125::Binding &peer, const std::string &code, const std::string &features,
                  const std::string &state = "ready", bool png = false) {
  JsonWriter w;
  w.obj().key("t").str("client").key("ll125").str("1|" + peer.peer + "|" + state + "|" + features);
  if (!code.empty()) w.key("pair126").str(code);
  if (png) w.key("png126").boolean(true);
  return w.end().out;
}

Json read(const std::string &line) {
  JsonParser reader{line.data(), line.data() + line.size()};
  auto value = reader.value();
  CHECK(reader.ok && reader.p == reader.e && value.type == Json::Obj);
  return value;
}

void check_scope(const Json &line, const ll125::Binding &peer) {
  CHECK(line["project"].str == scope.project);
  CHECK(line["branch"].str == scope.branch);
  CHECK(line["scene"].str == scope.scene);
  CHECK(line["peer"].str == peer.peer);
  CHECK(line["session"].str == peer.session);
}

std::optional<identity::Envelope> revision(const Json &line) {
  const auto &fields = line["revision126"];
  JsonWriter w;
  w.obj();
  for (const auto &[key, value] : fields.obj) {
    CHECK(value.type == Json::Str);
    w.key(key.c_str()).str(value.str);
  }
  return identity::decode(w.end().out);
}
}  // namespace

void test_a126_syncsender() {
  test("A late mismatched pairing stops broadcasts and edits delay matched snapshots", [] {
    using sender::Admission;
    const auto offer = hello(binding, sender::code(scope), "geometry126=1");
    CHECK(sender::admit({}, false, false, true) == Admission::Legacy);
    CHECK(sender::admit(R"({"t":"client"})", false, true, false) == Admission::Legacy);
    CHECK(sender::admit(offer, false, false, true) == Admission::Refuse);
    CHECK(sender::admit(offer, false, true, false) == Admission::Stop);
    CHECK(sender::admit(R"({"pair126":null})", false, true, true) == Admission::Stop);
    CHECK(sender::admit(offer, true, true, true) == Admission::Wait);
    CHECK(sender::admit(offer, true, false, true) == Admission::Wait);
    CHECK(sender::admit(offer, true, true, false) == Admission::Paired);
  });

  test("Live Link pairing requires the exact locally selected saved scope and ready binding", [] {
    const std::string code = "project-a/main/scene-a";
    const std::string features = "geometry126=1,recovery126=1";
    CHECK(sender::code(scope) == code);
    CHECK(sender::code({"project/a", "main", "scene-a"}).empty());
    CHECK(sender::pair(scope, binding, hello(binding, code, features)).has_value());
    CHECK(!sender::pair({}, binding, hello(binding, code, features)));
    CHECK(!sender::pair(scope, binding, hello(binding, "project-b/main/scene-a", features)));
    CHECK(!sender::pair(scope, binding, hello(binding, "project-a/feature/scene-a", features)));
    CHECK(!sender::pair(scope, binding, hello(binding, "project-a/main/scene-b", features)));
    CHECK(!sender::pair(scope, binding, hello(binding, "project-a/main/Scene-a", features)));
    CHECK(!sender::pair(scope, binding, hello(binding, code, features, "busy")));
    CHECK(!sender::pair(scope, {binding.peer, "scene-b", binding.session}, hello(binding, code, features)));
    CHECK(!sender::pair(scope, {binding.peer, binding.scene, ""}, hello(binding, code, features)));
    CHECK(!sender::pair(scope, {"receiver-b", binding.scene, binding.session}, hello(binding, code, features)));

    auto malformed = hello(binding, code, features);
    malformed.pop_back();
    CHECK(!sender::pair(scope, binding, malformed));
    CHECK(!sender::pair(scope, binding, malformed + R"(,"pair126":"other"})"));
    CHECK(!sender::pair(scope, binding, hello(binding, code, features) + std::string(512, ' ')));
  });

  test("An opted-in receiver negotiates supported lanes alongside exact legacy peers", [] {
    const std::string code = sender::code(scope);
    const ll125::Binding second{"receiver-b", "scene-a", "session-b"};
    const auto geometry = hello(binding, code, "geometry126=1,texture126=2");
    const auto texture = hello(second, code, "texture126=1,recovery126=1", "ready", true);
    const auto legacy = hello(second, {}, "geometry126=1,recovery126=1");
    CHECK(!sender::pair(scope, second, {}));
    CHECK(!sender::pair(scope, second, R"({"t":"client","app":"Unity"})"));
    CHECK(!sender::pair(scope, second, legacy));
    CHECK(!sender::pair(scope, second, hello(second, code, "geometry126=2,lighting126=1")));

    const auto a = sender::pair(scope, binding, geometry);
    const auto b = sender::pair(scope, second, texture);
    CHECK(a && b);
    if (!a || !b) return;
    CHECK(!a->png_only && b->png_only);
    CHECK(a->accepts(binding) && b->accepts(second));
    CHECK(!a->accepts(second) && !b->accepts(binding));
    CHECK(!a->accepts({binding.peer, binding.scene, "new-session"}));
    CHECK(!a->accepts({binding.peer, "another-scene", binding.session}));
    CHECK(ll125::check(ll125::parse_offer(geometry), "geometry126", 1).supported);
    CHECK(!ll125::check(ll125::parse_offer(geometry), "texture126", 1).supported);
    CHECK(!ll125::check(ll125::parse_offer(texture), "geometry126", 1).supported);
    CHECK(ll125::check(ll125::parse_offer(texture), "texture126", 1).supported);
    CHECK(!ll125::check(ll125::parse_offer(geometry), "recovery126", 1).supported);
    CHECK(ll125::check(ll125::parse_offer(texture), "recovery126", 1).supported);
  });

  test("A late pairing announcement names the new negotiated session", [] {
    const ll125::Binding late{binding.peer, binding.scene, "session-late"};
    CHECK(!sender::pair(scope, binding, {}));
    const auto offer = hello(late, sender::code(scope), "recovery126=1");
    const auto paired = sender::pair(scope, late, offer);
    CHECK(paired.has_value());
    if (!paired) return;
    const auto negotiated = read(ll125::session_line(ll125::parse_offer(offer), late));
    const auto announced = read(paired->announcement(""));
    CHECK(negotiated["t"].str == "ll125" && negotiated["ready"].b);
    CHECK(announced["t"].str == "sync126" && announced["mode"].str == "protect");
    CHECK(announced["scene"].str == negotiated["scene"].str);
    CHECK(announced["peer"].str == negotiated["peer"].str);
    CHECK(announced["session"].str == negotiated["session"].str);
    check_scope(announced, late);
    CHECK(!paired->accepts(binding));
  });

  test("Scoped preview and exact frames carry the same persisted mesh owner and map channel", [] {
    constexpr uint64_t preview_number = 9007199254740993ull;
    const identity::Target mesh{scope, "17", "mesh", {}};
    const identity::Target map{scope, "17", "map_6_oak-01_Base_Map", "material_oak-01"};
    for (const auto &target : {mesh, map}) {
      const bool is_mesh = target.component == "mesh";
      const std::string legacy = is_mesh ? R"({"t":"mesh","id":17,"topology":true,"verts":4,"bin":256})"
                                         : R"({"t":"texture","key":42,"format":"png","non_color":false,"bin":64})";
      for (auto op : {identity::Op::Preview, identity::Op::Final}) {
        const auto number = preview_number + (op == identity::Op::Final);
        auto scoped = legacy;
        sender::stamp(scoped, binding, identity::encode({target, number, op}));
        const auto transmitted = read(scoped);
        CHECK(transmitted["t"].str == (is_mesh ? "mesh" : "texture"));
        CHECK(transmitted["peer"].str == binding.peer && transmitted["session"].str == binding.session);
        CHECK(transmitted["bin"].integer() == (is_mesh ? 256 : 64));
        CHECK((is_mesh ? transmitted["id"] : transmitted["key"]).integer() == (is_mesh ? 17 : 42));
        const auto record = revision(transmitted);
        CHECK(record && record->op == op && record->revision == number);
        CHECK(record && record->target.scope == scope && record->target.object == "17");
        CHECK(record && record->target.component == target.component && record->target.asset == target.asset);
      }
      CHECK(read(legacy)["revision126"].type == Json::Null);
    }
  });

  test("A complete source inventory preserves large object IDs and maps deletion defaults safely", [] {
    auto paired = sender::pair(scope, binding, hello(binding, sender::code(scope), "recovery126=1"));
    CHECK(paired.has_value());
    if (!paired) return;
    constexpr uint64_t high = 9007199254740993ull;
    const std::set<uint64_t> objects{high, 42, 17};
    const std::pair<const char *, const char *> policies[] = {
        {"", "protect"}, {"protected", "protect"}, {"forgotten-policy", "protect"},
        {"restore", "automatic"}, {"two_way", "two_way"},
    };
    for (const auto &[saved, mode] : policies) {
      const auto line = read(paired->inventory(saved, high, objects));
      check_scope(line, binding);
      CHECK(line["t"].str == "inventory126" && line["mode"].str == mode);
      CHECK(line["revision"].type == Json::Str && line["revision"].str == "9007199254740993");
      CHECK(line["objects"].size() == 3);
      CHECK(line["objects"][0].str == "17" && line["objects"][1].str == "42");
      CHECK(line["objects"][2].str == "9007199254740993");
    }
    const auto empty = read(paired->inventory("protected", high + 1, {}));
    CHECK(empty["objects"].type == Json::Arr && empty["objects"].size() == 0);
    CHECK(empty["revision"].str == "9007199254740994" && empty["mode"].str == "protect");
    CHECK(paired->inventory("protected", 0, objects).empty());
    CHECK(paired->inventory("protected", high, {0, 17}).empty());
  });

  test("Source Undo restores only a root removed in that peer session and fences stale geometry", [] {
    using identity::ApplyResult;
    using identity::Op;
    const ll125::Binding late{binding.peer, binding.scene, "session-late"};
    auto first = sender::pair(scope, binding, hello(binding, sender::code(scope), "recovery126=1"));
    auto fresh = sender::pair(scope, late, hello(late, sender::code(scope), "recovery126=1"));
    CHECK(first && fresh);
    if (!first || !fresh) return;
    CHECK(first->root("protected", 2, 17, true).empty());
    CHECK(first->root("protected", 0, 17, false).empty());
    CHECK(first->root("protected", 2, 0, false).empty());
    first->inventory_due = false;
    auto removed = read(first->root("protected", 2, 17, false));
    CHECK(first->inventory_due);
    CHECK(first->root("protected", 3, 17, false).empty());
    CHECK(fresh->root("protected", 3, 17, true).empty());
    CHECK(first->root("protected", 3, 42, true).empty());
    const auto requested = read(fresh->root("protected", 3, 17, true, true));
    check_scope(requested, late);
    CHECK(requested["t"].str == "restore126" && requested["id"].integer() == 17);
    first->inventory_due = false;
    auto restored = read(first->root("protected", 4, 17, true));
    CHECK(first->inventory_due);
    CHECK(first->root("protected", 5, 17, true).empty());
    check_scope(removed, binding);
    check_scope(restored, binding);
    CHECK(removed["t"].str == "delete" && restored["t"].str == "restore126");
    CHECK(removed["mode"].str == "protect" && restored["mode"].str == "protect");
    CHECK(removed["id"].integer() == 17 && restored["id"].integer() == 17);
    const auto del = revision(removed);
    const auto undo = revision(restored);
    CHECK(del && del->op == Op::Delete && del->revision == 2);
    CHECK(undo && undo->op == Op::Restore && undo->revision == 4);
    CHECK(del && del->target.object == "17" && del->target.component == "root" && del->target.asset.empty());
    if (!del || !undo) return;
    const auto commit = [](const identity::Envelope &, std::string_view, size_t) { return true; };
    const identity::Target mesh{scope, "17", "mesh", {}};
    identity::RevisionStore receiver(scope);
    CHECK(receiver.apply({mesh, 1, Op::Final}, true, commit) == ApplyResult::Applied);
    CHECK(receiver.apply(*del, true, commit) == ApplyResult::Applied);
    CHECK(receiver.apply({mesh, 3, Op::Preview}, true, commit) == ApplyResult::Deleted);
    CHECK(receiver.apply(*undo, true, commit) == ApplyResult::Applied);
    CHECK(receiver.apply({mesh, 3, Op::Final}, true, commit) == ApplyResult::Stale);
    CHECK(receiver.apply({mesh, 5, Op::Final}, true, commit) == ApplyResult::Applied);
  });
}

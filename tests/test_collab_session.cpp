// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_session.h"

void run_collab_session_tests() {
  using namespace bl::collab;
  test("Collaboration: editor leases isolate independent objects and scenes", [] {
    const auto t = LeaseAuthority::Clock::time_point{};
    LeaseAuthority authority;
    auto first = authority.acquire("one", {"scene/a/object/1", "scene/a/material/m"}, t);
    auto second = authority.acquire("two", {"scene/a/object/2", "scene/b"}, t);
    CHECK(first.has_value() && second.has_value());
    if (!first || !second) return;
    CHECK(!authority.acquire("three", {"scene/a"}, t));
    CHECK(!authority.acquire("three", {"scene/a/object/3", "scene/a/material/m"}, t));
    CHECK(authority.active(t).size() == 2);
    CHECK(authority.covers("one", first->token, {{{"scene/a/object/1/transform", "old", "new"}}}, t));
    CHECK(!authority.covers("one", first->token, {{{"scene/a/object/10/transform", "old", "new"}}}, t));
    CHECK(!authority.covers("two", first->token, {{{"scene/a/object/1/transform", "old", "new"}}}, t));
    authority.disconnect("one");
    CHECK(authority.acquire("three", {"scene/a/material/m"}, t).has_value());
    CHECK(!authority.acquire("one", {""}, t));
  });

  test("Collaboration: only the holder can renew a lease before its deadline", [] {
    const auto t = LeaseAuthority::Clock::time_point{};
    LeaseAuthority authority;
    const auto first = authority.acquire("one", {"scene/a"}, t);
    CHECK(first.has_value());
    if (!first) return;
    const auto middle = t + std::chrono::seconds(6);
    CHECK(!authority.renew("two", first->token, middle));
    CHECK(authority.renew("one", first->token, middle));
    CHECK(!authority.acquire("two", {"scene/a"}, t + LeaseAuthority::lifetime));
    authority.release("two", first->token);
    CHECK(authority.active(middle).size() == 1);
    CHECK(authority.acquire("two", {"scene/a"}, middle + LeaseAuthority::lifetime).has_value());
    CHECK(!authority.renew("one", first->token, middle + LeaseAuthority::lifetime));
  });

  test("Collaboration: bounded edit encoding preserves values and validates inverse edits", [] {
    Edit edit{{{"notes/scene-a", {}, std::string("line\0end", 8)}, {"scene/a/object/1", "before", ""}}};
    std::string bytes;
    CHECK(encode_edit(edit, bytes));
    Edit result;
    CHECK(decode_edit(bytes, result));
    CHECK(result.changes.size() == 2);
    if (result.changes.size() != 2) return;
    CHECK(result.changes[0].after == edit.changes[0].after);
    CHECK(!result.changes[0].before && result.changes[1].after && result.changes[1].after->empty());
    CHECK(matches_before(result, [](const std::string &key) -> std::optional<std::string> {
      if (key == "scene/a/object/1") return "before";
      return {};
    }));
    CHECK(!matches_before(inverse_edit(result), [](const std::string &) { return std::optional<std::string>{}; }));
    CHECK(!decode_edit(bytes + "tail", result));
    CHECK(!decode_edit(bytes.substr(0, bytes.size() - 1), result));
    CHECK(!encode_edit({{{"scene/../file", {}, "new"}}}, bytes));
    CHECK(!encode_edit({{{"scene/a", {}, "one"}, {"scene/a", {}, "two"}}}, bytes));
    CHECK(result.changes.size() == 2);
  });

  test("Collaboration: ordered proposals converge and failed persistence leaves both replicas intact", [] {
    const auto t = LeaseAuthority::Clock::time_point{};
    Replica host, guest;
    const auto lease = host.leases().acquire("author", {"scene/a/object/1"}, t);
    CHECK(lease.has_value());
    if (!lease) return;
    const Edit first{{{"scene/a/object/1", {}, "first"}}};
    const auto persist = [](const OrderedEdit &) { return true; };
    CHECK(!host.propose("author", lease->token, first, t, [](const OrderedEdit &) { return false; }));
    CHECK(host.sequence() == 0 && host.records().empty());
    const auto accepted = host.propose("author", lease->token, first, t, persist);
    CHECK(accepted.has_value());
    if (!accepted) return;
    CHECK(!host.propose("author", lease->token, first, t, persist));
    CHECK(!guest.receive({2, "author", first}, persist));
    CHECK(guest.receive(*accepted, persist));
    CHECK(!guest.receive(*accepted, persist));
    CHECK(guest.records() == host.records() && guest.sequence() == 1);
    const auto undone = host.propose("author", lease->token, inverse_edit(first), t, persist);
    CHECK(undone.has_value());
    if (!undone) return;
    CHECK(guest.receive(*undone, persist));
    CHECK(guest.records().empty() && host.records().empty() && guest.sequence() == 2);
  });
}

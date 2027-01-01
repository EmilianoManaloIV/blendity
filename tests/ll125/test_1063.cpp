// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/scene/ac123/wire.h"
#include "../../src/scene/vg124/wire.h"
#include "../../src/scene/ll125/ll125_protocol.h"

namespace {
std::string client_line(const std::string &value) {
  return R"({"t":"client","ll125":")" + value + R"("})";
}
}  // namespace

void run_ll125_1063_tests() {
  test("Live Link 1063: Unity 1.2.4 and extended peers retain separate capabilities", [] {
    // LiveLinkDiscovery.cs Hello("Unity") at 439a18a3, after server removes LF.
    const std::string legacy =
        R"({"t":"client","app":"Unity","bridge":"1.2.4","caps":["skins","lightmaps"],)"
        R"("ac":{"versions":[2],"mode":"native","features":["hull","trigger","material","filter","mixed"],)"
        R"("parts":65535,"vertices":64,"triangles":124},"vg":1})";
    const auto modern = legacy.substr(0, legacy.size() - 1) + R"(,"ll125":"1|unity-a|ready|lights=1,atlas=2"})";
    const auto old = ll125::parse_offer(legacy);
    const auto next = ll125::parse_offer(modern);
    const auto silent = ll125::parse_offer("");
    for (const auto &line : {legacy, modern}) {
      const auto ac = ac123::wire_caps(line);
      CHECK(ac.version == 2 && ac.trigger && ac.hull && ac.parts == 65535);
      CHECK(vg124::wire_offered(line));
    }
    for (const auto &offer : {old, silent}) {
      CHECK(!offer.extended && !offer.ready && offer.features.empty());
      const auto decision = ll125::check(offer, "lights", 1);
      CHECK(!decision.supported && !decision.reason.empty());
      CHECK(ll125::session_line(offer, {"unity-a", "room", "s1"}).empty());
    }
    CHECK(next.extended && next.ready && next.peer == "unity-a");
    CHECK(ll125::check(next, "lights", 1).supported);
    CHECK(ll125::check(next, "atlas", 2).supported);
    for (const auto &decision : {ll125::check(next, "atlas", 1), ll125::check(next, "lights", 2),
                                 ll125::check(next, "lightmaps", 1), ll125::check(next, "Lights", 1)})
      CHECK(!decision.supported && !decision.reason.empty());
  });

  test("Live Link 1063: ambiguous or truncated offers grant no partial features", [] {
    const auto reject = [](const std::string &line) {
      const auto offer = ll125::parse_offer(line);
      CHECK(!offer.extended && !offer.ready && offer.features.empty());
      CHECK(!offer.reason.empty() && !ll125::check(offer, "lights", 1).supported);
    };
    for (const char *value : {"2|p|ready|lights=1", "1||ready|lights=1", "1|p|unknown|lights=1",
                              "1|p|ready|lights=1,lights=2", "1|p|ready|lights=1,", "1|p|ready|lights=0",
                              "1|p|ready|lights=1,b=65536", "1|p|ready|lights=1.0", "1|p|ready|lights=-1"})
      reject(client_line(value));
    reject(R"({"t":"client","ll125":"1|p|ready|lights=1","ll\u003125":"1|p|ready|lights=1"})");
    reject(R"({"t":"hello","ll125":"1|p|ready|lights=1"})");
    reject(R"({"t":"client","ll125":"1|p|ready|lights=1","x":[1,]})");
    auto line = client_line("1|p|ready|lights=1");
    reject(line.substr(0, line.size() - 1));
    reject(line + "{}");
    line.resize(511, ' ');
    CHECK(ll125::check(ll125::parse_offer(line), "lights", 1).supported);
    reject(line + " ");
    const auto empty = ll125::parse_offer(client_line("1|p|ready|"));
    CHECK(empty.ready && !ll125::check(empty, "lights", 1).supported);
    const std::string peer(64, 'p'), feature(32, 'f');
    CHECK(ll125::check(ll125::parse_offer(client_line("1|" + peer + "|ready|" + feature + "=65535")),
                       feature, 65535).supported);
    reject(client_line("1|" + peer + "p|ready|lights=1"));
    reject(client_line("1|p|ready|" + feature + "f=1"));
  });

  test("1600: compact reflection offers retain existing paired features and reject aliases", [] {
    const auto offer = ll125::parse_offer(client_line("1|p|ready|ack=1,atlas=1,bake127=1,rp=1"));
    CHECK(offer.ready && offer.peer == "p");
    for (const auto *name : {"ack", "atlas", "bake127", "lights", "probes", "lighting126"})
      CHECK(ll125::check(offer, name, 1).supported);
    CHECK(!ll125::check(offer, "environment", 1).supported);
    CHECK(!ll125::check(ll125::parse_offer(client_line("1|p|ready|rp=2")), "lighting126", 1).supported);
    for (const auto *value : {"rp=1,lights=1", "probes=1,rp=1", "rp=1,lighting126=2", "rp=1,rp=1"})
      CHECK(!ll125::parse_offer(client_line(std::string("1|p|ready|") + value)).extended);
  });

  test("Live Link 1063: readiness and reconnect bind to one peer, scene and session", [] {
    const auto busy = ll125::parse_offer(client_line("1|p|busy|lights=1"));
    const auto ready = ll125::parse_offer(client_line("1|p|ready|lights=1"));
    const ll125::Binding first{"p", "room", "s1"}, current{"p", "room", "s2"};
    CHECK(busy.extended && !busy.ready);
    const auto decision = ll125::check(busy, "lights", 1);
    CHECK(!decision.supported && !decision.reason.empty());
    CHECK(ll125::session_line(busy, first) ==
          R"({"t":"ll125","v":1,"peer":"p","scene":"room","session":"s1","ready":false})");
    CHECK(ll125::session_line(ready, current) ==
          R"({"t":"ll125","v":1,"peer":"p","scene":"room","session":"s2","ready":true})");
    CHECK(ll125::matches(current, current));
    CHECK(!ll125::matches(current, first));
    CHECK(!ll125::matches(current, {"q", "room", "s2"}));
    CHECK(!ll125::matches(current, {"p", "hall", "s2"}));
    CHECK(ll125::session_line(ready, {"q", "room", "s2"}).empty());
    for (const ll125::Binding &invalid : {ll125::Binding{"p", "bad/scene", "s2"},
                                          ll125::Binding{"p", "room", ""}, ll125::Binding{}}) {
      CHECK(!ll125::matches(invalid, invalid));
      CHECK(ll125::session_line(ready, invalid).empty());
    }
  });
}

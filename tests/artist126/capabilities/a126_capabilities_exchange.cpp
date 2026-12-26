// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/capabilities/a126_capabilities_exchange.h"

namespace {

using namespace bl::artist126::capabilities;

std::string hello(const char *app, const std::string &ll125, const char *bridge = "1.2.6") {
  return std::string(R"({"t":"client","app":")") + app + R"(","bridge":")" + bridge +
         R"(","ll125":")" + ll125 + R"("})";
}

}  // namespace

void test_a126_capabilities() {
  test("Live Link 1159: list the nine negotiated features for each of four receivers", [] {
    struct Receiver {
      const char *app;
      const char *hello_value;
      std::array<bool, 9> supported;
    };
    // These represent intentionally different offers in one synthetic four-peer session.
    // The app name alone does not describe the real bridge implementation.
    constexpr Receiver receivers[] = {
        {"Unity", "1|unity|ready|geometry126=1,texture126=1,lighting126=1,collision126=1,recovery126=1,"
                  "material126=1,hdr126=1,alpha126=1,volumes126=1,transport=1,ack=1",
         {true, true, true, true, true, true, true, true, true}},
        {"Unreal", "1|unreal|ready|geometry126=1,collision126=1,lighting126=2",
         {true, false, false, true, false, false, false, false, false}},
        {"Godot", "1|godot|ready|texture126=1,material126=1,alpha126=1",
         {false, true, false, false, false, true, false, true, false}},
        {"Blender", "1|blender|busy|geometry126=1,texture126=1,recovery126=1",
         {false, false, false, false, false, false, false, false, false}},
    };
    constexpr Feature features[] = {Feature::Geometry, Feature::Texture, Feature::Lighting, Feature::Collision,
                                    Feature::Recovery, Feature::Material, Feature::Hdr, Feature::Alpha, Feature::Volumes};
    constexpr std::string_view keys[] = {"geometry126", "texture126", "lighting126", "collision126", "recovery126",
                                         "material126", "hdr126", "alpha126", "volumes126"};
    for (const auto &receiver : receivers) {
      const std::string line = hello(receiver.app, receiver.hello_value);
      CHECK(line.size() <= 511);
      const auto offer = ll125::parse_offer(line);
      CHECK(offer.extended);
      const ll125::Binding current{offer.peer, "room", "s1"};
      const auto listing = list(offer);
      for (size_t i = 0; i < listing.size(); ++i) {
        const auto &entry = listing[i];
        CHECK(entry.feature == features[i] && entry.key == keys[i]);
        CHECK(entry.version == 1 && !entry.name.empty());
        CHECK(entry.decision.supported == receiver.supported[i]);
        CHECK(entry.decision.reason.empty() == receiver.supported[i]);
        const auto dispatch = preflight(offer, current, current, {entry.feature});
        CHECK(dispatch.supported == receiver.supported[i]);
        CHECK(dispatch.reason == entry.decision.reason);
        const auto by_key = preflight(offer, current, current, keys[i], 1);
        CHECK(by_key.supported == dispatch.supported && by_key.reason == dispatch.reason);
      }
    }
  });

  test("Live Link 1159: 1.2.5, missing and invalid hellos grant no 1.2.6 changes", [] {
    // Version 1.2.5 already has ll125 offers and independent gates.
    const auto legacy = ll125::parse_offer(
        hello("Unity", "1|unity|ready|materials=1,lights=1,transport=1,ack=1", "1.2.5"));
    const ll125::Binding current{"unity", "room", "s1"};
    CHECK(ll125::session_line(legacy, current) ==
          R"({"t":"ll125","v":1,"peer":"unity","scene":"room","session":"s1","ready":true})");
    const auto wrong_protocol = ll125::parse_offer(hello("Unity", "2|unity|ready|geometry126=1"));
    const auto duplicate = ll125::parse_offer(hello("Unity", "1|unity|ready|geometry126=1,geometry126=2"));
    auto truncated = hello("Unity", "1|unity|ready|geometry126=1");
    truncated.pop_back();
    const auto incomplete = ll125::parse_offer(truncated);
    const auto no_extension = ll125::parse_offer(R"({"t":"client","app":"Unity","bridge":"1.2.5"})");
    for (const auto &offer : {legacy, wrong_protocol, duplicate, incomplete, no_extension, ll125::parse_offer("")}) {
      for (const auto &entry : list(offer)) CHECK(!entry.decision.supported && !entry.decision.reason.empty());
      const auto decision = preflight(offer, current, current, {Feature::Geometry});
      CHECK(!decision.supported && !decision.reason.empty());
    }
    for (const char *key : {"materials", "lights", "transport", "ack"}) CHECK(ll125::check(legacy, key, 1).supported);
    CHECK(!ll125::check(legacy, "lights", 2).supported);
  });

  test("Live Link 1159: the last legal hello byte preserves both capability generations", [] {
    constexpr size_t max_line = 511;
    std::string line = R"({"t":"client","app":"Unity","bridge":"1.2.6","caps":["skins"],)"
                       R"("ll125":"1|unity|ready|materials=1,lights=1,transport=1,ack=1,geometry126=1)"
                       R"(,texture126=1,lighting126=1,collision126=1,recovery126=1,material126=1)"
                       R"(,hdr126=1,alpha126=1,volumes126=1","fixture_padding":""})";
    CHECK(line.size() < max_line);
    line.insert(line.size() - 2, max_line - line.size(), 'x');
    CHECK(line.size() == max_line);

    const ll125::Binding current{"unity", "room", "s1"};
    const auto full = ll125::parse_offer(line);
    for (const auto &entry : list(full)) CHECK(entry.decision.supported);
    CHECK(preflight(full, current, current, {Feature::Texture, Feature::Hdr, Feature::Alpha}).supported);
    for (const char *key : {"materials", "lights", "transport", "ack"}) CHECK(ll125::check(full, key, 1).supported);

    line.erase(line.size() - 3, 1);
    CHECK(preflight(ll125::parse_offer(line + '\r'), current, current, "volumes126", 1).supported);
    const auto oversized = ll125::parse_offer(line + " \r");
    for (const auto &entry : list(oversized)) CHECK(!entry.decision.supported && !entry.decision.reason.empty());
    CHECK(!preflight(oversized, current, current, {Feature::Geometry}).supported);
  });

  test("Live Link 1159: a compound request must have every exact feature before dispatch", [] {
    const ll125::Binding current{"p", "room", "s1"};
    const auto texture = ll125::parse_offer(hello("Unity", "1|p|ready|texture126=1"));
    const auto wrong_hdr = ll125::parse_offer(hello("Unity", "1|p|ready|texture126=1,hdr126=2"));
    const auto hdr_texture = ll125::parse_offer(hello("Unity", "1|p|ready|texture126=1,hdr126=1"));
    CHECK(preflight(texture, current, current, {Feature::Texture}).supported);
    const auto missing = preflight(texture, current, current, {Feature::Texture, Feature::Hdr});
    CHECK(!missing.supported && missing.reason.find("hdr126") != std::string::npos);
    const auto mismatch = preflight(wrong_hdr, current, current, {Feature::Texture, Feature::Hdr});
    CHECK(!mismatch.supported && mismatch.reason.find("version mismatch") != std::string::npos);
    CHECK(preflight(hdr_texture, current, current, {Feature::Texture, Feature::Hdr}).supported);
    CHECK(!ll125::check(hdr_texture, "transport", 1).supported);
    CHECK(!ll125::check(hdr_texture, "ack", 1).supported);
    CHECK(!preflight(hdr_texture, current, current, {}).supported);
    CHECK(!preflight(hdr_texture, current, current, "HDR126", 1).supported);
    CHECK(!preflight(hdr_texture, current, current, "hdr126", 2).supported);
    CHECK(!preflight(hdr_texture, current, current, "transport", 1).supported);
    CHECK(!preflight(wrong_hdr, current, current, "hdr126", 2).supported);
    CHECK(!preflight(hdr_texture, current, {"p", "room", "s2"}, "hdr126", 1).supported);
    CHECK(!preflight(hdr_texture, current, current, {Feature::Texture, static_cast<Feature>(-1)}).supported);
  });

  test("Live Link 1159: reconnect and scene changes deny stale completion and cross-peer offers", [] {
    const auto offer = ll125::parse_offer(hello("Unity", "1|p|ready|geometry126=1"));
    const auto replacement = ll125::parse_offer(hello("Unity", "1|p|ready|texture126=1"));
    const ll125::Binding captured{"p", "room", "s1"}, current{"p", "room", "s2"};
    CHECK(preflight(offer, captured, captured, {Feature::Geometry}).supported);
    CHECK(preflight(offer, current, current, {Feature::Geometry}).supported);
    for (const ll125::Binding &other : {captured, ll125::Binding{"p", "hall", "s2"},
                                       ll125::Binding{"q", "room", "s2"}, ll125::Binding{}}) {
      const auto stale = preflight(offer, current, other, {Feature::Geometry});
      CHECK(!stale.supported && !stale.reason.empty());
    }
    for (const ll125::Binding &invalid : {ll125::Binding{"q", "room", "s2"},
                                         ll125::Binding{"p", "room", ""}, ll125::Binding{"p", "hall/room", "s2"}})
      CHECK(!preflight(offer, invalid, invalid, {Feature::Geometry}).supported);
    CHECK(!preflight(replacement, current, current, {Feature::Geometry}).supported);
    CHECK(preflight(replacement, current, current, {Feature::Texture}).supported);
  });
}

// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/link_capabilities.h"
#include "../src/scene/ll125/ll125_protocol.h"

namespace {
using namespace bl::link127;

Report receiver(const std::string &hello, bool png_only = false, const std::string &session = "current") {
  const auto offer = ll125::parse_offer(hello);
  const ll125::Binding active{"bridge", "room", "current"}, requested{"bridge", "room", session};
  return report([&](const char *key, int version) {
    return active.peer == offer.peer && ll125::matches(active, requested) && ll125::check(offer, key, version).supported;
  }, png_only);
}
}  // namespace

void run_link_capabilities_tests() {
  test("Live Link gates one combined update by each feature version regardless of release label (1464)", [] {
    const auto rows = receiver(R"({"t":"client","bridge":"1.2.6","ll125":"1|bridge|ready|geometry126=1,texture126=1,lights=1,auto127=1,enforce127=2"})");
    int commits = 0;
    auto commit = [&] { ++commits; };
    CHECK(!apply_if_supported(rows, {"geometry126", "texture126", "lights", "enforce127"}, commit).supported);
    CHECK(commits == 0);
    CHECK(apply_if_supported(rows, {"geometry126", "texture126", "lights", "auto127"}, commit).supported);
    CHECK(commits == 1);
    auto other = receiver(R"({"t":"client","bridge":"1.2.7","ll125":"1|other|ready|auto127=1"})");
    CHECK(!apply_if_supported(other, {"auto127"}, commit).supported);
    CHECK(commits == 1);
  });

  test("Live Link reports geometry, images, lighting and importer choices independently", [] {
    auto rows = receiver(R"({"t":"client","ll125":"1|bridge|ready|geometry126=1,texture126=1,jpeg=1,lights=1,auto127=1,enforce127=2"})");
    int geometry = 0, image_count = 0, lighting = 0, imports = 0;
    for (const auto &row : rows) {
      if (!row.supported) continue;
      if (row.group == Group::Geometry) ++geometry;
      if (row.group == Group::Image) ++image_count;
      if (row.group == Group::Lighting) ++lighting;
      if (row.group == Group::Import) ++imports;
    }
    CHECK(geometry == 1 && image_count == 2 && lighting == 1 && imports == 1);
    CHECK(supports(rows, "auto127") && !supports(rows, "enforce127"));
    CHECK(!supports(rows, "lighting126") && !supports(rows, "managed127"));
  });

  test("Live Link keeps a 1.2.6 mesh when a replacement also needs unsupported features", [] {
    auto rows = receiver(R"({"t":"client","bridge":"1.2.6","ll125":"1|bridge|ready|alpha126=1,geometry126=1,recovery126=1,texture126=1"})");
    int mesh = 0;
    CHECK(apply_if_supported(rows, {"geometry126"}, [&] { mesh = 42; }).supported);
    for (auto key : {"managed127", "jpeg", "bake127", "auto127", "unknown"}) {
      auto decision = apply_if_supported(rows, {"geometry126", key}, [&] { mesh = 99; });
      CHECK(!decision.supported && decision.reason.find(key) != std::string::npos);
      CHECK(mesh == 42);
    }
    CHECK(!apply_if_supported(rows, {}, [&] { mesh = 0; }).supported);
    CHECK(mesh == 42);
  });

  test("Live Link honors PNG-only pairing and does not grant codecs without texture support", [] {
    const auto hello = R"({"t":"client","ll125":"1|bridge|ready|texture126=1,jpeg=1,hdr126=1,exrzip=1,alpha126=1"})";
    auto limited = receiver(hello, true);
    CHECK(supports(limited, "texture126") && supports(limited, "alpha126"));
    auto full = receiver(hello);
    auto absent = receiver(R"({"t":"client","ll125":"1|bridge|ready|jpeg=1,hdr126=1,exrzip=1"})");
    for (auto key : {"jpeg", "hdr126", "exrzip"}) {
      CHECK(supports(full, key));
      CHECK(!supports(limited, key) && !supports(absent, key));
    }
  });

  test("Live Link checks the current session before committing a staged bake", [] {
    const auto hello = R"({"t":"client","ll125":"1|bridge|ready|bake127=1,lighting126=1"})";
    int commits = 0;
    auto apply = [&](const Report &rows) {
      return apply_if_supported(rows, {"lighting126", "bake127"}, [&] { ++commits; }).supported;
    };
    CHECK(apply(receiver(hello)));
    CHECK(!apply(receiver(hello, false, "previous")));
    CHECK(!apply(receiver("")));
    CHECK(!apply(receiver(R"({"t":"client","ll125":"1|bridge|busy|bake127=1,lighting126=1"})")));
    CHECK(!apply(receiver(R"({"t":"client","ll125":"1|bridge|ready|bake127=1,lighting126=1,bake127=1"})")));
    CHECK(commits == 1);
  });
}

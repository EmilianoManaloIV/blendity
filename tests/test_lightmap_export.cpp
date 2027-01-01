// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/editor/export_session.h"
#include "../src/editor/ll125/ll125_bake_adapter.h"
#include "../src/image/lightmap_export.h"

#ifdef BL_WITH_OPENEXR
#  include <OpenEXR/ImfChannelList.h>
#  include <OpenEXR/ImfFrameBuffer.h>
#  include <OpenEXR/ImfHeader.h>
#  include <OpenEXR/ImfIO.h>
#  include <OpenEXR/ImfInputFile.h>
#  include <cstring>
#  include <stdexcept>
#endif

namespace {
using image_export::export_lightmap;

ll125::AtlasPage chart_borders() {
  ll125::AtlasPage page;
  page.width = 8;
  page.height = 18;  // Cross the 16-row ZIP block boundary.
  page.flags = ll125::AtlasMask | ll125::AtlasDirection | ll125::AtlasDirect;
  page.lights = {10, 11, 12, 13};
  for (unsigned y = 0; y < page.height; ++y) {
    for (unsigned x = 0; x < page.width; ++x) {
      // Two charts with repeated padding on each side of a dark/bright seam.
      const bool bright = x >= 4;
      page.color.insert(page.color.end(), {bright ? 70000.125f : 0.000123f, y + 0.1234567f, 1.000123f});
      page.direction.insert(page.direction.end(), {bright ? 0.25f : 0.75f, 0.5f, 0.625f, 0.1234567f});
      page.mask.insert(page.mask.end(), {0.0f, y / 18.0f, 1.0f, bright ? 0.125f : 0.875f});
    }
  }
  return page;
}

bool refused(const image_export::LightmapCopy &copy) {
  return !copy.error.empty() && copy.atlas.empty() && copy.color.empty() && copy.direction.empty() && copy.mask.empty();
}

#ifdef BL_WITH_OPENEXR
class LightmapInput : public Imf::IStream {
 public:
  explicit LightmapInput(const std::string &bytes) : Imf::IStream("codec test"), bytes_(bytes) {}

  bool read(char data[], int count) override {
    if (count < 0 || size_t(count) > bytes_.size() - offset_)
      throw std::runtime_error("Read past the end of the EXR copy");
    std::memcpy(data, bytes_.data() + offset_, size_t(count));
    offset_ += size_t(count);
    return offset_ != bytes_.size();
  }

  uint64_t tellg() override { return offset_; }

  void seekg(uint64_t offset) override {
    if (offset > bytes_.size()) throw std::runtime_error("Seek past the end of the EXR copy");
    offset_ = size_t(offset);
  }

 private:
  const std::string &bytes_;
  size_t offset_ = 0;
};

void check_float_file(const Bitmap &source, const std::string &bytes, bool zip) {
  try {
    LightmapInput stream(bytes);
    Imf::InputFile file(stream);
    const auto &header = file.header();
    CHECK(header.compression() == (zip ? Imf::ZIP_COMPRESSION : Imf::NO_COMPRESSION));
    const auto &window = header.dataWindow();
    const bool matching_window = window.min.x == 0 && window.min.y == 0 &&
                                 window.max.x == source.width - 1 && window.max.y == source.height - 1;
    CHECK(matching_window);
    if (!matching_window) return;

    std::vector<float> decoded(source.rgbaf.size(), kNaN);
    Imf::FrameBuffer frame;
    const std::array<const char *, 4> names = {"R", "G", "B", "A"};
    for (size_t i = 0; i < names.size(); ++i) {
      const auto *channel = header.channels().findChannel(names[i]);
      CHECK(channel && channel->type == Imf::FLOAT);
      frame.insert(names[i], Imf::Slice(Imf::FLOAT, reinterpret_cast<char *>(decoded.data() + i),
                                       sizeof(float) * 4, sizeof(float) * 4 * source.width));
    }
    file.setFrameBuffer(frame);
    file.readPixels(0, source.height - 1);
    CHECK(decoded == source.rgbaf);
  } catch (const std::exception &error) {
    std::printf("    Reading the lightmap EXR failed: %s\n", error.what());
    CHECK(false);
  }
}

Bitmap top_first(const ll125::AtlasPage &page, const std::vector<float> &plane, size_t channels) {
  Bitmap expected;
  expected.width = int(page.width);
  expected.height = int(page.height);
  expected.is_float = true;
  for (unsigned y = page.height; y > 0; --y) {
    for (unsigned x = 0; x < page.width; ++x) {
      const size_t i = ((y - 1) * page.width + x) * channels;
      expected.rgbaf.insert(expected.rgbaf.end(), {plane[i], plane[i + 1], plane[i + 2],
                                                    channels == 3 ? 1.0f : plane[i + 3]});
    }
  }
  return expected;
}
#endif

}  // namespace

void test_lightmap_export() {
  test("Delta and complete page encoders use the requested limit and report the encoded size", [] {
    LightingData data;
    data.pages.resize(1);
    data.pages[0].width = 8;
    data.pages[0].height = 4;
    data.pages[0].texels.assign(32, Vec3(4, 2, 1));
    const std::vector<ll125::BakeOwner> owners{{7, 0, {0, 11, 12, 13, 16}}};
    for (bool complete : {false, true}) {
      ll125::BakeTransfer sender;
      ll125::BakeDelta delta;
      CHECK(!sender.prepare(data, owners, false, false, delta, complete, {"4", "hdr", "0"}));
      CHECK(delta.pages.empty() && delta.results.empty());
      CHECK(sender.prepare(data, owners, false, false, delta, complete, {"8", "hdr", "0"}));
      CHECK(delta.results.size() == 1 && delta.pages.size() == 1);
      if (delta.pages.empty() || delta.results.empty()) return;
      const auto &result = delta.results.begin()->second;
      CHECK(result.fields.resolution == "8 x 4");
      CHECK(result.transfer_bytes == delta.pages.begin()->second.size());
    }
  });

  test("Scene Atlas keeps the acknowledged bake when a 1024 page exceeds the saved 512 limit", [] {
    using namespace bl::ll125;
    for (bool complete : {false, true}) {
      Scene scene;
      auto *wall = scene.create("Wall");
      auto mesh = std::make_shared<Mesh>();
      mesh->add_vert({0, 0, 0});
      mesh->add_vert({1, 0, 0});
      mesh->add_vert({0, 1, 0});
      mesh->add_face({0, 1, 2});
      mesh->touch();
      wall->add<MeshFilter>()->mesh = mesh;
      wall->add<MeshRenderer>()->contribute_gi = true;
      LightingData data;
      data.scene_key = 123;
      data.pages.resize(1);
      data.pages[0].width = data.pages[0].height = 16;
      data.pages[0].texels.assign(256, Vec3(2, 0, 0));
      auto &entry = data.entries[wall->id];
      entry.hash = lightmap_content_hash(*mesh, wall->world_matrix());
      entry.tri_uv = {{.25f, .25f}, {.75f, .25f}, {.25f, .75f}};
      BakeRequest request;
      request.ready = request.static_gi = request.uv2 = request.current = true;
      request.atlas = request.shader = request.composition = true;
      const Binding binding{"peer", "room", "s1"};
      Offer offer{true, true, binding.peer, {}, {{"atlas", 1}, {"transport", 1}, {"ack", 1}}};
      if (complete) offer.features["bake127"] = 1;
      BakeAdapter adapter;
      TransferQueue tx(binding), rx(binding);
      auto submit = [&] { return adapter.submit(scene, data, request, 16, 2, binding, offer, tx); };
      export_session::Session profile;
      profile.global.lightmap = {"2048", "hdr", "0"};
      CHECK(profile.project.set("lightmap_resolution", "512"));
      const auto rows = link127::report([&](const char *key, int version) {
        return ll125::check(offer, key, version).supported;
      }, false);
      request.lightmap = export_session::effective(profile, "Unity 6", {}, rows).lightmap;
      CHECK(request.lightmap.resolution == "512");
      CHECK(submit().empty());
      TransferChunk chunk;
      std::string bytes;
      CHECK(tx.peek(chunk) && rx.receive(chunk, bytes) && tx.advance(chunk));
      CHECK(bytes.find("BAP1") != std::string::npos);
      CHECK(adapter.receipt(adapter.pending(), true));

      auto &page = data.pages.front();
      page.width = page.height = 1024;
      page.texels.resize(1024 * 1024, Vec3(4, 0, 0));
      CHECK(submit().find("Rebake") != std::string::npos);
      CHECK(!tx.depth() && !adapter.pending());
      page.width = page.height = 16;
      page.texels.resize(256);
      profile.engines["Unity"].lightmap.format = "exr";
      request.lightmap = export_session::effective(profile, "Unity 6", {}, rows).lightmap;
      CHECK(submit().find("linear HDR") != std::string::npos);
      CHECK(!tx.depth() && !adapter.pending());
      request.lightmap.format = "hdr";
      request.lightmap.compression = "75";
      CHECK(submit().find("Uncompressed") != std::string::npos);
      CHECK(!tx.depth() && !adapter.pending());
      request.lightmap.compression = "0";
      // Returning to the confirmed page must still be a no-op.
      CHECK(submit().empty() && !tx.depth() && !adapter.pending());
      page.texels.front().x += 1;
      CHECK(submit().empty() && tx.depth() && adapter.pending());
    }
  });

  test("Linear HDR keeps highlights, chart borders, direction divisors and four shadow lights", [] {
    const auto page = chart_borders();
    const auto copy = export_lightmap(page, {"18", "HDR", "0"}, {});
    CHECK(copy.error.empty() && copy.color.empty() && copy.direction.empty() && copy.mask.empty());
    ll125::AtlasPage decoded;
    CHECK(ll125::decode_atlas(copy.atlas, ll125::atlas_hash(copy.atlas), decoded));
    CHECK(decoded.width == 8 && decoded.height == 18 && decoded.flags == page.flags && decoded.lights == page.lights);
    CHECK(decoded.color == page.color && decoded.direction == page.direction && decoded.mask == page.mask);
    CHECK(export_lightmap(page, {}, {}).atlas == copy.atlas);
  });

  test("ZIP and local uncompressed FLOAT EXR preserve every lightmap sample and row", [] {
    const auto page = chart_borders();
    const auto receiver = image_export::local_receiver();
    for (bool zip : {true, false}) {
      const auto files = export_lightmap(page, {"original", "EXR", zip ? "auto" : "0"}, receiver, true);
#ifdef BL_WITH_OPENEXR
      CHECK(files.error.empty() && files.atlas.empty());
      if (!files.error.empty()) continue;
      check_float_file(top_first(page, page.color, 3), files.color, zip);
      check_float_file(top_first(page, page.direction, 4), files.direction, zip);
      check_float_file(top_first(page, page.mask, 4), files.mask, zip);
#else
      CHECK(refused(files) && files.error.find("EXR") != std::string::npos);
#endif
    }
    CHECK(page.color == chart_borders().color);
  });

  test("A color-only bake needs no packed alpha support and exports no extra files", [] {
    auto page = chart_borders();
    page.flags = 0;
    page.lights = {};
    page.mask.clear();
    page.direction.clear();
    const image_export::Receiver target{true, false, true, false, 2048};
    const auto files = export_lightmap(page, {"", "exr", ""}, target);
#ifdef BL_WITH_OPENEXR
    CHECK(files.error.empty() && files.direction.empty() && files.mask.empty() && files.atlas.empty());
    if (files.error.empty()) check_float_file(top_first(page, page.color, 3), files.color, true);
#else
    CHECK(refused(files));
#endif
  });

  test("Missing channels, bad samples or unsupported settings leave no partial bake", [] {
    auto page = chart_borders();
    const auto receiver = image_export::local_receiver();
    CHECK(refused(export_lightmap(page, {"17", "hdr", ""}, receiver)));
    CHECK(refused(export_lightmap(page, {"", "jpeg", ""}, receiver)));
    CHECK(refused(export_lightmap(page, {"", "exr", "80"}, receiver)));
    CHECK(refused(export_lightmap(page, {"", "exr", "0"}, receiver)));
    CHECK(refused(export_lightmap(page, {"", "exr", ""}, {})));
    image_export::Receiver rgb_only{true, false, true, false, 2048};
    CHECK(refused(export_lightmap(page, {"", "exr", ""}, rgb_only)));
    page.mask.pop_back();
    CHECK(refused(export_lightmap(page, {}, {})));
    CHECK(refused(export_lightmap(page, {"", "exr", ""}, receiver, true)));
    page = chart_borders();
    page.direction[3] = 0.0f;
    CHECK(refused(export_lightmap(page, {}, {})));
    page = chart_borders();
    page.color[0] = kNaN;
    CHECK(refused(export_lightmap(page, {}, {})));
    CHECK(refused(export_lightmap({}, {}, {})));
  });

  test("Duplicate shadow light assignments refuse every file without changing chart data", [] {
    auto page = chart_borders();
    page.lights[3] = page.lights[0];
    const auto before = page;
    const auto receiver = image_export::local_receiver();
    CHECK(refused(export_lightmap(page, {}, receiver)));
    CHECK(refused(export_lightmap(page, {"original", "exr", "auto"}, receiver)));
    CHECK(refused(export_lightmap(page, {"original", "exr", "0"}, receiver, true)));
    CHECK(page.color == before.color && page.direction == before.direction && page.mask == before.mask);
    CHECK(page.lights == before.lights && page.flags == before.flags);
    page.lights[3] = 13;
    CHECK(!export_lightmap(page, {}, receiver).atlas.empty());
  });
}

// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/render/texture_bake.h"
#include "../../../src/editor/artist126/imagewire/a126_imagewire.h"

void test_a126_imagewire() {
  namespace wire = bl::artist126::imagewire;
  namespace codec = bl::artist126::codec;
  namespace image = bl::artist126::image;
  using bl::artist126::settings::Scope;
  using bl::artist126::settings::Store;

  test("Reopening a project keeps compression and size separate for textures with the same filename", [] {
    Store project, reopened;
    CHECK(project.set(Scope::Texture, "a/map.png", "compression", "0"));
    CHECK(project.set(Scope::Texture, "a/map.png", "resolution", "original"));
    CHECK(project.set(Scope::Texture, "a/map.png", "format", "png"));
    CHECK(project.set(Scope::Texture, "b/map.png", "compression", "100"));
    CHECK(project.set(Scope::Texture, "b/map.png", "resolution", "1"));
    CHECK(!project.set(Scope::Texture, "b/map.png", "compression", "101"));
    CHECK(reopened.load(project.save()));
    auto a = wire::preferences(reopened, "a/map.png", wire::role("Roughness Map", true));
    auto b = wire::preferences(reopened, "b/map.png", wire::role("Metallic Map", true));
    auto other = wire::preferences(reopened, "map.png", wire::role("Emission Map", false));
    CHECK(a.role == image::Role::Mask && a.compression == 0);
    CHECK(a.requested == image::Format::PNG && a.preset == image::Preset::Original);
    CHECK(b.role == image::Role::Mask && b.compression == 100);
    CHECK(b.preset == image::Preset::Custom && b.custom_edge == 1);
    CHECK(other.role == image::Role::Color && other.compression == -1);
    CHECK(other.requested == image::Format::Auto && other.preset == image::Preset::Auto);

    Bitmap source;
    source.width = 2;
    source.height = 1;
    source.rgba8 = {1, 2, 3, 255, 4, 5, 6, 255};
    const auto before = source.rgba8;
    const std::vector<uint32_t> pixels{0xff010203, 0xff040506};
    const auto baked = codec::png_output(pixels, 2, 1, false, true, 0);
    CHECK(!baked.bytes.empty() && codec::prepare(source, a).payload.bytes == baked.bytes);
    const auto copy = codec::prepare(source, b);
    CHECK(!copy.payload.bytes.empty() && copy.choice.size.width == 1 && copy.choice.size.height == 1);
    CHECK(source.width == 2 && source.height == 1 && source.rgba8 == before);
  });

  test("Reconnecting to a smaller receiver revokes previous format and size permissions", [] {
    codec::Request request;
    ll125::Offer peer;
    peer.peer = "bridge";
    peer.ready = peer.extended = true;
    peer.features = {{"jpeg", 1}, {"hdr126", 1}, {"exrzip", 1}, {"alpha126", 1}, {"edge8192", 1}};
    CHECK(!wire::receiver(request, peer, "Unity"));
    peer.features["texture126"] = 2;
    CHECK(!wire::receiver(request, peer, "Unity"));
    peer.features["texture126"] = 1;
    CHECK(!wire::receiver(request, peer, "Unknown"));
    CHECK(wire::receiver(request, peer, "Unity"));
    CHECK(request.receiver.destination == image::Destination::Unity && request.receiver.max_edge == 8192);
    CHECK(request.receiver.jpeg && request.receiver.exr && request.exr_zip && request.alpha_supported);
    peer.features = {{"texture126", 1}, {"edge4096", 1}, {"edge8192", 2}, {"jpeg", 2}};
    CHECK(wire::receiver(request, peer, "Unreal"));
    CHECK(request.receiver.destination == image::Destination::Unreal && request.receiver.max_edge == 4096);
    CHECK(!request.receiver.jpeg && !request.receiver.exr && !request.exr_zip && !request.alpha_supported);
    peer.features = {{"texture126", 1}};
    CHECK(wire::receiver(request, peer, "Blender"));
    CHECK(request.receiver.destination == image::Destination::Blender && request.receiver.max_edge == 2048);
    Bitmap source;
    source.width = 2049;
    source.height = 1;
    source.rgba8.assign(2049 * 4, 255);
    request.preset = image::Preset::Original;
    const auto refused = codec::prepare(source, request);
    CHECK(refused.payload.bytes.empty() && !refused.payload.error.empty());
    request.preset = image::Preset::Auto;
    const auto copy = codec::prepare(source, request);
    CHECK(copy.choice.size.width == 2048 && copy.choice.format == image::Format::PNG && !copy.payload.bytes.empty());
    peer.ready = false;
    CHECK(!wire::receiver(request, peer, "Blender"));
  });

  test("JPEG needs explicit consent and cannot discard transparency or material channels", [] {
    Store project;
    ll125::Offer peer;
    peer.ready = peer.extended = true;
    peer.peer = "godot";
    peer.features = {{"texture126", 1}, {"jpeg", 1}};
    Bitmap source;
    source.width = source.height = 1;
    source.rgba8 = {22, 64, 97, 255};
    auto request = wire::preferences(project, "shared.png", wire::role("Base Map", false));
    CHECK(wire::receiver(request, peer, "Godot"));
    CHECK(request.receiver.destination == image::Destination::Godot);
    CHECK(codec::prepare(source, request).choice.format == image::Format::PNG);
    CHECK(project.set(Scope::Texture, "shared.png", "format", "jpeg"));
    request = wire::preferences(project, "shared.png", wire::role("Base Map", false));
    CHECK(wire::receiver(request, peer, "Godot"));
    const auto opaque = codec::prepare(source, request);
    CHECK(opaque.choice.format == image::Format::JPEG && !opaque.payload.bytes.empty());
    request.role = wire::role("Normal Map", true);
    CHECK(request.role == image::Role::Normal && codec::prepare(source, request).payload.bytes.empty());
    request.role = wire::role("Base Map", true);
    CHECK(request.role == image::Role::Packed && codec::prepare(source, request).payload.bytes.empty());
    request.role = image::Role::Color;
    source.rgba8[3] = 254;
    peer.features["alpha126"] = 1;
    CHECK(wire::receiver(request, peer, "Godot"));
    const auto refused = codec::prepare(source, request);
    CHECK(refused.payload.bytes.empty() && !refused.payload.error.empty());
    CHECK(project.set(Scope::Texture, "shared.png", "format", "png"));
    request = wire::preferences(project, "shared.png", request.role);
    CHECK(wire::receiver(request, peer, "Godot"));
    const auto rgba = codec::prepare(source, request);
    CHECK(rgba.payload.bytes.size() > 25 && rgba.payload.bytes[25] == 6);
    peer.features.erase("alpha126");
    CHECK(wire::receiver(request, peer, "Godot"));
    CHECK(codec::prepare(source, request).payload.bytes.empty() && source.rgba8[3] == 254);
  });

  test("A late normal-map conversion error preserves all four previous bake files", [] {
    const auto base = fs::join(test_dir(), "imagewire/scene");
    TextureBakeResult maps;
    maps.size = 2;
    maps.albedo = maps.roughness = maps.metallic = maps.normal = std::vector<uint32_t>(4, 0xff123456u);
    std::string error;
    CHECK(write_baked_textures(maps, base, &error));
    std::map<std::string, std::string> before;
    for (const auto *suffix : {"_albedo.png", "_roughness.png", "_metallic.png", "_normal.png"})
      CHECK(fs::read_file(base + suffix, before[suffix]));
    maps.albedo[0] = maps.roughness[0] = maps.metallic[0] = 0xffabcdefu;
    CHECK(!write_baked_textures(maps, base, &error, {0, 0, 0, 101}));
    CHECK(!error.empty());
    for (const auto &entry : before) {
      std::string after;
      CHECK(fs::read_file(base + entry.first, after) && after == entry.second);
    }
  });

  test("An alpha edit between sampled pixels invalidates the source revision", [] {
    Bitmap b;
    b.width = 4096;
    b.height = 1;
    b.rgba8.assign(4096 * 4, 255);
    Texture texture;
    texture.build(b, true);
    const auto revision = texture.pixel_revision;
    texture.levels[0].px8[1] &= 0x00ffffffu;
    texture.refresh_mip_rows(0, 1);
    CHECK(texture.pixel_revision != revision);
  });
}

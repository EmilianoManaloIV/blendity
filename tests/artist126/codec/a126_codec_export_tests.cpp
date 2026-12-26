// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/scene/export.h"

void test_a126_codec_core();
void test_a126_codec_policy();

void test_a126_codec() {
  test_a126_codec_core();
  test_a126_codec_policy();

  test("Failed metallic and roughness conversion preserves previous glTF and GLB files", [] {
    const auto dir = fs::join(test_dir(), "codec_export");
    fs::make_dirs(dir);
    const auto map = fs::join(dir, "roughness.png");
    const uint32_t pixel = 0xff808080u;
    CHECK(write_png(map, &pixel, 1, 1, 1));
    const auto material = make_material("Rough", Vec3(1.0f));
    material->roughness_map = TextureRef{map, true};
    const auto cube = primitives::cube();
    ExportItem item;
    item.name = "Cube";
    item.mesh = cube.get();
    item.world = Mat4::identity();
    item.materials = {material};
    for (auto format : {ExportFormat::GLB, ExportFormat::GLTF}) {
      const auto path = fs::join(dir, format == ExportFormat::GLB ? "cube.glb" : "cube.gltf");
      auto options = export_defaults(int(format));
      options.texture_compression[map] = 0;
      std::string error, before, after;
      CHECK(export_file(path, {item}, options, &error));
      CHECK(fs::read_file(path, before) && before.find("metallicRoughnessTexture") != std::string::npos);
      options.texture_compression[map] = 101;  // reject the packed texture before opening the destination
      CHECK(!export_file(path, {item}, options, &error));
      CHECK(!error.empty());
      CHECK(fs::read_file(path, after) && before == after);
    }
  });

  test("Bake Textures carries a source compression override to the embedded glTF packed map", [] {
    Editor ed;
    r34_open(ed);
    auto *cube = ed.scene().find_by_name("Cube");
    CHECK(cube && cube->get<MeshRenderer>());
    if (!cube || !cube->get<MeshRenderer>()) return;
    const auto dir = fs::join(test_dir(), "codec_baked");
    fs::make_dirs(dir);
    const auto source = fs::join(dir, "input.png");
    const uint32_t pixel = 0xff404040u;
    CHECK(write_png(source, &pixel, 1, 1, 1));
    auto material = make_material("Bake", Vec3(0.5f));
    material->roughness_map = TextureRef{source, true};
    cube->get<MeshRenderer>()->materials = {material};
    ed.select_object(cube->id);
    auto options = export_defaults(int(ExportFormat::GLTF));
    options.bake_textures = true;
    options.bake_size = 256;
    options.texture_compression[source] = 0;
    const auto path = fs::join(dir, "baked.gltf");
    CHECK(ed.export_model_for_test(options, path) == path);
    // Separate glTF keeps the other maps beside the file. Only the packed map goes in the BIN.
    std::string bin;
    CHECK(fs::read_file(fs::join(dir, "baked.bin"), bin));
    const auto png = bin.find("\x89PNG\r\n\x1a\n");
    CHECK(png != std::string::npos);
    if (png == std::string::npos) return;
    const auto idat = bin.find("IDAT", png);
    // A level zero stream starts with a stored block after the two-byte zlib header.
    CHECK(idat != std::string::npos && idat + 6 < bin.size() && (bin[idat + 6] & 6) == 0);
    CHECK(fs::exists(fs::join(dir, "baked_Cube_roughness.png")));
    CHECK(material->roughness_map.path == source);
  });

  test("Generated export separates a shared grid used as color and data", [] {
    Editor ed;
    r34_open(ed);
    auto *cube = ed.scene().find_by_name("Cube");
    CHECK(cube && cube->get<MeshRenderer>());
    if (!cube || !cube->get<MeshRenderer>()) return;
    auto material = make_material("Grid", Vec3(1.0f));
    material->base_map = TextureRef{"generated:UV Grid", false};
    material->roughness_map = TextureRef{"generated:UV Grid", true};
    cube->get<MeshRenderer>()->materials = {material};
    ed.select_object(cube->id);
    const auto dir = fs::join(test_dir(), "codec_grid");
    const auto path = fs::join(dir, "shared.obj");
    CHECK(ed.export_model_for_test(export_defaults(int(ExportFormat::OBJ)), path) == path);
    std::string color, data;
    CHECK(fs::read_file(fs::join(dir, "Blendity_UV_Grid.png"), color));
    CHECK(fs::read_file(fs::join(dir, "Blendity_UV_Grid_data.png"), data));
    CHECK(color.find("iCCP") != std::string::npos && data.find("iCCP") == std::string::npos);
  });
}

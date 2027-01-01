// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/hub_templates.h"
#include "../src/editor/export_session.h"
#include "../src/image/export_presets.h"
#include "../src/core/project_settings.h"
#include "../src/editor/export_results.h"
#include "../src/image/lightmap_export.h"
#include "../src/image/texture_export.h"

void test_export_results() {
  namespace results = bl::export_results;
  using export_preferences::Fields;

  test("Texture results distinguish the inherited cap, request, encoded PNG and base memory", [] {
    Bitmap source{4, 2, false, std::vector<uint8_t>(32, 255), {}};
    const Fields inherited{"4096", "png", "30"}, overrides{"2", "", "0"};
    const auto copy = image_export::export_texture(source, image_export::Role::Color, {"2", "png", "0"},
                                                  image_export::local_receiver());
    const auto actual = results::texture(copy);
    CHECK(!copy.payload.bytes.empty());
    CHECK(actual.transfer_bytes == copy.payload.bytes.size());
    CHECK(actual.runtime_bytes == 8);
    const auto lines = results::describe(inherited, overrides, actual);
    CHECK(lines.size() == 5);
    if (lines.size() != 5) return;
    CHECK(lines[0] == "Resolution   Inherited 4096   Requested 2   Actual 2 x 1");
    CHECK(lines[1] == "Format   Inherited png   Requested png   Actual PNG");
    CHECK(lines[2] == "Compression   Inherited 30   Requested 0   Actual level 0");
    CHECK(lines[3] == "Transfer payload   " + std::to_string(copy.payload.bytes.size()) + " bytes");
    CHECK(lines[4] == "Estimated runtime memory   8 bytes (RGBA8, base level)");
  });

  test("A refused transfer shows its reason without presenting a requested format as actual", [] {
    const auto copy = image_export::export_texture({}, image_export::Role::Color, {}, {});
    const auto actual = results::texture(copy);
    CHECK(!actual.reason.empty() && actual.reason == copy.payload.error);
    CHECK(actual.fields.format.empty() && !actual.transfer_bytes && !actual.runtime_bytes);
    const auto lines = results::describe({}, {"original", "exr", ""}, actual);
    CHECK(lines.size() == 6);
    if (lines.size() != 6) return;
    CHECK(lines[1].find("Requested exr   Actual unknown") != std::string::npos);
    CHECK(lines[3].find(actual.reason) != std::string::npos);
    CHECK(lines[4] == "Transfer payload   unknown");
    CHECK(lines[5] == "Estimated runtime memory   unknown");
    CHECK(results::describe({}, {}, {}).size() == 5);
  });

  test("Lightmap results account for mask memory separately from the atlas payload", [] {
    ll125::AtlasPage page;
    page.width = page.height = 1;
    page.color = {2, 1, 0};
    page.flags = ll125::AtlasMask;
    page.lights[0] = 1;
    page.mask = {1, 1, 1, 1};
    const auto copy = image_export::export_lightmap(page, {}, {});
    auto actual = results::lightmap(copy, page, {});
    CHECK(!copy.atlas.empty() && actual.transfer_bytes == copy.atlas.size());
    CHECK(actual.runtime_bytes == 32 && actual.runtime_basis == "RGBA32F, base level");
    CHECK(actual.fields.format == "BAP1 linear HDR" && actual.fields.compression == "uncompressed");
    actual.reason = "The receiver requires a linear HDR atlas.";
    const auto lines = results::describe({}, {"", "exr", ""}, actual);
    CHECK(lines.size() == 6);
    if (lines.size() != 6) return;
    CHECK(lines[1].find("Requested exr   Actual BAP1 linear HDR") != std::string::npos);
    CHECK(lines[3].find(actual.reason) != std::string::npos);
  });

  test("Inherit clears only the clicked Quest override and follows future shared edits", [] {
    export_preferences::Asset asset;
    asset.shared.texture = {"4096", "png", "4"};
    auto &quest = asset.platforms["quest"];
    quest.texture = {"1024", "png", "0"};
    quest.lightmap.resolution = "512";
    ui::Context u;
    u.record_buttons = true;
    Image image;
    image.resize(640, 480);
    double now = 0;
    auto frame = [&](Recti button, bool press, bool release) {
      u.in = {};
      u.in.mx = button.x + 5;
      u.in.my = button.y + 5;
      u.in.down[0] = u.in.pressed[0] = press;
      u.in.released[0] = release;
      u.begin_frame(&image, now += 0.02);
      ui::Layout layout{{0, 0, 640, 480}};
      const bool changed = results::draw(u, layout, "Texture", asset.shared.texture, quest.texture);
      u.end_frame();
      return changed;
    };
    auto click = [&](const char *name) {
      const auto it = u.button_rects.find(name);
      CHECK(it != u.button_rects.end());
      if (it == u.button_rects.end()) return false;
      const auto rect = it->second;
      CHECK(!frame(rect, true, false));
      return frame(rect, false, true);
    };
    CHECK(!frame({}, false, false));
    CHECK(click("Inherit resolution"));
    CHECK(quest.texture.resolution.empty() && quest.texture.format == "png" && quest.texture.compression == "0");
    CHECK(!click("Inherit resolution"));
    asset.shared.texture = {"2048", "jpeg", "80"};
    const project_settings::Store project;
    auto resolved = export_preferences::resolve({}, project, {}, asset, "quest");
    CHECK(resolved.texture.resolution == "2048" && resolved.texture.format == "png");
    CHECK(resolved.texture.compression == "0");
    CHECK(click("Inherit format"));
    CHECK(click("Inherit compression"));
    resolved = export_preferences::resolve({}, project, {}, asset, "quest");
    CHECK(resolved.texture.format == "jpeg" && resolved.texture.compression == "80");
    CHECK(resolved.lightmap.resolution == "512");
  });

  test("A new Quest project sends its override and returns to it after switching to Android", [] {
    const auto dir = fs::join(test_dir(), "export-results-quest");
    auto preset = hub_templates::defaults(hub_templates::templates[1]);
    preset.target_platform = "quest";
    std::string error;
    CHECK(hub_templates::create(dir, preset, true, error) == hub_templates::Result::Created);
    export_session::Session session;
    CHECK(session.project.read(dir));
    const auto rows = link127::report([](const char *, int) { return true; }, false);
    const Bitmap source{8, 4, false, std::vector<uint8_t>(128, 255), {}};
    export_preferences::Asset asset;
    asset.platforms["quest"].texture.resolution = "4";
    auto outgoing = [&] {
      const auto output = export_session::target(session, "Unity", asset, rows);
      return results::texture(export_session::encode(source, image_export::Role::Color, output));
    };
    CHECK(outgoing().fields.resolution == "4 x 2");
    CHECK(session.project.set("target_platform", "android"));
    const auto proposal = export_presets::propose("Unity", session.project.get("target_platform"), rows);
    CHECK(proposal.summary.find("Android") != std::string::npos);
    CHECK(proposal.summary.find("1024") != std::string::npos);
    CHECK(export_session::target(session, "Unity", asset, rows).fields.resolution == "1024");
    CHECK(outgoing().fields.resolution == "8 x 4");
    CHECK(session.project.set("target_platform", "standalone_vr"));
    CHECK(export_session::target(session, "Unity", asset, rows).fields.resolution == "2048");
    CHECK(session.project.set("target_platform", "quest"));
    CHECK(session.project.write(dir) && session.project.read(dir));
    CHECK(outgoing().fields.resolution == "4 x 2");
  });

  test("A refused JPEG supersedes the queued PNG only for its own destination and revision", [] {
    const Bitmap source{1, 1, false, {10, 20, 30, 255}, {}};
    auto receiver = image_export::local_receiver();
    const auto png = results::texture(image_export::export_texture(source, image_export::Role::Color, {}, receiver));
    results::Delivery first{1, {}, false}, second{1, {}, false};
    first.record(1, png);
    second.record(1, png);
    CHECK(!first.queued && !second.queued);
    first.sent(1);
    second.sent(1);
    CHECK(first.queued && second.queued);
    receiver.jpeg = false;
    const auto refusal = results::texture(image_export::export_texture(
        source, image_export::Role::Color, {"", "jpeg", ""}, receiver));
    first = {2, {}, false};
    first.record(2, refusal);
    first.record(1, png);
    first.sent(1);
    CHECK(!first.queued && !first.actual.reason.empty() && !first.actual.transfer_bytes);
    CHECK(second.queued && second.actual.fields.format == "PNG");
  });

  test("A measured zero is distinct from missing import evidence on either byte count", [] {
    results::Result readback;
    readback.transfer_bytes = 0;
    const Fields inherited{"4096", "png", "40"}, overrides{"", "", "0"};
    auto lines = results::describe(inherited, overrides, readback);
    CHECK(lines.size() == 5);
    if (lines.size() != 5) return;
    CHECK(lines[2] == "Compression   Inherited 40   Requested 0   Actual unknown");
    CHECK(lines[3] == "Transfer payload   0 bytes");
    CHECK(lines[4] == "Estimated runtime memory   unknown");
    readback.transfer_bytes.reset();
    readback.runtime_bytes = 0;
    lines = results::describe(inherited, overrides, readback);
    CHECK(lines.size() == 5);
    if (lines.size() != 5) return;
    CHECK(lines[3] == "Transfer payload   unknown");
    CHECK(lines[4] == "Estimated runtime memory   0 bytes");
  });
}

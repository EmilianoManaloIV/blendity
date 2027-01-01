// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/texture/smart_material.h"
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <random>
#include "../src/core/json.h"
#include "../src/core/net_server.h"
#include "../src/editor/livelink.h"
#include "../src/editor/ll125/ll125_session.h"
#include "../src/editor/export_session.h"
#include "../src/editor/export_results.h"
#include "../src/image/import_overrides.h"

void test_export_session() {
  namespace session = bl::export_session;

  test("Project export categories inherit, reset and respect platform overrides", [] {
    session::Session state;
    state.global.texture.format = "png";
    const auto rows = link127::report([](const char *, int) { return true; }, false);
    CHECK(state.project.load({}));
    CHECK(state.project.set("texture_resolution", "128"));
    CHECK(state.project.set("normal_resolution", "64"));
    CHECK(state.project.set("material_resolution", "32"));
    CHECK(state.project.set("animation_format", "glb"));
    CHECK(state.project.set("mesh_format", "usda"));
    CHECK(state.project.set("render_format", "hdr"));
    CHECK(!state.project.set("animation_format", "obj"));
    CHECK(state.project.load(state.project.save()));
    CHECK(state.project.get("animation_format") == "glb");
    CHECK(state.project.get("mesh_format") == "usda");
    CHECK(state.project.get("render_format") == "hdr");
    using image_export::Role;
    export_preferences::Asset asset;
    asset.platforms["quest"].texture.resolution = "16";
    auto edge = [&](Role role) { return session::target(state, "Unity", asset, rows, {}, role).fields.resolution; };
    CHECK(edge(Role::Normal) == "64" && edge(Role::Packed) == "32" && edge(Role::Color) == "128");
    state.engines["Unity"].texture.resolution = "8";
    CHECK(edge(Role::Normal) == "8");
    CHECK(state.project.set("target_platform", "quest") && edge(Role::Normal) == "16");
    CHECK(state.project.reset("target_platform"));
    state.engines.clear();
    CHECK(state.project.reset("normal_resolution") && edge(Role::Normal) == "128");
  });

  test("Manual texture sets respect category size and ask before JPEG loss", [] {
    ProceduralTexture surface;
    surface.name = "Sized";
    surface.surface = true;
    surface.width = surface.height = 64;
    surface.add("Fill");
    TextureSetOptions options;
    options.color = {"32", "jpeg", "90"};
    options.normal = {"16", "png", "0"};
    options.material = {"8", "png", "auto"};
    std::vector<std::string> files;
    std::string error;
    const auto folder = fs::join(test_dir(), "project-export-textures");
    fs::make_dirs(folder);
    const auto albedo = fs::join(folder, "Sized_Albedo.jpg");
    CHECK(fs::write_file(albedo, "previous"));
    CHECK(!export_texture_set(surface, "unity", folder, files, &error, options));
    std::string bytes;
    CHECK(fs::read_file(albedo, bytes) && bytes == "previous");
    options.allow_jpeg = true;
    CHECK(export_texture_set(surface, "unity", folder, files, &error, options));
    CHECK(fs::read_file(albedo, bytes) && bytes.size() > 2 && uint8_t(bytes[0]) == 255 && uint8_t(bytes[1]) == 216);
    Bitmap pixels;
    CHECK(load_image(fs::join(folder, "Sized_Normal.png"), pixels, error) && pixels.width == 16);
    CHECK(load_image(fs::join(folder, "Sized_MetallicSmoothness.png"), pixels, error) && pixels.width == 8);
  });

  test("Saved Hub profiles govern the outgoing texture after reload and reset", [] {
    struct RestorePreferences {
      std::string previous;
      RestorePreferences() {
        if (const auto *env = std::getenv("BLENDITY_PREFS_DIR")) previous = env;
      }
      ~RestorePreferences() { set_env("BLENDITY_PREFS_DIR", previous); }
    } restore;
    const auto root = fs::join(test_dir(), "export-session-profiles");
    set_env("BLENDITY_PREFS_DIR", root);
    const auto global_dir = fs::join(root, "Hub/Global");
    const auto unity_dir = fs::join(root, "Hub/Unity");
    CHECK(fs::make_dirs(global_dir) && fs::make_dirs(unity_dir));
    project_settings::Store global, unity, project;
    CHECK(global.set("texture_format", "png"));
    CHECK(global.set("texture_resolution", "16"));
    CHECK(global.set("lightmap_format", "exr"));
    CHECK(unity.set("texture_resolution", "4"));
    CHECK(project.set("texture_resolution", "8"));
    CHECK(project.set("texture_compression", "0"));
    const auto global_file = fs::join(global_dir, "Blendity.settings");
    const auto unity_file = fs::join(unity_dir, "Blendity.settings");
    CHECK(fs::write_file(global_file, global.save()));
    CHECK(fs::write_file(unity_file, unity.save()));

    session::Session state;
    CHECK(session::load(state, project.save()));
    const auto rows = link127::report([](const char *, int) { return true; }, false);
    const auto output = session::target(state, "Unity 6", {}, rows);
    CHECK(output.fields.format == "png" && output.fields.compression == "0");
    CHECK(session::effective(state, "Unity 6", {}, rows).lightmap.format == "exr");
    CHECK(session::target(state, "Godot", {}, rows).fields.resolution == "8");
    const Bitmap source{16, 8, false, std::vector<uint8_t>(512, 255), {}};
    const auto copy = session::encode(source, image_export::Role::Color, output);
    Bitmap decoded;
    std::string error;
    CHECK(decode_image_own(copy.payload.bytes, decoded, error));
    CHECK(decoded.width == 4 && decoded.height == 2);

    CHECK(unity.reset("texture_resolution"));
    CHECK(fs::write_file(unity_file, unity.save()));
    CHECK(session::load(state, project.save()));
    CHECK(session::target(state, "Unity", {}, rows).fields.resolution == "8");
    CHECK(project.reset("texture_resolution"));
    CHECK(session::load(state, project.save()));
    CHECK(session::target(state, "Unity", {}, rows).fields.resolution == "16");

    CHECK(fs::write_file(unity_file, "damaged"));
    CHECK(!session::load(state, {}));
    CHECK(state.project.get("texture_compression") == "0");
    std::string bytes;
    CHECK(fs::read_file(unity_file, bytes) && bytes == "damaged");
    const auto second = fs::join(test_dir(), "export-session-empty-user");
    set_env("BLENDITY_PREFS_DIR", second);
    CHECK(session::load(state, {}));
    CHECK(session::target(state, "Unity", {}, rows).fields.format.empty());
    CHECK(!fs::exists(second));
  });

  test("Reload Profiles replaces cached Hub settings without restarting Live Link", [] {
    struct RestoreRoot {
      std::string previous;
      RestoreRoot() {
        if (const auto *env = std::getenv("BLENDITY_PREFS_DIR")) previous = env;
      }
      ~RestoreRoot() { set_env("BLENDITY_PREFS_DIR", previous); }
    } restore;
    const auto root = fs::join(test_dir(), "export-session-live-reload");
    set_env("BLENDITY_PREFS_DIR", root);
    const auto folder = fs::join(root, "Hub/Unity");
    const auto file = fs::join(folder, "Blendity.settings");
    project_settings::Store profile;
    CHECK(fs::make_dirs(folder));
    CHECK(profile.set("texture_resolution", "512"));
    CHECK(fs::write_file(file, profile.save()));
    Editor ed;
    ed.init_headless(1280, 800);
    ed.record_buttons_for_test(true);
    ed.command("window Live Link");
    const bool started = ed.livelink_start(0);
    CHECK(started);
    if (!started) return;
    ed.step_frame_headless();
    auto *link = ed.livelink_for_test();
    const int port = link->port();
    uint64_t revision = 0;
    auto resolution = [&]() -> std::string {
      const auto *loaded = link->texture_settings_for_test(revision);
      if (!loaded) return "held";
      const auto it = loaded->engines.find("Unity");
      return it == loaded->engines.end() ? "missing" : it->second.texture.resolution;
    };
    CHECK(resolution() == "512");
    const auto first = revision;
    CHECK(profile.set("texture_resolution", "1024"));
    CHECK(fs::write_file(file, profile.save()));
    ed.step_frame_headless();
    CHECK(resolution() == "512" && revision == first);
    Recti button{};
    CHECK(ed.button_rect_for_test("livelink:reload-profiles", button));
    if (!button.empty()) r34_click(ed, button.x + button.w / 2, button.y + button.h / 2);
    CHECK(resolution() == "1024" && revision > first);
    if (const auto *loaded = link->texture_settings_for_test(revision)) {
      const auto rows = link127::report([](const char *, int) { return true; }, false);
      CHECK(session::target(*loaded, "Unity 6", {}, rows).fields.resolution == "1024");
    }
    const auto second = revision;
    CHECK(profile.reset("texture_resolution"));
    CHECK(fs::write_file(file, profile.save()));
    ed.command("livelink reload-profiles");
    CHECK(resolution().empty() && revision > second);
    const auto before_damage = revision;
    CHECK(fs::write_file(file, "damaged"));
    ed.command("livelink reload-profiles");
    CHECK(resolution() == "held" && revision > before_damage);
    const auto blocked = revision;
    CHECK(profile.set("texture_resolution", "256"));
    CHECK(fs::write_file(file, profile.save()));
    ed.command("livelink reload-profiles");
    ed.step_frame_headless();
    CHECK(resolution() == "256" && revision > blocked);
    CHECK(ed.livelink_for_test() == link && link->running() && link->port() == port);
    ed.livelink_stop();
  });

  test("Quest ceiling settings survive project reload and govern the encoded copy", [] {
    artist126::settings::Store settings;
    constexpr auto scope = artist126::settings::Scope::Texture;
    const std::string path = "Materials/Ceiling.png";
    const auto quest = session::texture_id(path, "quest");
    CHECK(settings.set(scope, path, "format", "png"));
    CHECK(settings.set(scope, path, "compression", "0"));
    CHECK(settings.set(scope, quest, "resolution", "4"));
    session::Session state;
    CHECK(state.project.set("target_platform", "quest"));
    CHECK(state.project.set("texture_resolution", "16"));
    CHECK(state.project.replace_legacy(settings.save()));
    artist126::settings::Store reopened;
    CHECK(reopened.load(state.project.legacy_payload()));
    state.global.texture.format = "exr";
    state.engines["Unity"].texture = {"8", "jpeg", "90"};
    const auto rows = link127::report([](const char *, int) { return true; }, false);
    const auto asset = session::asset_settings(reopened, path, "quest");
    const auto output = session::target(state, "Unity 6", asset, rows);
    CHECK(output.fields.resolution == "4" && output.fields.format == "png" && output.fields.compression == "0");
    CHECK(session::effective(state, "Unity 6", asset, rows).lightmap.resolution == "1024");

    const Bitmap source{8, 4, false, std::vector<uint8_t>(128, 255), {}};
    const auto copy = session::encode(source, image_export::Role::Color, output);
    Bitmap decoded;
    std::string error;
    CHECK(decode_image_own(copy.payload.bytes, decoded, error));
    CHECK(decoded.width == 4 && decoded.height == 2);
    const auto result = export_results::texture(copy);
    CHECK(result.fields.resolution == "4 x 2" && result.fields.format == "PNG");
    const auto preview = session::encode(source, image_export::Role::Color, output, 2);
    CHECK(decode_image_own(preview.payload.bytes, decoded, error));
    CHECK(decoded.width == 2 && decoded.height == 1);
    CHECK(state.project.set("target_platform", "desktop"));
    CHECK(session::target(state, "Unity 6", asset, rows).fields.resolution == "8");
    CHECK(session::target(state, "Godot", asset, rows).fields.resolution == "16");
  });

  test("Unapproved JPEG and disconnected receivers cannot replace the last copy", [] {
    session::Session state;
    state.global.texture.format = "jpeg";
    const Bitmap source{2, 2, false, std::vector<uint8_t>(16, 255), {}};
    const auto rows = link127::report([](const char *, int) { return true; }, false);
    const auto output = session::target(state, "Unity", {}, rows);
    const auto denied = session::encode(source, image_export::Role::Color, output);
    CHECK(denied.payload.bytes.empty() && denied.decision.loss.precision);
    CHECK(!export_results::texture(denied).reason.empty());
    const auto accepted = session::encode(source, image_export::Role::Color, output, 0, denied.decision.loss);
    CHECK(!accepted.payload.bytes.empty());
    const auto preview = session::encode(source, image_export::Role::Color, output, 1, denied.decision.loss);
    CHECK(preview.payload.bytes.empty() && preview.decision.loss.precision);
    const auto offline = session::target(state, "Unity", {}, {});
    CHECK(session::encode(source, image_export::Role::Color, offline).payload.bytes.empty());
    CHECK(offline.import_mode.empty());
  });

  test("A paired texture worker sends only the JPEG approved for this revision", [] {
    namespace disk = std::filesystem;
    const auto root = disk::temp_directory_path() / ("blendity-jpeg-" + std::to_string(std::random_device{}()));
    if (!disk::create_directory(root)) { CHECK(false); return; }
    const auto project = root / "project";
    const std::string scene(32, 'a');
    disk::create_directories(project / ".git");
    disk::create_directory(project / "room.ll125");
    std::ofstream(project / "room") << "scene";
    std::ofstream(project / ".git/HEAD") << "ref: refs/heads/main\n";
    std::ofstream(project / "room.ll125/identity") << scene;
    Editor editor;
    editor.init_headless(640, 400);
    const auto file = (root / "ceiling.png").u8string();
    struct Cleanup {
      disk::path root;
      std::string file, prefs;
      ~Cleanup() {
        set_env("BLENDITY_PREFS_DIR", prefs);
        texture_cache_forget(file);
        texture_cache_forget((root / "bright.hdr").u8string());
        disk::remove_all(root);
      }
    } cleanup{root, file, std::getenv("BLENDITY_PREFS_DIR") ? std::getenv("BLENDITY_PREFS_DIR") : ""};
    set_env("BLENDITY_PREFS_DIR", root.u8string());
    std::vector<uint32_t> rgba(64 * 64, 0xff406090u);
    CHECK(write_png(file, rgba.data(), 64, 64, 64));
    editor.command("create Cube");
    auto *cube = editor.active_object_for_test();
    CHECK(cube && cube->mesh_renderer());
    if (!cube || !cube->mesh_renderer()) return;
    auto &material = cube->mesh_renderer()->main_material();
    material.base_map = TextureRef{file, false};
    material.touch();

    livelink::Link link;
    CHECK(link.start(0));
    link.revision_context((root / "state").u8string(), project.u8string(), (project / "room").u8string(), scene, 1);
    const auto code = link.enable_pairing();
    CHECK(!code.empty());
    artist126::settings::Store settings;
    const auto scope = artist126::settings::Scope::Texture;
    CHECK(settings.set(scope, file, "format", "jpeg"));
    link.texture_settings(settings, 1, true);
    net::LineClient client;
    CHECK(client.connect(link.port()));
    JsonWriter hello;
    hello.obj().key("t").str("client").key("app").str("Unity")
        .key("ll125").str("1|jpeg-peer|ready|texture126=1,jpeg=1,alpha126=1,auto127=1,enforce127=1")
        .key("pair126").str(code).end();
    CHECK(client.send(hello.out));
    double now = 0;
    int received = 0;
    std::string expected_mode = "automatic", expected_format = "jpeg";
    bool bright = false, allow_preview = false;
    int previews = 0;
    std::string preview_session, preview_revision;
    auto tick = [&] {
      link.tick(editor.scene(), false, now += 0.1, nullptr, 1, scene);
      link.wait_meshes_for_test();
      std::string line, bytes;
      while (client.read(line, bytes, 10)) {
        JsonParser parser{line.data(), line.data() + line.size()};
        const auto message = parser.value();
        if (message["t"].str != "texture") continue;
        CHECK(message["format"].str == expected_format);
        Bitmap decoded;
        std::string error;
        CHECK(decode_image_own(bytes, decoded, error));
        CHECK(message["width"].integer() == decoded.width && message["height"].integer() == decoded.height);
        const auto &revision = message["revision126"];
        CHECK(!revision["revision"].str.empty() && !message["session"].str.empty());
        // The simulated 100 ms frames reduce the balanced preview edge from 256 to 32.
        // Only the final carries import policy and completes this settings revision.
        if (revision["op"].str == "preview") {
          CHECK(allow_preview && preview_revision.empty());
          CHECK(decoded.width == 32 && decoded.height == 32);
          CHECK(message["import_mode"].type == Json::Null);
          preview_session = message["session"].str;
          preview_revision = revision["revision"].str;
          ++previews;
          continue;
        }
        CHECK(revision["op"].str == "final");
        if (revision["op"].str != "final") continue;
        if (!preview_revision.empty()) {
          CHECK(message["session"].str == preview_session && revision["revision"].str == preview_revision);
          preview_revision.clear();
        }
        ++received;
        CHECK(message["import_mode"].str == expected_mode);
        if (expected_mode.empty()) CHECK(message["import_mode"].type == Json::Null);
        CHECK(decoded.width == 64 && decoded.height == 64);
        if (bright) CHECK(decoded.rgba8.size() == 64 * 64 * 4 && decoded.rgba8.front() == 255);
      }
    };
    auto prompt = [&] {
      for (int i = 0; i < 100 && !link.texture_prompt(); ++i) tick();
      return link.texture_prompt();
    };
    auto first = prompt();
    CHECK(first && first->warning.find("JPEG") != std::string::npos && received == 0);
    if (!first) return;
    std::string inspected = file;
    auto shown = [&](uint64_t revision, const std::string &part) {
      for (const auto &line : link.texture_results(inspected, false, revision))
        if (line.find(part) != std::string::npos) return true;
      return false;
    };
    CHECK(shown(1, "Fallback or refusal"));
    CHECK(!shown(1, "Actual JPEG"));
    CHECK(link.texture_answer(first->id, false));
    CHECK(!link.texture_answer(first->id, true));
    tick();
    CHECK(received == 0);
    CHECK(settings.set(scope, file, "compression", "90"));
    link.texture_settings(settings, 2, true);
    auto stale = prompt();
    CHECK(stale && stale->id != first->id);
    if (!stale) return;
    CHECK(link.texture_answer(stale->id, true));
    CHECK(settings.set(scope, file, "compression", "100"));
    link.texture_settings(settings, 3, true);
    auto current = prompt();
    CHECK(current && current->id != stale->id && received == 0);
    if (!current) return;
    CHECK(!link.texture_answer(stale->id, true));
    CHECK(link.texture_answer(current->id, true));
    CHECK(!link.texture_answer(current->id, true));
    // Invalidate the accepted pixels before the worker resumes, even inside the paint throttle.
    auto live = resolve_texture_ref(material.base_map);
    CHECK(live && !live->levels.empty() && !live->levels.front().px8.empty());
    if (!live || live->levels.empty() || live->levels.front().px8.empty()) return;
    auto &paint = const_cast<Texture &>(*live);
    paint.levels.front().px8[0] ^= 1;
    ++paint.pixel_revision;
    auto painted = prompt();
    CHECK(painted && painted->id != current->id && received == 0);
    if (!painted) return;
    CHECK(link.texture_answer(painted->id, true));
    for (int i = 0; i < 100 && !received; ++i) tick();
    CHECK(received == 1);

    // Results are scoped to the active revision and binding. Check before either changes.
    CHECK(shown(3, "Actual JPEG"));
    CHECK(shown(3, "Queued for transport"));
    CHECK(!shown(3, "Fallback or refusal"));
    CHECK(!shown(2, "Actual JPEG"));

    // Keep the same pixels. Only settings and the peer's offer change.
    expected_format = "png";
    auto expect_copy = [&](const char *mode) {
      expected_mode = mode;
      allow_preview = !bright && expected_mode != "export_only";
      const auto before = received;
      for (int i = 0; i < 100 && received == before; ++i) tick();
      allow_preview = false;
      CHECK(received == before + 1);
      CHECK(preview_revision.empty());
    };
    CHECK(settings.set(scope, file, "format", "png"));
    CHECK(settings.set(scope, file, "import_mode", "enforce"));
    CHECK(link.texture_settings(settings, 4, true, settings.save()));
    expect_copy("enforce");
    CHECK(settings.set(scope, file, "import_mode", "export_only"));
    CHECK(link.texture_settings(settings, 5, true, settings.save()));
    expect_copy("export_only");
    CHECK(settings.reset(scope, file, "import_mode"));
    CHECK(settings.set(artist126::settings::Scope::Project, "", "import_mode", "enforce"));
    CHECK(link.texture_settings(settings, 6, true, settings.save()));
    expect_copy("enforce");
    client.close();
    for (int i = 0; i < 100 && !link.sessions().status().empty(); ++i)
      link.tick(editor.scene(), false, now += 0.1, nullptr, 1, scene);
    CHECK(client.connect(link.port()));
    JsonWriter reconnect;
    reconnect.obj().key("t").str("client").key("app").str("Unity").key("png126").boolean(true)
        .key("ll125").str("1|jpeg-peer|ready|texture126=1,alpha126=1,auto127=1")
        .key("pair126").str(code).end();
    CHECK(client.send(reconnect.out));
    expect_copy("");
    CHECK(settings.set(artist126::settings::Scope::Project, "", "import_mode", "automatic"));
    CHECK(link.texture_settings(settings, 7, true, settings.save()));
    expect_copy("automatic");
    CHECK(previews > 0);
    CHECK(shown(7, "Actual PNG") && !shown(7, "Actual JPEG"));

    // A single-owner HDR source on the PNG-only peer needs a decision, not an EXR permission.
    inspected = (root / "bright.hdr").u8string();
    const std::vector<float> rgb(64 * 64 * 3, 4.0f);
    CHECK(write_hdr(inspected, rgb.data(), 64, 64));
    material.base_map = TextureRef{inspected, false};
    material.touch();
    bright = true;
    const int previous = received;
    CHECK(settings.set(scope, inspected, "format", "png"));
    CHECK(link.texture_settings(settings, 8, true, settings.save()));
    auto hdr = prompt();
    CHECK(hdr && hdr->warning.find("HDR") != std::string::npos &&
          hdr->warning.find("8-bit precision") != std::string::npos);
    if (!hdr) return;
    CHECK(shown(8, "HDR values") && !shown(8, "Actual PNG"));
    CHECK(link.texture_answer(hdr->id, false));
    tick();
    CHECK(received == previous && !link.texture_prompt());

    CHECK(settings.set(scope, inspected, "compression", "25"));
    CHECK(link.texture_settings(settings, 9, true, settings.save()));
    auto approved = prompt();
    CHECK(approved && approved->id != hdr->id && received == previous);
    if (!approved) return;
    CHECK(link.texture_answer(approved->id, true));
    expect_copy("automatic");
    CHECK(shown(9, "Actual PNG") && shown(9, "Queued for transport"));
    CHECK(!shown(9, "Fallback or refusal"));

    CHECK(settings.reset(scope, inspected, "compression"));
    CHECK(settings.set(scope, inspected, "format", "auto"));
    CHECK(link.texture_settings(settings, 10, true, settings.save()));
    for (int i = 0; i < 20 && !shown(10, "ZIP FLOAT EXR"); ++i) tick();
    CHECK(shown(10, "ZIP FLOAT EXR") && !shown(10, "Actual PNG"));
    CHECK(!link.texture_prompt() && received == previous + 1);

    // Two channels sharing the same source have no single revision owner.
    material.emission_map = material.base_map;
    material.touch();
    CHECK(settings.set(scope, inspected, "format", "png"));
    CHECK(link.texture_settings(settings, 11, true, settings.save()));
    for (int i = 0; i < 20 && !shown(11, "Shared maps"); ++i) tick();
    CHECK(shown(11, "Shared maps") && !link.texture_prompt() && received == previous + 1);
  });

  test("Platform import overrides survive reload and reset back to the shared image and project", [] {
    using artist126::settings::Scope;
    artist126::settings::Store settings;
    const std::string path = "Maps/Stone.png";
    const auto quest = session::texture_id(path, "quest");
    CHECK(settings.set(Scope::Project, "", "import_mode", "enforce"));
    CHECK(settings.set(Scope::Texture, path, "import_mode", "export_only"));
    CHECK(settings.set(Scope::Texture, quest, "import_mode", "automatic"));
    CHECK(!settings.set(Scope::Texture, quest, "import_mode", "auto"));
    session::Session state;
    CHECK(state.project.set("target_platform", "quest"));
    CHECK(state.project.replace_legacy(settings.save()));
    artist126::settings::Store loaded;
    CHECK(loaded.load(state.project.legacy_payload()));
    const auto rows = link127::report([](const char *, int) { return true; }, false);
    auto mode = [&](const char *platform) {
      return session::target(state, "Unity", {}, rows, session::asset_import_mode(loaded, path, platform)).import_mode;
    };
    CHECK(mode("quest") == "automatic" && mode("desktop") == "export_only");
    CHECK(loaded.reset(Scope::Texture, quest, "import_mode"));
    CHECK(mode("quest") == "export_only");
    CHECK(loaded.reset(Scope::Texture, path, "import_mode"));
    CHECK(mode("quest") == "enforce");
    CHECK(state.project.replace_legacy(loaded.save()));
    CHECK(state.project.get("target_platform") == "quest" && state.project.get("import_mode") == "enforce");
  });

  test("Automatic import keeps manual fields and export only requests no import", [] {
    session::Session state;
    const auto rows = link127::report([](const char *, int) { return true; }, false);
    const auto output = session::target(state, "Unity", {}, rows);
    CHECK(output.import_mode == "automatic");
    import_overrides::Snapshot snapshot;
    snapshot.managed = true;
    snapshot.current.resolution = "512";
    snapshot.last_applied.resolution = "1024";
    const auto plan = import_overrides::plan(state.project, output.import_mode, rows, snapshot, {"2048", "", ""});
    CHECK(plan.writes.resolution.empty() && plan.manual.resolution == "512");
    // A capable receiver must distinguish export only from legacy implicit application.
    CHECK(session::target(state, "Unity", {}, rows, "export_only").import_mode == "export_only");
    CHECK(state.project.set("import_mode", "export_only"));
    for (const char *capability : {"auto127", "enforce127", "legacy"}) {
      const auto peer = link127::report([&](std::string_view key, int) {
        return key == "texture126" || key == capability;
      }, true);
      const auto output = session::target(state, "Godot", {}, peer);
      CHECK(output.import_mode == (std::string_view(capability) == "legacy" ? "" : "export_only"));
    }
  });
}

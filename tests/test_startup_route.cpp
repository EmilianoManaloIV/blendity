// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/app/startup_route.h"

void tests_startup_route() {
  using namespace bl::startup;
  const auto unexpected = [](const Request &) -> Result {
    CHECK(false);
    return {Action::Error, {}, {}};
  };

  test("1467: ordinary launch opens Projects and cancellation leaves no editor arguments", [&] {
    const auto cancel = [](const Request &r) -> Result {
      CHECK(r.project.empty() && r.scene.empty());
      return {};
    };
    std::vector<std::string> out{"old project"};
    CHECK(route({"Blendity"}, cancel, unexpected, out) == Action::Cancel);
    CHECK(out.empty());
    CHECK(route({"Blendity", "--libs", "--layout", "not.scene"}, cancel, unexpected, out) == Action::Cancel);
    CHECK(out.empty());
  });

  test("1467: Projects can replace stale hints without a second picker or a second scene", [&] {
    const auto select = [](const Request &r) -> Result {
      CHECK(r.project == "old" && r.scene == "lost.scene" && r.scale == 1.5f);
      return {Action::Open, test_dir(), {}};
    };
    std::vector<std::string> out;
    CHECK(route({"Blendity", "--project", "old", "lost.scene", "--project-home", "--scale", "1.5"},
                select, unexpected, out) == Action::Open);
    CHECK(out == std::vector<std::string>({"Blendity", "--scale", "1.5", "--project", test_dir()}));
  });

  test("1467: a file association resolves once and an external editor ends this launch", [&] {
    const auto external = [](const Request &r) -> Result {
      CHECK(r.project == "Room.PROJECT" && r.scene.empty());
      return {Action::Handled, {}, {}};
    };
    const auto open = [](const Request &r) -> Result {
      CHECK(r.project.empty() && r.scene == "Room.SCENE");
      return {Action::Open, test_dir(), fs::join(test_dir(), "resolved.scene")};
    };
    std::vector<std::string> out;
    CHECK(route({"Blendity", "Room.PROJECT"}, unexpected, external, out) == Action::Handled);
    CHECK(out.empty());
    const auto scene = fs::join(test_dir(), "resolved.scene");
    CHECK(fs::write_file(scene, "unchanged"));
    CHECK(route({"Blendity", "--no-libs", "Room.SCENE"}, unexpected, open, out) == Action::Open);
    CHECK(out == std::vector<std::string>({"Blendity", "--project", test_dir(), "--scene", scene}));
    std::string bytes;
    CHECK(fs::read_file(scene, bytes) && bytes == "unchanged");
  });

  test("1467: incomplete, duplicate and vanished targets cannot start a default project", [&] {
    std::vector<std::string> out;
    CHECK(route({"Blendity", "--project"}, unexpected, unexpected, out) == Action::Error);
    CHECK(route({"Blendity", "--scene", "--layout"}, unexpected, unexpected, out) == Action::Error);
    CHECK(route({"Blendity", "--scene", "a.scene", "b.scene"}, unexpected, unexpected, out) == Action::Error);
    const auto stale = [](const Request &r) -> Result { return {Action::Open, r.project, r.scene}; };
    const auto missing = test_run_dir(test_dir(), test_run_stamp(), 1467);
    CHECK(route({"Blendity", "--project", missing}, unexpected, stale, out) == Action::Error);
    CHECK(!fs::exists(missing));
    CHECK(route({"Blendity", "--project", test_dir(), "--scene", fs::join(missing, "a.scene")},
                unexpected, stale, out) == Action::Error);
    CHECK(out.empty());
  });

  test("1467: a failed reopen clears the previous project, layout and scene", [&] {
    const auto open = [](const Request &r) -> Result {
      CHECK(r.scale == 1.25f);
      return {Action::Open, r.project, r.scene};
    };
    const auto fail = [](const Request &) -> Result { return {Action::Error, test_dir(), {}}; };
    const auto scene = fs::join(test_dir(), "Room with spaces.scene");
    CHECK(fs::write_file(scene, "room"));
    std::vector<std::string> out;
    CHECK(route({"Blendity", "--layout", "Learning", "--project", test_dir(), "--scale", "1.25",
                 "--scene", scene}, unexpected, open, out) == Action::Open);
    CHECK(out == std::vector<std::string>({"Blendity", "--layout", "Learning", "--scale", "1.25",
                                           "--project", test_dir(), "--scene", scene}));
    CHECK(route({"Blendity", "missing.project"}, unexpected, fail, out) == Action::Error);
    CHECK(out.empty());
    CHECK(route({"Blendity", "--project-home"}, fail, unexpected, out) == Action::Error);
    CHECK(out.empty());
  });

  test("1467: a preferred editor receives the project once without the launch marker", [&] {
    const auto accept = [](const Request &r) -> Result {
      CHECK(r.project == test_dir() && r.scale == 1.5f);
      return {Action::Open, r.project, r.scene};
    };
    std::vector<std::string> out;
    CHECK(route({"Blendity", "--editor-handoff", "--project", test_dir(), "--scale", "1.5"},
                unexpected, accept, out) == Action::Open);
    CHECK(out == std::vector<std::string>({"Blendity", "--scale", "1.5", "--project", test_dir()}));
  });

  test("1467: Projects receives the selected layout and scale together", [&] {
    const auto picker = [](const Request &r) -> Result {
      CHECK(r.layout == "Learning" && r.scale == 1.5f);
      return {};
    };
    std::vector<std::string> out;
    CHECK(route({"Blendity", "--layout", "Learning", "--scale", "1.5"}, picker, unexpected, out) == Action::Cancel);
    CHECK(route({"Blendity", "--layout", ""}, unexpected, unexpected, out) == Action::Error);
    CHECK(route({"Blendity", "--layout", "--project"}, unexpected, unexpected, out) == Action::Error);
    CHECK(out.empty());
  });

  test("1467: ambiguous editor handoffs never invoke Projects or direct resolution", [&] {
    std::vector<std::string> out{"stale"};
    CHECK(route({"Blendity", "--editor-handoff"}, unexpected, unexpected, out) == Action::Error);
    CHECK(route({"Blendity", "--editor-handoff", "Room.project"}, unexpected, unexpected, out) == Action::Error);
    CHECK(route({"Blendity", "--project", "P", "--editor-handoff", "--project-home"},
                unexpected, unexpected, out) == Action::Error);
    CHECK(route({"Blendity", "--editor-handoff", "--project", "P", "--editor-handoff"},
                unexpected, unexpected, out) == Action::Error);
    CHECK(out.empty());
  });
}

// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/diagnostic_events.h"

// The monitor uses these internal functions to flush diagnostic probes.
// Exercise the same writer without launching a second process or a dialog.
namespace bl::diagnostics {
void start_writer(const std::string &path, const std::string &build = {});
void flush_writer();
void stop_writer();
}

void tests_crash_monitor() {
  using namespace diagnostics;
  const std::string prefs = std::getenv("BLENDITY_PREFS_DIR") ? std::getenv("BLENDITY_PREFS_DIR") : "";
  set_env("BLENDITY_PREFS_DIR", fs::join(test_dir(), "diagnostic_prefs"));
  test("Recent operations collapse repeats and omit private warning text", [] {
    configure(30, 4, 1, 1);
    event("Edit");
    event("Edit");
    event("Save started");
    event("Save completed");
    event("Undo /home/private/secret");
    CHECK(recent() == "Edit x2\nSave started\nSave completed\n");
    configure(30, 3, 1, 1);
    Log::warn("Smart Combine: token=private");
    CHECK(recent() == "Save started\nSave completed\nSmart Combine failed\n");
    CHECK(limits().count == 3);
    configure(30, 3, 1, 2);
    CHECK(recent().find("Smart Combine failed after ") != std::string::npos);
    configure(0, 3, 1, 2);
    event("Undo");
    CHECK(recent().empty());
    configure(30, 100, 64, 1);
  });
  test("A burst of edits respects the history budget", [] {
    configure(30, 1000, 1, 1);
    for (int i = 0; i < 3000; ++i) event(i % 2 ? "Undo" : "Redo");
    CHECK(recent().size() <= 1024);
    CHECK(recent().find("Undo\n") != std::string::npos);
    configure(30, 100, 64, 1);
  });
  test("An interrupted save appears once and leaves the scene untouched", [] {
    const auto root = directory();
    CHECK(fs::make_dirs(root));
    const auto base = fs::join(root, "123456-78");
    const auto scene = fs::join(root, "test.scene");
    CHECK(fs::write_file(scene, "original"));
    CHECK(fs::write_file(base + ".pending", "saving\nbuild 1.2.7 Full 123456789abc\nSave started\nsecret=private\nEdit x42\n"));
    recover();
    std::string report;
    CHECK(fs::read_file(base + ".report", report));
    CHECK(report.find("Blendity report 1\nSession: 123456-78\n") == 0);
    CHECK(report.find("Unexpected exit") != std::string::npos);
    CHECK(report.find("Save was in progress") != std::string::npos);
    CHECK(report.find("Edit x42") != std::string::npos);
    CHECK(report.find("Build: 1.2.7 Full 123456789abc") != std::string::npos);
    CHECK(report.find("private") == std::string::npos);
    CHECK(fs::exists(base + ".new"));
    CHECK(fs::remove_file(base + ".new"));
    recover();
    CHECK(!fs::exists(base + ".new"));
    std::string bytes;
    CHECK(fs::read_file(scene, bytes) && bytes == "original");
    CHECK(fs::read_file(base + ".report", bytes) && bytes == report);
  });
  test("Two interrupted editors keep separate reports and recovery copies", [] {
    const auto root = directory();
    CHECK(fs::make_dirs(root));
    const auto first = fs::join(root, "1551001-41");
    const auto second = fs::join(root, "1551001-42");
    const auto backup = fs::join(root, "room.scene.bak");
    CHECK(fs::write_file(backup, "recovery bytes"));
    // The session owns its build identity, even if another edition recovers it.
    CHECK(fs::write_file(first + ".pending", std::string("saving\nbuild ") + releases::version() +
                         " Lite\nSave started\n"));
    CHECK(fs::write_file(second + ".pending",
                         "idle\nSave failed\nWarning x2\nEdit after 1 ms token=private\n"));
    recover();
    std::string a, b, bytes;
    CHECK(fs::read_file(first + ".report", a));
    CHECK(fs::read_file(second + ".report", b));
    CHECK(a.find("Session: 1551001-41\n") != std::string::npos);
    CHECK(b.find("Session: 1551001-42\n") != std::string::npos);
    CHECK(a.find("Save was in progress") != std::string::npos);
    CHECK(b.find("Save was in progress") == std::string::npos);
    CHECK(b.find("Save failed\nWarning x2\n") != std::string::npos);
    CHECK(b.find("Build: unavailable") != std::string::npos);
    CHECK(b.find("private") == std::string::npos);
    CHECK(a.find(std::string("Build: ") + releases::version()) != std::string::npos);
    CHECK(a.find("Stack: unavailable") != std::string::npos);
    CHECK(fs::exists(first + ".new") && fs::exists(second + ".new"));
    CHECK(fs::remove_file(second + ".new"));
    recover();
    CHECK(fs::exists(first + ".new") && !fs::exists(second + ".new"));
    CHECK(fs::read_file(backup, bytes) && bytes == "recovery bytes");
  });
  test("An unavailable report destination preserves the next launch fallback", [] {
    const auto root = directory();
    CHECK(fs::make_dirs(root));
    const auto base = fs::join(root, "1551002-43");
    CHECK(fs::write_file(base + ".pending", "idle\nUndo\n"));
    const auto blocked = base + ".report.tmp";
    CHECK(fs::make_dirs(blocked));
    CHECK(fs::write_file(fs::join(blocked, "busy"), "occupied"));
    recover();
    CHECK(fs::exists(base + ".pending") && !fs::exists(base + ".new"));
    CHECK(fs::remove_file(fs::join(blocked, "busy")));
    CHECK(std::filesystem::remove(std::filesystem::u8path(blocked)));
    recover();
    CHECK(!fs::exists(base + ".pending") && fs::exists(base + ".new"));
    std::string text;
    CHECK(fs::read_file(base + ".report", text) && text.find("Undo\n") != std::string::npos);
  });
  test("Recovery finishes a confirmed crash if the alert marker was interrupted", [] {
    const auto base = fs::join(directory(), "155112-99");
    const std::string text = "Blendity report 1\nSession: 155112-99\nBuild: unavailable\n"
                             "Outcome: Crash (0xC0000005)\nStack: unavailable\nRecent operations:\nUndo\n";
    CHECK(fs::write_file(base + ".pending", "idle\nUndo\n"));
    CHECK(fs::write_file(base + ".report", text));
    recover();
    CHECK(!fs::exists(base + ".pending") && fs::exists(base + ".new"));
    std::string bytes;
    CHECK(fs::read_file(base + ".report", bytes) && bytes == text);
  });
  test("Repeated failures stay private and each disabled history limit stops recording", [] {
    for (int detail : {1, 2}) {
      configure(30, 0, 1, detail);
      configure(30, 4, 1, detail);
      event("Undo");
      Log::error("C:/Users/PrivateName/room.scene token=private");
      Log::error("C:/Users/PrivateName/room.scene token=private");
      event("Redo");
      const auto text = recent();
      CHECK(text.find("Undo\nError x2") == 0);
      CHECK(text.find("\nRedo\n") != std::string::npos);
      CHECK(text.find("PrivateName") == std::string::npos && text.find("token") == std::string::npos);
    }
    for (const auto &l : {Limits{0, 4, 1, 2}, Limits{30, 0, 1, 2},
                          Limits{30, 4, 0, 2}, Limits{30, 4, 1, 0}}) {
      configure(l.minutes, l.count, l.kib, l.detail);
      event("Save started");
      event("Error");
      CHECK(recent().empty());
    }
    configure(30, 100, 64, 1);
  });
  test("A failed diagnostic write records a gap and only confirmed saves end the phase", [] {
    const auto root = directory();
    configure(30, 0, 1, 1);
    configure(30, 8, 1, 1);
    const auto folder = fs::join(root, "writer");
    const auto target = fs::join(folder, "sample");
    CHECK(fs::write_file(folder, "blocks directory creation"));
    start_writer(target);
    event("Save started");
    flush_writer();
    CHECK(!fs::exists(target));
    CHECK(fs::remove_file(folder));
    CHECK(fs::make_dirs(folder));
    flush_writer();
    std::string bytes;
    CHECK(fs::read_file(target, bytes) && bytes == "saving\nmissing\nSave started\n");
    event("Save failed");
    flush_writer();
    CHECK(fs::read_file(target, bytes) && bytes == "idle\nmissing\nSave started\nSave failed\n");
    event("Save started");
    event("Save completed");
    flush_writer();
    stop_writer();
    CHECK(fs::read_file(target, bytes) && bytes ==
          "idle\nmissing\nSave started\nSave failed\nSave started\nSave completed\n");
    configure(30, 100, 64, 1);
  });
  set_env("BLENDITY_PREFS_DIR", prefs);
}

// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/command_capture.h"

#include <fstream>
#include <thread>

int command_capture_fixture(int argc, char **argv) {
  if (argc == 4 && std::string_view(argv[2]) == "marker") {
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    std::ofstream(argv[3]) << "child survived";
    return 0;
  }
  if (argc == 4 && std::string_view(argv[2]) == "spawn") {
    if (!bl::sys::start_program({test_program(), "--command-capture-fixture", "marker", argv[3]})) return 23;
    std::fputs("Child started", stdout);
    return 0;
  }
  if (argc == 3 && std::string_view(argv[2]) == "wait") {
    std::this_thread::sleep_for(std::chrono::seconds(15));
    return 0;
  }
  const char payload[] = {'A', '\0', 'B'};
  std::fwrite(payload, 1, sizeof(payload), stdout);
  const char *value = std::getenv("BLENDITY_COMMAND_CAPTURE_FIXTURE");
  std::fputs(value ? value : "unset", stderr);
  return std::getchar() == EOF ? 19 : 21;
}

void run_command_capture_tests() {
  using namespace bl;
  test("Version Control captures separate binary output and applies child-only environment", [] {
    const std::vector<std::string> command{test_program(), "--command-capture-fixture"};
    const auto *before = std::getenv("BLENDITY_COMMAND_CAPTURE_FIXTURE");
    const std::string inherited = before ? before : "";
    auto captured = sys::run_captured(command, {{"BLENDITY_COMMAND_CAPTURE_FIXTURE", "set in child"}});
    CHECK(captured.exit_code == 19);
    CHECK(captured.stdout_bytes == std::string("A\0B", 3));
    CHECK(captured.stderr_bytes == "set in child" && !captured.truncated);
    auto unset = sys::run_captured(command, {{"BLENDITY_COMMAND_CAPTURE_FIXTURE", std::nullopt}});
    CHECK(unset.exit_code == 19 && unset.stderr_bytes == "unset");
    const auto *after = std::getenv("BLENDITY_COMMAND_CAPTURE_FIXTURE");
    CHECK(bool(before) == bool(after) && inherited == (after ? after : ""));
  });
  test("Version Control bounds output and cancels its own command", [] {
    const std::vector<std::string> command{test_program(), "--command-capture-fixture"};
    auto limited = sys::run_captured(command, {}, nullptr, 10, 2);
    CHECK(limited.truncated && limited.exit_code == sys::kExitCancelled);
    CHECK(limited.stdout_bytes.size() + limited.stderr_bytes.size() == 2);
    std::atomic<bool> cancel{false};
    std::thread signal([&] {
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      cancel = true;
    });
    auto stopped = sys::run_captured({test_program(), "--command-capture-fixture", "wait"}, {}, &cancel, 5);
    signal.join();
    CHECK(stopped.exit_code == sys::kExitCancelled && !stopped.truncated);
    CHECK(sys::run_captured({"relative-program"}).exit_code == -1);
  });
  test("Version Control stops command helpers when the capture limit is reached", [] {
    const auto marker = fs::join(test_dir(), "capture-marker-" + std::to_string(test_run_stamp()));
    const auto captured = sys::run_captured({test_program(), "--command-capture-fixture", "spawn", marker},
                                           {}, nullptr, 5, 1);
    CHECK(captured.exit_code == sys::kExitCancelled && captured.truncated);
    std::this_thread::sleep_for(std::chrono::milliseconds(450));
    CHECK(!fs::exists(marker));
  });
}

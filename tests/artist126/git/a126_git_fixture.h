// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../test_common.h"
#include "../../../src/core/command_capture.h"
#include "../../../src/core/project_git.h"

namespace a126_git_test {
namespace disk = std::filesystem;
namespace pg = bl::project_git;
using Op = pg::Operation;

struct ScratchRepository {
  explicit ScratchRepository(const std::string& name)
      : root(disk::absolute(disk::u8path(test_dir())) /
             ("a126-git-" + name + "-" + std::to_string(test_run_stamp()))) {
    disk::create_directories(root);
  }

  const disk::path root;
  std::string git_binary;
  pg::Environment git_environment;

  static bool init(const disk::path& root, pg::Runner runner = {}) {
    for (auto parent = root.parent_path(); !parent.empty(); parent = parent.parent_path()) {
      if (disk::exists(parent / ".git")) return init_nested_fixture(root);
      if (parent == parent.root_path()) break;
    }
    pg::Request q;
    q.root = root;
    q.operation = Op::Init;
    const auto result = pg::execute(q, nullptr, runner);
    CHECK(result.ok);
    return result.ok;
  }

  bool init() { return init(root, runner()); }

  pg::Runner runner() {
    return [this](const auto& argv, pg::Environment env, const auto* cancel) {
      env["GIT_ALLOW_PROTOCOL"] = "";
      if (git_binary.empty()) {
        git_binary = argv.front();
        git_environment = env;
      }
      auto result = bl::sys::run_captured(argv, env, cancel);
      return pg::CommandResult{result.exit_code, result.stdout_bytes, result.stderr_bytes,
                               result.truncated};
    };
  }

  pg::Request request(Op op) {
    pg::Request q;
    q.root = root;
    q.operation = op;
    q.confirmed = q.editor_ready = true;
    q.author_name = "Fixture Artist";
    q.author_email = "fixture@example.invalid";
    if (op != Op::Status) q.snapshot = run(request(Op::Status)).snapshot;
    return q;
  }

  pg::Result run(const pg::Request& q) {
    return pg::execute(q, nullptr, runner());
  }

  bool stage(const std::vector<std::string>& paths) {
    auto q = request(Op::Stage);
    q.paths = paths;
    const auto result = run(q);
    CHECK(result.ok);
    return result.ok;
  }

  bool commit(const std::string& message) {
    auto q = request(Op::Commit);
    q.message = message;
    const auto result = run(q);
    CHECK(result.ok);
    return result.ok;
  }

  void put(const std::string& path, const std::string& bytes) const {
    std::ofstream file(root / disk::u8path(path), std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    CHECK(file.good());
  }

  bl::sys::CapturedCommand inspect_git(std::vector<std::string> arguments) const {
    std::vector<std::string> argv{git_binary, "--no-pager", "-C", root.u8string(),
                                  "-c", "protocol.allow=never",
                                  "-c", "core.hooksPath=/dev/null"};
    argv.insert(argv.end(), arguments.begin(), arguments.end());
    auto env = git_environment;
    env["GIT_OPTIONAL_LOCKS"] = "0";
    return bl::sys::run_captured(argv, env);
  }

 private:
  static bool init_nested_fixture(const disk::path& root) {
    // Focused runners may put scratch under their own checkout. Only the fixture
    // setup uses Git directly because the editor refuses nested repository creation.
#ifdef _WIN32
    const std::string binary = "C:/Program Files/Git/cmd/git.exe";
    const char* null_file = "NUL";
#else
    const auto binary = bl::sys::find_executable("git");
    const char* null_file = "/dev/null";
#endif
    pg::Environment env{{"GIT_CONFIG_NOSYSTEM", "1"}, {"GIT_CONFIG_GLOBAL", null_file},
                        {"GIT_ALLOW_PROTOCOL", ""}};
    for (const char* key : {"GIT_DIR", "GIT_WORK_TREE", "GIT_COMMON_DIR", "GIT_INDEX_FILE",
                            "GIT_OBJECT_DIRECTORY", "GIT_ALTERNATE_OBJECT_DIRECTORIES",
                            "GIT_CONFIG", "GIT_CONFIG_COUNT", "GIT_CONFIG_PARAMETERS",
                            "GIT_TEMPLATE_DIR", "GIT_DEFAULT_HASH", "GIT_DEFAULT_REF_FORMAT"}) {
      env[key] = std::nullopt;
    }
    const auto result = bl::sys::run_captured({binary, "-C", root.u8string(), "init",
                                              "--template=", "--initial-branch=main"}, env);
    CHECK(result.exit_code == 0);
    return result.exit_code == 0;
  }
};
}  // namespace a126_git_test

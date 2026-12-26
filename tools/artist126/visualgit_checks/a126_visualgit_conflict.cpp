// SPDX-License-Identifier: GPL-2.0-or-later
// Link against project_git and the core library. Run only via conflict.py.
#include "project_git.h"

#include <fstream>
#include <iostream>
#include <stdexcept>

namespace {
using namespace bl::project_git;
void check(bool ok, const std::string &why) {
  if (!ok) throw std::runtime_error(why);
}
std::string bytes(const std::filesystem::path &path) {
  std::ifstream in(path, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), {}};
}
void exercise(const std::filesystem::path &root) {
  Request q;
  q.root = root;
  q.path = "tile.png";
  const auto target = root / q.path;
  const std::string local("local\0pixels", 12), incoming("incoming\0pixels", 15);
  check(root.filename() == "conflict" && bytes(target) == local, "Expected the conflict.py fixture");
  q.operation = Operation::ConflictVersions;
  auto compared = execute(q);
  check(compared.ok, compared.error);
  check(compared.local.bytes == local && compared.incoming.bytes == incoming, "Wrong binary stages");
  q.operation = Operation::Resolve;
  q.side = Side::Incoming;
  q.snapshot = compared.snapshot;
  q.editor_ready = true;
  q.preserve_as = "copy.png";
  check(!execute(q).ok, "Unconfirmed resolution accepted");
  q.confirmed = true;
  std::atomic<bool> cancel{true};
  check(!execute(q, &cancel).ok, "Cancelled resolution accepted");
  check(bytes(target) == local && !std::filesystem::exists(root / q.preserve_as), "Cancellation changed files");
  std::ofstream(root / q.preserve_as) << "occupied";
  auto status = execute(Request{root});
  check(status.ok, status.error);
  check(execute(q).stale, "Stale review accepted");
  q.snapshot = status.snapshot;
  check(!execute(q).ok && bytes(root / q.preserve_as) == "occupied" && bytes(target) == local,
        "Collision overwrote a version");
  q.preserve_as = "original.png";
  auto resolved = execute(q);
  check(resolved.ok, resolved.error);
  check(bytes(target) == incoming && bytes(root / q.preserve_as) == local, "Binary data changed");
}
}  // namespace

int main(int argc, char **argv) {
  if (argc != 2) return 2;
  try {
    exercise(std::filesystem::u8path(argv[1]));
    std::cout << "PASS conflict versions, confirmation, cancel, stale, collision and preserve both\n";
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}

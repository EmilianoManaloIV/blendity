// SPDX-License-Identifier: GPL-2.0-or-later
// Offline service contract. Every CLI call is intercepted, including local root checks.
#include "../../../src/core/project_github.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace {
using namespace bl::project_github;

void expect(bool condition, const char *message) {
  if (!condition) throw std::runtime_error(message);
}

void exercise() {
  const std::string url = "https://github.com/example/room";
  const auto root = std::filesystem::canonical(std::filesystem::current_path());
  const std::string row = R"("title":"Lighting","number":5,"isDraft":true,"baseRefName":"main","headRefName":"lighting","url":"https://github.com/example/room/pull/5","repository":{"id":"R_room"},"headRepository":{"id":"R_room"})";
  std::string actor;
  int drafts = 0;
  bool pushed = false;
  Commands commands;
  commands.find = [](const auto &name) { return "fixture/" + name; };
  commands.run = [&](const std::vector<std::string> &args, const Env &, const std::atomic<bool> *) -> Output {
    auto has = [&](const char *arg) { return std::find(args.begin(), args.end(), arg) != args.end(); };
    if (has(".login")) return {actor.empty() ? 1 : 0, actor};
    if (has("--show-toplevel")) return {0, root.u8string()};
    if (has("get-url")) return {0, url};
    if (has("repos/example/room")) return {0, R"({"full_name":"example/room","node_id":"R_room"})"};
    if (has("list")) return {0, drafts ? "[{" + row + ",\"isCrossRepository\":false}]" : "[]"};
    if (pushed && has("repos/example/room/git/ref/heads/lighting"))
      return {0, R"({"ref":"refs/heads/lighting","object":{"type":"commit"}})"};
    if (has("graphql") && has("repositoryId=R_room") && has("head=lighting")) {
      ++drafts;
      return {0, R"({"data":{"createPullRequest":{"pullRequest":{)" + row + "}}}}"};
    }
    if (drafts && has("view") && has("5"))
      return {0, "{" + row + R"(,"body":"Room","commits":[],"files":[{"path":"lamp.mat","additions":1,"deletions":0}],"statusCheckRollup":[{"__typename":"CheckRun","name":"preview","conclusion":"SUCCESS"}]})"};
    return {1, {}};
  };
  Request q;
  auto run = [&] { return execute(q, nullptr, &commands); };
  expect(run().state == State::SignIn, "Missing sign-in should be actionable");
  actor = "artist-a";
  const auto signed_in = run();
  expect(signed_in.state == State::Ok && signed_in.account == actor, "Wrong account");
  q.account = signed_in.account;
  q.repo_url = url;
  q.project = root;
  q.op = Op::Draft;
  q.title = "Lighting";
  q.branch = "lighting";
  q.base = "main";
  expect(run().state == State::Invalid && drafts == 0, "Unconfirmed remote action");
  q.confirmed = true;
  expect(run().state == State::Failed && drafts == 0, "Unpushed branch accepted");
  pushed = true;
  actor = "artist-b";
  expect(run().state == State::Invalid && drafts == 0, "Account change ignored");
  actor = q.account;
  expect(run().state == State::Ok && drafts == 1, "Draft failed");
  expect(run().state == State::Ok && drafts == 1, "Repeated submission duplicated draft");
  q.op = Op::View;
  q.number = 5;
  auto review = run();
  expect(review.state == State::Ok && review.pulls.size() == 1, "Review failed");
  const auto &pull = review.pulls.front();
  expect(pull.files.size() == 1 && pull.files.front().path == "lamp.mat" &&
         pull.checks.size() == 1 && pull.checks.front().state == "SUCCESS", "Review details lost");
}
}  // namespace

int main() {
  try {
    exercise();
    std::cout << "PASS synthetic GitHub sign-in, account mismatch, confirmation, draft and review\n";
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}

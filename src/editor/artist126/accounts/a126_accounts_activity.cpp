// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_accounts_activity.h"
#include "a126_accounts_repos.h"

#include "../../../core/json.h"

#include <algorithm>

namespace bl::artist126::accounts {
namespace gh = project_github;
namespace {

struct ReadResult {
  gh::State state;
  std::string message, account;
  gh::Output output{-1, {}};
};

bool identity_matches(const AccountResult &account, const std::string &expected, const std::string &preferred) {
  return matches_preference(account.active, expected) && matches_preference(account.active, preferred);
}

ReadResult read_verified(const Cli &cli, const std::string &expected, const std::string &preferred,
                         std::vector<std::string> args, const std::atomic<bool> *cancel) {
  if (expected.empty()) return {gh::State::Invalid, "Check your GitHub account before refreshing.", {}};
  const auto before = cli.active(cancel);
  if (before.state != gh::State::Ok) return {before.state, before.message, {}};
  if (!identity_matches(before, expected, preferred))
    return {gh::State::Invalid, "The active GitHub account differs from the selected or preferred account.", before.active};
  auto output = cli.run(std::move(args), cancel);
  const auto after = cli.active(cancel);
  if (after.state != gh::State::Ok) return {after.state, after.message, {}};
  if (!identity_matches(after, expected, preferred))
    return {gh::State::Invalid, "The active GitHub account changed. Check the account before refreshing.", after.active};
  if (output.code == 401) return {gh::State::SignIn, "GitHub sign-in is required.", after.active};
  if (output.code == 403) return {gh::State::Denied, "GitHub denied access to this information.", after.active};
  if (output.code != 0) return {gh::State::Failed, "GitHub could not load this information. Check connectivity and refresh.", after.active};
  return {gh::State::Ok, {}, after.active, std::move(output)};
}

std::optional<Json> read_array(const gh::Output &output, size_t max_bytes, size_t max_rows) {
  if (output.truncated || output.out.size() > max_bytes) return {};
  const auto last = output.out.find_last_not_of(" \t\r\n");
  if (last == std::string::npos || output.out[last] != ']') return {};
  JsonParser parser{output.out.data(), output.out.data() + output.out.size()};
  auto data = parser.value();
  parser.ws();
  if (!parser.ok || parser.p != parser.e || data.type != Json::Arr || data.size() > max_rows) return {};
  return data;
}

bool event_type(const std::string &type) {
  return type.size() > 5 && type.size() <= 64 && type.compare(type.size() - 5, 5, "Event") == 0 &&
         std::all_of(type.begin(), type.end(), [](char c) {
           return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
         });
}

bool utc_timestamp(const std::string &stamp) {
  const std::string pattern = "0000-00-00T00:00:00Z";
  return stamp.size() == pattern.size() && std::equal(stamp.begin(), stamp.end(), pattern.begin(),
      [](char actual, char expected) { return expected == '0' ? actual >= '0' && actual <= '9' : actual == expected; });
}

std::optional<ActivityEvent> read_event(const Json &row) {
  const auto &type = row["type"], &name = row["repository"], &stamp = row["created_at"];
  if (type.type != Json::Str || !event_type(type.str) || name.type != Json::Str ||
      stamp.type != Json::Str || !utc_timestamp(stamp.str))
    return {};
  const auto repo = parse_display_repository(name.str);
  if (!repo) return {};
  return ActivityEvent{type.str, *repo, stamp.str};
}

std::optional<ReviewDecision> read_decision(const gh::Output &output) {
  const auto data = read_array(output, 256, 1);
  if (!data || data->size() != 1) return {};
  const auto &decision = (*data)[0];
  if (decision.type == Json::Null || (decision.type == Json::Str && decision.str.empty()))
    return ReviewDecision::None;
  if (decision.type != Json::Str) return {};
  if (decision.str == "APPROVED") return ReviewDecision::Approved;
  if (decision.str == "CHANGES_REQUESTED") return ReviewDecision::ChangesRequested;
  if (decision.str == "REVIEW_REQUIRED") return ReviewDecision::ReviewRequired;
  return {};
}

}  // namespace

AccountActivity account_activity(const Cli &cli, const std::string &expected_account,
                                 const std::string &preferred_account, const std::atomic<bool> *cancel) {
  if (!matches_preference(expected_account, {}))
    return {gh::State::Invalid, "Check your GitHub account before refreshing activity.", {}, {}};
  const auto endpoint = "users/" + expected_account + "/events?per_page=" + std::to_string(activity_limit);
  auto read = read_verified(cli, expected_account, preferred_account, {"api", "--hostname", "github.com", endpoint,
      "--jq", "[.[] | {type, repository: .repo.name, created_at}]"}, cancel);
  if (read.state != gh::State::Ok) return {read.state, std::move(read.message), std::move(read.account), {}};
  const auto data = read_array(read.output, 16 * 1024, activity_limit);
  constexpr const char *invalid = "GitHub returned incomplete or invalid account activity.";
  if (!data) return {gh::State::Failed, invalid, std::move(read.account), {}};
  std::vector<ActivityEvent> events;
  for (const auto &row : data->arr) {
    auto event = read_event(row);
    if (!event) return {gh::State::Failed, invalid, std::move(read.account), {}};
    events.push_back(std::move(*event));
  }
  return {gh::State::Ok, "Account activity refreshed.", std::move(read.account), std::move(events)};
}

PullReview pull_review(const Cli &cli, const gh::Repo &repo, int number, const std::string &expected_account,
                       const std::atomic<bool> *cancel) {
  const auto validated = gh::parse_repo(repo.url());
  if (!validated || validated->url() != repo.url() || number <= 0)
    return {gh::State::Invalid, "Choose a GitHub.com pull request.", {}};
  auto read = read_verified(cli, expected_account, {}, {"pr", "view", std::to_string(number), "--repo",
      "github.com/" + repo.owner + "/" + repo.name, "--json", "reviewDecision", "--jq", "[.reviewDecision]"}, cancel);
  if (read.state != gh::State::Ok) return {read.state, std::move(read.message), std::move(read.account)};
  const auto decision = read_decision(read.output);
  if (!decision) return {gh::State::Failed, "GitHub returned an incomplete or unknown review decision.", std::move(read.account)};
  return {gh::State::Ok, {}, std::move(read.account), *decision};
}

const char *review_label(const PullReview &review) {
  if (review.state != gh::State::Ok) return "Review status unavailable";
  switch (review.decision) {
    case ReviewDecision::Approved: return "Approved";
    case ReviewDecision::ChangesRequested: return "Changes requested";
    case ReviewDecision::ReviewRequired: return "Review required";
    case ReviewDecision::None: return "No review decision";
  }
  return "Review status unavailable";
}

}  // namespace bl::artist126::accounts

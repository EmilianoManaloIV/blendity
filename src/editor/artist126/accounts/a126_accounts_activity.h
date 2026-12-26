// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "a126_accounts_auth.h"

namespace bl {
struct VersionControlState;

namespace artist126::accounts {

struct ActivityEvent {
  std::string type;
  project_github::Repo repository;
  std::string created_at;
};

struct AccountActivity {
  project_github::State state = project_github::State::Failed;
  std::string message, account;
  std::vector<ActivityEvent> events;
};

enum class ReviewDecision { None, Approved, ChangesRequested, ReviewRequired };
struct PullReview {
  project_github::State state = project_github::State::Failed;
  std::string message, account;
  ReviewDecision decision = ReviewDecision::None;
};

inline constexpr int activity_limit = 12;
AccountActivity account_activity(const Cli &cli, const std::string &expected_account,
                                 const std::string &preferred_account = {},
                                 const std::atomic<bool> *cancel = nullptr);
PullReview pull_review(const Cli &cli, const project_github::Repo &repo, int number,
                       const std::string &expected_account, const std::atomic<bool> *cancel = nullptr);
const char *review_label(const PullReview &review);

// Configure all GitHub command execution for isolated Version Control fixtures.
void set_commands_for_test(VersionControlState &state, project_github::Commands commands);

}  // namespace artist126::accounts
}  // namespace bl

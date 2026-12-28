// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../../core/project_github.h"

#include <chrono>

namespace bl::artist126::accounts {

inline constexpr char device_url[] = "https://github.com/login/device";

class BrowserSignIn {
 public:
  using TimePoint = std::chrono::steady_clock::time_point;
  enum class State { Idle, Waiting, Expired, Cancelled };
  void begin(TimePoint now);
  State state(TimePoint now) const;
  void cancel();
  bool complete(TimePoint now);

 private:
  State state_ = State::Idle;
  TimePoint deadline_{};
};

struct Account {
  std::string login;
  bool active = false;
  bool valid = false;
};

struct AccountResult {
  project_github::State state = project_github::State::Failed;
  std::string message, active;
  std::vector<Account> accounts;
};

// Use only on the Version Control worker. The optional CLI fixture must outlive the client.
class Cli {
 public:
  explicit Cli(const project_github::Commands *commands = nullptr);
  AccountResult active(const std::atomic<bool> *cancel = nullptr) const;
  AccountResult accounts(const std::atomic<bool> *cancel = nullptr) const;
  AccountResult switch_account(const std::string &login, const std::atomic<bool> *cancel = nullptr) const;
  // Only fixed read-only argument lists assembled by the caller. Raw stdout is internal to the parser.
  project_github::Output run(std::vector<std::string> args, const std::atomic<bool> *cancel = nullptr) const;

 private:
  project_github::Commands commands_;
  std::string executable_;
};

std::string repository_key(const std::string &url);
bool matches_preference(const std::string &active, const std::string &preferred);
std::string load_preference(const std::filesystem::path &local_directory, const std::string &url);
bool save_preference(const std::filesystem::path &local_directory, const std::string &url, const std::string &login);

}  // namespace bl::artist126::accounts

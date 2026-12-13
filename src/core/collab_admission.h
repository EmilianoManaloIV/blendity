// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <chrono>
#include <map>
#include <string>
#include <string_view>

namespace bl::collab {

enum class AccessMode { InviteOnly, Public, Passcode };
enum class AdmissionRole { Viewer, Editor };

std::string random_join_code();
bool valid_join_code(std::string_view code);
std::string admission_proof(std::string_view code, std::string_view session,
                            std::string_view offer, std::string_view answer, bool host);
bool proof_matches(std::string_view expected, std::string_view supplied);

class HostAdmission {
public:
  using Clock = std::chrono::steady_clock;
  static constexpr size_t minimum = 2, maximum = 8;

  bool start(AccessMode mode, size_t limit);
  bool set_limit(size_t limit);
  void stop();
  std::string issue_invite(Clock::time_point now);
  void revoke_invites();
  bool rotate_passcode();
  bool authenticate(std::string_view proof, std::string_view offer, std::string_view answer,
                    Clock::time_point now, std::string &reply, AdmissionRole &role);
  bool has_room(size_t guests_and_pending) const { return guests_and_pending < limit_ - 1; }
  bool active() const { return !session_.empty(); }
  AccessMode mode() const { return mode_; }
  size_t limit() const { return limit_; }
  const std::string &session() const { return session_; }
  const std::string &passcode() const { return passcode_; }

private:
  void expire(Clock::time_point now);
  AccessMode mode_ = AccessMode::InviteOnly;
  size_t limit_ = 4;
  std::string session_, passcode_;
  std::map<std::string, Clock::time_point> invites_;
};

}  // namespace bl::collab

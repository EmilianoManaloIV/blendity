// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "../core/collab_succession_channel.h"
#include "../core/collab_succession_link.h"
#include <memory>

namespace bl::collab {

// Public immutable enrollment. Verify it independently before accepting a backup bundle.
struct AuthorityRoster {
  std::string session, project, root;
  std::vector<std::string> voters;
  std::map<std::string, std::string> pins;
};
struct AuthorityDevice {
  std::string id, public_key;
  std::function<std::string(const std::string &)> sign;
};
enum class AuthorityState { closed, follower, recovering, applying, host };
enum class AuthorityAdmission { pending, approved, refused };
enum class AuthorityEventKind { none, activate, lost, replica };
struct AuthorityEvent {
  AuthorityEventKind kind = AuthorityEventKind::none;
  std::string snapshot;
  uint64_t term = 0;
  TrustedManifest manifest;
};

// Single project worker. Own one instance per enrolled local voting device.
class AuthoritySession {
 public:
  AuthoritySession(std::filesystem::path private_root, AuthorityDevice device);
  ~AuthoritySession();
  AuthoritySession(const AuthoritySession &) = delete;
  AuthoritySession &operator=(const AuthoritySession &) = delete;

  // The resulting full bundle and its independently verified genesis digest
  // belong only on approved backup devices. Both provision calls open the session.
  bool provision_host(const AuthorityRoster &roster, const Store &source, const TrustedManifest &genesis,
                      std::string &digest, std::string &bundle, std::string &error);
  bool provision_backup(const AuthorityRoster &verified_roster, const std::string &verified_genesis,
                        const std::string &bundle, std::string &error);
  // Use a dedicated path that does not exist until enrollment. A residual or
  // unreadable actor path also fences legacy hosting until enrollment is recovered.
  static bool configured(const std::filesystem::path &private_root);
  bool reopen(std::string &error);
  bool export_genesis(std::string &digest, std::string &bundle, std::string &error) const;
  const AuthorityRoster &roster() const;

  bool offer(const std::string &peer, const TransportOptions &options, std::string &error);
  bool join(const std::string &peer, const std::string &offer, const std::string &approved_digest,
            const TransportOptions &options, std::string &error);
  std::string local_invite(const std::string &peer);
  bool approve_answer(const std::string &peer, const std::string &answer, const std::string &approved_digest);
  void disconnect(const std::string &peer);
  void close();
  void tick(uint64_t monotonic_ms);
  AuthorityState state() const;
  std::set<std::string> ready_peers() const;
  bool transfer(const std::string &target);

  // CommitGate accepts queued work only. Poll for verified activation.
  bool stage_revision(const Revision &prospective, std::string &error);
  bool stage_administration(const std::string &administration, const std::vector<std::string> &nominees,
                            std::string &error);
  // One fresh read and one consumer per ticket. Approval is consumed by finish_admission.
  bool begin_admission(std::string &ticket, std::string &error);
  AuthorityAdmission finish_admission(const std::string &ticket);
  AuthorityEvent poll();
  // Restore immutable ancestry only. On this same serialized worker turn,
  // install validated admin state, activate_committed(head), then acknowledge.
  bool restore(const AuthorityEvent &event, Store &destination, std::string &error);
  bool applied(const AuthorityEvent &event);
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
} // namespace bl::collab

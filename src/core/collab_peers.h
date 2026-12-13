// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "collab_project.h"
#include "collab_wire.h"

#include <deque>
#include <set>

namespace bl::collab {

/* A reliable, ordered transport carries one chunk at a time. The associations
 * calling these functions are already authenticated. */
class MessageChunks {
public:
  static constexpr size_t frame_limit = 64 * 1024;
  bool queue(const Message &message);
  std::string next() const;
  void sent();
  bool receive(const std::string &frame, std::optional<Message> &message);

private:
  std::deque<std::string> out_;
  size_t queued_ = 0;
  size_t offset_ = 0;
  size_t expected_ = 0;
  std::string input_;
};

enum class Role { Offline, Host, Guest };

/* Runs on the project worker. Network callbacks enqueue bytes, and may never
 * call the editor or the Store directly. */
class PeerProject {
public:
  explicit PeerProject(std::filesystem::path root) : project_(std::move(root)) {}

  bool open(std::string &error);
  Project &project() { return project_; }
  Role role() const { return role_; }
  void host();
  void set_guest_limit(size_t limit) { guest_limit_ = limit; }
  void offline();
  bool connected(const std::string &id) const { return peers_.count(id) != 0; }
  bool add(const std::string &id, bool remote_is_host);
  void remove(const std::string &id);
  bool receive(const std::string &id, const std::string &frame);
  std::string next(const std::string &id) const;
  void sent(const std::string &id);
  bool submit(Edit edit, std::string &error);
  bool resolve(const std::map<std::string, Value> &choices, std::string &error);

  const MergeResult *conflict() const { return conflict_ ? &*conflict_ : nullptr; }
  std::vector<Lease> locks() { return leases_.active(LeaseAuthority::Clock::now()); }
  const std::string &status() const { return status_; }
  bool editing() const { return pending_.has_value(); }

private:
  struct Peer {
    struct Fetch {
      std::string id;
      std::optional<std::vector<std::string>> parents;
      size_t next = 0;
    };
    MessageChunks wire;
    bool ready = false;
    std::string project, tip;
    std::vector<Fetch> fetch;
    std::set<std::string> fetch_path;
    size_t discovered = 0;
  };
  struct Pending {
    Edit edit;
    std::string base, scope, journal;
    uint64_t token = 0;
  };

  bool handle(const std::string &id, Peer &peer, const Message &message);
  bool accept_parents(Peer &peer, const std::string &id, const std::string &bytes);
  bool accept_revision(Peer &peer, const std::string &bytes);
  bool fetch_revision(Peer &peer, const std::string &id);
  bool fetch_next(Peer &peer);
  bool sync(Peer &peer);
  bool commit(const Edit &edit, std::string &error);
  bool apply_commit(Peer &peer, const Message &message);
  void publish(const Message &message);
  void refresh_pending();
  bool clear_pending();
  void recover_pending();

  Project project_;
  Role role_ = Role::Offline;
  std::string host_, status_;
  std::map<std::string, Peer> peers_;
  size_t guest_limit_ = 3;
  LeaseAuthority leases_;
  std::optional<Pending> pending_;
  std::optional<MergeResult> conflict_;
  bool draft_conflict_ = false;
};

}  // namespace bl::collab

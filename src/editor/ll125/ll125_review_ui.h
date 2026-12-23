// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "ll125_incoming.h"

#include <deque>

namespace bl {
class Editor;
namespace ui {
class Context;
struct Layout;
}
}

namespace bl::ll125 {

enum class ReviewPolicy { Stopped, Review, TrustedTransforms };
struct ReviewBinding {
  EditContext *context = nullptr;
  IncomingAdapter adapter;
};

// Editor thread only. The session owner supplies a fresh live binding on each call.
// Never share a project across editors, and disconnect before replacing a session.
class ReviewProject {
 public:
  explicit ReviewProject(std::string project) : project_(std::move(project)) {}
  static constexpr std::size_t max_peers = 16;  // One pending proposal per editing peer.
  bool connect(const std::string &origin, std::function<ReviewBinding()> resolve);
  void disconnect(const std::string &origin) { peers_.erase(origin); }
  const std::string &project() const { return project_; }
  ReviewPolicy policy() const { return policy_; }
  void set_policy(ReviewPolicy policy);
  EditResult stage(const EditProposal &proposal);
  bool select(const std::string &origin, std::size_t row, bool selected);
  EditResult accept(const std::string &origin);
  EditResult reject(const std::string &origin);
  EditResult undo(const std::string &origin);
  EditResult redo(const std::string &origin);
  const std::deque<std::string> &history() const { return history_; }
  void draw(ui::Context &u, ui::Layout &lay, bool playing);

 private:
  struct Peer {
    std::function<ReviewBinding()> resolve;
    IncomingChanges inbox;
    std::map<std::size_t, std::string> selected;
    bool can_undo = false, can_redo = false;
  };
  std::string project_;
  ReviewPolicy policy_ = ReviewPolicy::Stopped;
  std::map<std::string, Peer> peers_;
  std::deque<std::string> history_;
  ReviewBinding binding(const std::string &origin);
  EditResult record(Peer &peer, const std::string &origin, const char *action, EditResult result);
  void draw_peer(ui::Context &u, ui::Layout &lay, const std::string &origin, Peer &peer);
};

using ReviewProvider = ReviewProject *(*)(Editor &);
void set_review_provider(ReviewProvider provider);
void draw_review(Editor &editor, ui::Context &u, ui::Layout &lay, bool playing);

}  // namespace bl::ll125

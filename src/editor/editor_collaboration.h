// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "collaboration_board.h"
#include "../core/collab_store.h"
#include "../scene/scene.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>

namespace bl::collab {

enum class Action {
  Open, Create, AddScene, Capture, ChooseScene, Offer, Join, Approve, Offline, Note,
  Label, Pin, Attachment, SaveAttachment, ShareAsset, InstallAssets, Resolve, Undo, LanListen, LanFind,
  StartHosting, SessionLimit, IssueSessionInvite, RevokeSessionInvites, JoinHosted, BrowseSessions,
  Board, Permission, Authority
};

struct SceneBase {
  std::string project, scene, name;
  bool restricted = false;
  RecordMap records;
  std::map<std::string, uint64_t> ids;
};

struct EditorJob {
  Action action;
  std::vector<std::string> args;
  std::unique_ptr<Scene> scene;
  std::shared_ptr<const SceneBase> base;
  uint64_t serial = 0;
};

struct SceneLanding {
  std::unique_ptr<Scene> scene;
  std::shared_ptr<const SceneBase> base;
};

struct NetworkView {
  std::string status, role, project, session_link, session_passcode;
  std::map<std::string, std::string> nearby_sessions;
  std::vector<std::string> connected_peers;
  size_t peers = 0, pending_joins = 0;
  bool hosting = false, public_host = false, joining = false, restricted_copy = false;
  bool authority_enrolled = false, authority_host = false;
};

struct EditorView : NetworkView {
  struct ConflictText { std::string base, local, remote; };
  std::string scene, invite, digest, lan_invite, note, project_note, head;
  std::map<std::string, std::string> scenes, labels, pins, attachments;
  std::map<std::string, uint64_t> object_ids;
  std::map<std::string, ConflictText> conflicts;
  std::map<std::string, std::string> participants, permissions;
  BoardCards board;
  bool board_can_edit = true;
  size_t seats = 0;
  std::string device_fingerprint, authority_export_file, authority_export_digest;
  std::vector<std::string> voters;

  size_t assets = 0;
  uint64_t capture_serial = 0;
  std::shared_ptr<const SceneBase> capture_base;
  bool capture_ok = false;
  bool busy = false;
};

struct AuthorityDraft {
  std::string file, digest, peer, order;
};

class EditorCollaboration {
public:
  AuthorityDraft &authority_draft() { return authority_draft_; }
  explicit EditorCollaboration(std::filesystem::path replica, std::filesystem::path identity = {});
  ~EditorCollaboration();
  bool enqueue(EditorJob job);
  bool pause_for_checkout();
  void resume_after_checkout();
  bool changed() const { return changed_.load(std::memory_order_acquire); }
  EditorView view();
  NetworkView network_view();
  BoardDraft &board_draft() { return board_draft_; }
  SceneLanding take_scene();
  bool acknowledge() { return changed_.exchange(false, std::memory_order_acq_rel); }

private:
  void run(std::filesystem::path replica, std::filesystem::path identity);
  AuthorityDraft authority_draft_;

  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
  bool processing_ = true, paused_for_checkout_ = false;
  std::deque<EditorJob> jobs_;
  EditorView view_;
  BoardDraft board_draft_;
  SceneLanding landing_;
  std::atomic<bool> changed_{false};
  std::thread thread_;
};

}  // namespace bl::collab

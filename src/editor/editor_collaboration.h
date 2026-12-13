// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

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
  Label, Pin, Attachment, SaveAttachment, ShareAsset, InstallAssets, Resolve, Undo, LanListen, LanFind
};

struct EditorJob {
  Action action;
  std::vector<std::string> args;
  std::unique_ptr<Scene> scene;
};

struct EditorView {
  struct ConflictText { std::string base, local, remote; };
  std::string status, role, project, scene, invite, digest, lan_invite, note, project_note, head;
  std::map<std::string, std::string> scenes, labels, pins, attachments;
  std::map<std::string, uint64_t> object_ids;
  std::map<std::string, ConflictText> conflicts;
  size_t peers = 0;
  size_t assets = 0;
  bool busy = false;
};

class EditorCollaboration {
public:
  explicit EditorCollaboration(std::filesystem::path replica);
  ~EditorCollaboration();
  bool enqueue(EditorJob job);
  bool changed() const { return changed_.load(std::memory_order_acquire); }
  EditorView view();
  std::unique_ptr<Scene> take_scene();
  void acknowledge() { changed_.store(false, std::memory_order_release); }

private:
  void run(std::filesystem::path replica);

  std::mutex mutex_;
  std::condition_variable wake_;
  bool stop_ = false;
  std::deque<EditorJob> jobs_;
  EditorView view_;
  std::unique_ptr<Scene> scene_;
  std::atomic<bool> changed_{false};
  std::thread thread_;
};

}  // namespace bl::collab

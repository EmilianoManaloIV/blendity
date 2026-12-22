// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ac123/api.h"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace bl::ac123 {
using JobProgress = std::function<void(int)>;
using JobFit = std::function<FitResult(const FitInput &, const Cancellation &, const JobProgress &)>;

// One per editor, constructed and driven on the main thread. Fit must own detached
// data, check cancellation and finish all use of the arguments before returning.
class EditorJobs {
 public:
  EditorJobs() = default;
  ~EditorJobs();
  EditorJobs(const EditorJobs &) = delete;
  EditorJobs &operator=(const EditorJobs &) = delete;

  void submit(const FitInput &input, JobFit fit);
  // Invalidate on Undo, scene close and edits, even when tokens may repeat.
  void cancel();
  bool busy() const;  // False once ready to poll, or when cancelled.
  int progress() const;
  // Also poll while busy to invalidate on a changed token. Apply separately.
  std::optional<FitResult> poll(const RequestToken &current);

 private:
  struct Job;
  void run();
  const std::thread::id owner_ = std::this_thread::get_id();
  std::shared_ptr<Job> current_;  // Owner only. No worker posts to the editor.
  std::mutex mutex_;
  std::condition_variable wake_;
  std::shared_ptr<Job> pending_;
  bool stopping_ = false;
  std::thread worker_;
};
}  // namespace bl::ac123

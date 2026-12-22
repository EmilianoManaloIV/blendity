// SPDX-License-Identifier: GPL-2.0-or-later
#include "jobs.h"

#include <algorithm>
#include <utility>

namespace bl::ac123 {
struct EditorJobs::Job {
  Job(const FitInput &snapshot, JobFit fn) : input(snapshot), fit(std::move(fn)) {}
  const FitInput input;
  JobFit fit;
  Cancellation stop;
  std::atomic<int> percent{0};
  FitResult result;
  std::atomic<bool> done{false};
};

EditorJobs::~EditorJobs() {
  cancel();
  if (worker_.joinable()) {
    {
      std::lock_guard<std::mutex> lock(mutex_);
      stopping_ = true;
    }
    wake_.notify_one();
    worker_.join();
  }
}

void EditorJobs::submit(const FitInput &input, JobFit fit) {
  if (std::this_thread::get_id() != owner_) return;
  cancel();
  if (!fit) return;
  if (!worker_.joinable()) worker_ = std::thread(&EditorJobs::run, this);
  current_ = std::make_shared<Job>(input, std::move(fit));
  {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_ = current_;
  }
  wake_.notify_one();
}

void EditorJobs::cancel() {
  if (std::this_thread::get_id() != owner_ || !current_) return;
  current_->stop.cancel();
  {
    std::lock_guard<std::mutex> lock(mutex_);
    pending_.reset();
  }
  current_.reset();
}

bool EditorJobs::busy() const {
  return std::this_thread::get_id() == owner_ && current_ && !current_->done.load();
}

int EditorJobs::progress() const {
  return std::this_thread::get_id() == owner_ && current_ ? current_->percent.load() : 0;
}

std::optional<FitResult> EditorJobs::poll(const RequestToken &current) {
  if (std::this_thread::get_id() != owner_ || !current_) return {};
  if (current_->input.token != current) {
    cancel();
    return {};
  }
  if (busy()) return {};
  auto job = std::move(current_);
  if (job->stop.cancelled() || job->result.status == Status::Cancelled ||
      job->result.token != current) return {};
  return std::move(job->result);
}

void EditorJobs::run() {
  for (;;) {
    std::shared_ptr<Job> job;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      wake_.wait(lock, [this] { return stopping_ || pending_; });
      if (stopping_) return;
      job = std::move(pending_);
    }
    if (job->stop.cancelled()) continue;
    try {
      job->result = job->fit(job->input, job->stop, [&job](int percent) {
        job->percent.store(std::clamp(percent, 0, 99));
      });
    }
    catch (...) {
      job->result.token = job->input.token;
      job->result.status = Status::Unresolved;
    }
    job->percent.store(100);
    job->done.store(true);  // Publishes result to the owner's busy() load.
  }
}
}  // namespace bl::ac123

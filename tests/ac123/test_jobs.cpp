// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ac123/jobs.h"

#include <future>

namespace {
using namespace bl::ac123;

FitResult ready_job(const FitInput &input, const Cancellation &, const JobProgress &) {
  FitResult result;
  result.token = input.token;
  result.status = Status::Ready;
  result.cost = input.positions.size();
  return result;
}

void finish_job(EditorJobs &jobs) {
  while (jobs.busy()) std::this_thread::yield();
}
}  // namespace

void run_ac123_jobs_tests() {
  using namespace bl::ac123;
  test("Auto Colliders preview reads a copy and delivers once on the editor thread", [] {
    FitInput input;
    input.positions.resize(3);
    std::promise<void> release;
    auto gate = release.get_future();
    std::thread::id worker;
    EditorJobs jobs;
    jobs.submit(input, [&](const FitInput &copy, const Cancellation &stop, const JobProgress &report) {
      gate.wait();
      worker = std::this_thread::get_id();
      return ready_job(copy, stop, report);
    });
    input.positions.clear();
    release.set_value();
    finish_job(jobs);
    CHECK(worker != std::this_thread::get_id());
    CHECK(jobs.progress() == 100);
    bool stolen = false;
    std::thread outsider([&] { stolen = jobs.poll(input.token).has_value(); });
    outsider.join();
    CHECK(!stolen);
    auto result = jobs.poll(input.token);
    CHECK(result && result->cost == 3);
    CHECK(!jobs.poll(input.token));
  });

  test("Auto Colliders replaces queued edits and suppresses a late fit after Undo", [] {
    FitInput input;
    std::promise<void> started, release;
    auto gate = release.get_future();
    std::atomic<bool> skipped{true}, cancelled{false}, overlap{false}, running{false};
    EditorJobs jobs;
    jobs.submit(input, [&](const FitInput &copy, const Cancellation &stop, const JobProgress &report) {
      running = true;
      report(120);
      started.set_value();
      gate.wait();
      cancelled = stop.cancelled();
      running = false;
      return ready_job(copy, stop, report);
    });
    started.get_future().wait();
    CHECK(jobs.progress() == 99);
    jobs.cancel();
    jobs.submit(input, [&](const FitInput &copy, const Cancellation &stop, const JobProgress &report) {
      skipped = false;
      return ready_job(copy, stop, report);
    });
    input.positions.resize(2);
    jobs.submit(input, [&](const FitInput &copy, const Cancellation &stop, const JobProgress &report) {
      overlap = running.load();
      return ready_job(copy, stop, report);
    });
    release.set_value();
    finish_job(jobs);
    auto result = jobs.poll(input.token);
    CHECK(result && result->cost == 2);
    CHECK(cancelled && skipped && !overlap);
  });

  test("Auto Colliders drops completed previews on scene close or revision mismatch", [] {
    FitInput input;
    EditorJobs jobs;
    jobs.submit(input, ready_job);
    finish_job(jobs);
    jobs.cancel();
    CHECK(!jobs.poll(input.token));
    jobs.submit(input, ready_job);
    finish_job(jobs);
    auto newer = input.token;
    ++newer.evaluation;
    CHECK(!jobs.poll(newer));
    CHECK(!jobs.poll(input.token));
    jobs.submit(input, [](const FitInput &copy, const Cancellation &stop, const JobProgress &report) {
      auto result = ready_job(copy, stop, report);
      ++result.token.scene;
      return result;
    });
    finish_job(jobs);
    CHECK(!jobs.poll(input.token));
  });

  test("Auto Colliders invalidates a running preview when the mesh changes", [] {
    FitInput input;
    std::promise<void> started, release;
    auto gate = release.get_future();
    std::promise<bool> observed_cancel;
    {
      EditorJobs jobs;
      jobs.submit(input, [&](const FitInput &copy, const Cancellation &stop, const JobProgress &report) {
        report(-20);
        started.set_value();
        gate.wait();
        observed_cancel.set_value(stop.cancelled());
        return ready_job(copy, stop, report);
      });
      started.get_future().wait();
      CHECK(jobs.progress() == 0);
      ++input.token.mesh_version;
      CHECK(!jobs.poll(input.token));
      CHECK(!jobs.busy());
      release.set_value();
      CHECK(observed_cancel.get_future().get());
    }
  });

  test("Auto Colliders closes its worker before editor teardown", [] {
    std::promise<void> started;
    bool exited = false;
    {
      EditorJobs jobs;
      jobs.submit(FitInput{}, [&](const FitInput &copy, const Cancellation &stop, const JobProgress &report) {
        started.set_value();
        while (!stop.cancelled()) std::this_thread::yield();
        exited = true;
        return ready_job(copy, stop, report);
      });
      started.get_future().wait();
    }
    CHECK(exited);
  });
}

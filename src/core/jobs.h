// SPDX-License-Identifier: GPL-2.0-or-later
// Fork/join parallel_for. Mirrors blender::threading::parallel_for
// (blender/source/blender/blenlib/BLI_task.hh): built with Blender's libraries
// it runs on oneTBB's work-stealing scheduler, exactly as Blender does, and
// shares TBB's threads with Embree, OpenImageDenoise and OpenSubdiv. Without
// TBB it uses the minimal thread pool below.
// Theory: Game Engine Architecture Vol. I, ch. 4 "Parallelism and Concurrent
// Programming" (4.3 Explicit Parallelism, 4.6 Thread Synchronization Primitives).
#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace bl {

class JobSystem {
 public:
  enum class Backend { Builtin, TBB };

  /* Zero selects the available logical CPUs, including the calling thread. */
  explicit JobSystem(int threads = 0);
  ~JobSystem();
  JobSystem(const JobSystem &) = delete;
  JobSystem &operator=(const JobSystem &) = delete;

  /* Calls fn(begin, end) over [0, count) in chunks of at least `grain`, on
   * all threads, and returns once every chunk is done. With the built-in pool
   * nested calls run inline; with TBB they run in parallel too. */
  void parallel_for(int64_t count, int64_t grain, const std::function<void(int64_t, int64_t)> &fn);
  /* Runs `fn` (on a thread of the caller's own, such as a background solve) so its parallel loops don't hold up the
   * editor's: with TBB in an arena of its own two threads short of the machine; with the built-in pool (one job at a
   * time) on a second pool of its own, two threads short of the machine (round 412, ADR 0106: before, serially), never
   * taking the main thread's pool. */
  void run_background(const std::function<void()> &fn);
  /* Runs `fn` so that, while it waits on its own parallel loops, this thread takes up only their pieces - never a piece
   * of a loop it is running inside (TBB's this_task_arena::isolate; the built-in pool runs nested loops inline anyway).
   * For work done while holding a lock that an outer loop's other pieces may take too (round 518, review). */
  void isolate(const std::function<void()> &fn);
  /* True on a thread inside run_background (a worker's own thread and the background pool's): what it runs stays off
   * the main thread's pool. */
  static bool in_background();

  int thread_count() const;
  /* A ceiling on every thread the process runs work on, TBB's included (Embree, OpenImageDenoise, OpenSubdiv share
   * them): 0 = the machine's. Set from Preferences > Performance > CPU Threads, the BLENDITY_THREADS environment
   * variable or `blendity_stress --threads N` (task 0050: a 4-core / 8-thread machine is emulated with 8). */
  void set_thread_limit(int n);
  int thread_limit() const { return thread_limit_.load(); }
  /* Restrict parallelism (1 = serial), used by profiler toggles & stress tests. */
  void set_max_threads(int n) { max_threads_ = n < 1 ? 1 : n; }
  int max_threads() const { return max_threads_; }

  /* TBB when built with it (the default), else the built-in pool. */
  static bool tbb_available();
  Backend backend() const { return backend_; }
  void set_backend(Backend b);
  const char *backend_name() const { return backend_ == Backend::TBB ? "oneTBB" : "built-in pool"; }

  static JobSystem &global();

 private:
  void start_workers(int threads);
  void worker_main();
  bool run_one_chunk();

  Backend backend_ = Backend::Builtin;
  int requested_threads_ = 0;
  std::atomic<int> thread_limit_{0};  // (round 412: read by the background pool's threads)
  std::once_flag workers_started_;
  struct TbbState;
  TbbState *tbb_ = nullptr;

  std::vector<std::thread> workers_;
  std::mutex mutex_;
  std::condition_variable wake_;
  std::condition_variable done_;
  bool quit_ = false;
  uint64_t generation_ = 0;
  int max_threads_ = 1 << 30;

  /* Current job (one at a time; nested calls run inline). */
  const std::function<void(int64_t, int64_t)> *fn_ = nullptr;
  int64_t count_ = 0, grain_ = 1;
  std::atomic<int64_t> next_{0};
  std::atomic<int64_t> remaining_{0};
  std::atomic<int> active_workers_{0};
  int allowed_workers_ = 0;
  int worker_counter_ = 0;
  std::atomic<bool> busy_{false};
  /* Round 412: the built-in backend's background pool - the loops a run_background runs, on workers of its own. */
  bool is_background_ = false;
  std::shared_ptr<JobSystem> background_;
  std::mutex background_mutex_;
  std::shared_ptr<JobSystem> background_pool();
};

/* Runs this thread's loops inline when it already has an independent item of parallel work. */
void run_job_loops_serial(const std::function<void()> &fn);

}  // namespace bl

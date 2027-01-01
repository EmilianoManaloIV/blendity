// SPDX-License-Identifier: GPL-2.0-or-later
#include "core.h"
#include "diagnostic_events.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <chrono>
#include <thread>
#ifdef __linux__
#  include <cerrno>
#  include <climits>
#  include <sched.h>
#endif

#ifdef _WIN32
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#  include <shellapi.h>
#  include <psapi.h>
#else
#  include <sys/resource.h>
#  include <signal.h>
#  include <spawn.h>
#  include <fcntl.h>
#  include <poll.h>
#  include <sys/wait.h>
#  include <unistd.h>
#  ifdef __APPLE__
#    include <mach-o/dyld.h>
#    include <mach/mach.h>
#    include <sys/sysctl.h>
#  endif
extern char **environ;
#endif

namespace stdfs = std::filesystem;

namespace bl {

/* ---------------------------------------------------------------- Logging */

/* Leaked: a detached thread (a GPU opening in the background, task 0037) may log while the program quits. */
static std::mutex &g_log_mutex = *new std::mutex;
static std::vector<LogEntry> &g_log = *new std::vector<LogEntry>;
static size_t g_log_generation = 0;
bool Log::echo_stdout = true;

static std::string vformat(const char *fmt, va_list ap) {
  va_list ap2;
  va_copy(ap2, ap);
  int n = std::vsnprintf(nullptr, 0, fmt, ap2);
  va_end(ap2);
  std::string s(n > 0 ? (size_t)n : 0, '\0');
  if (n > 0) std::vsnprintf(&s[0], (size_t)n + 1, fmt, ap);
  return s;
}

Log::Position Log::add(LogLevel level, const std::string &text) {
  if (level != LogLevel::Info) {
    if (starts_with(text, "Smart Combine:") || starts_with(text, "Cannot start Smart Combine:"))
      diagnostics::event("Smart Combine failed");
    else
      diagnostics::event(level == LogLevel::Warning ? "Warning" : "Error");
  }
  std::lock_guard<std::mutex> lock(g_log_mutex);
  g_log.push_back({level, text, now_seconds()});
  if (echo_stdout) {
    const char *tag = level == LogLevel::Info ? "" : (level == LogLevel::Warning ? "warning: " : "error: ");
    FILE *f = level == LogLevel::Error ? stderr : stdout;
    std::fprintf(f, "%s%s\n", tag, text.c_str());
    std::fflush(f);  // keep logs intact if the process is killed
  }
  return {g_log_generation, g_log.size() - 1};
}

#define BL_LOG_IMPL(level)       \
  va_list ap;                    \
  va_start(ap, fmt);             \
  std::string s = vformat(fmt, ap); \
  va_end(ap);                    \
  add(level, s);

void Log::info(const char *fmt, ...) { BL_LOG_IMPL(LogLevel::Info) }
void Log::warn(const char *fmt, ...) { BL_LOG_IMPL(LogLevel::Warning) }
void Log::error(const char *fmt, ...) { BL_LOG_IMPL(LogLevel::Error) }

size_t Log::fetch(size_t since, std::vector<LogEntry> &out) {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  for (size_t i = since; i < g_log.size(); i++) out.push_back(g_log[i]);
  return g_log.size();
}

bool Log::changed(size_t generation, size_t end) {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  return generation != g_log_generation || end != g_log.size();
}

void Log::poll(size_t &generation, size_t &skipped, std::vector<LogEntry> &lines, bool first) {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  if (first || generation != g_log_generation) {
    generation = g_log_generation;
    lines.clear();
    // Opening an editor needs the status line. Earlier messages stay available to the Console.
    skipped = first && !g_log.empty() ? g_log.size() - 1 : 0;
  }
  for (size_t i = skipped + lines.size(); i < g_log.size(); ++i) lines.push_back(g_log[i]);
}

bool Log::restore_prefix(size_t generation, size_t skipped, std::vector<LogEntry> &lines) {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  if (generation != g_log_generation || skipped > g_log.size()) return false;
  // Exclude messages written after poll. Their warnings belong to the next frame.
  lines.insert(lines.begin(), g_log.begin(), g_log.begin() + skipped);
  return true;
}

void Log::clear() {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  g_log.clear();
  g_log_generation++;
}

size_t Log::generation() {
  std::lock_guard<std::mutex> lock(g_log_mutex);
  return g_log_generation;
}

/* ---------------------------------------------------------------- Strings */

std::string strprintf(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  std::string s = vformat(fmt, ap);
  va_end(ap);
  return s;
}

std::string format_bytes(uint64_t b) {
  if (b < 1024) return strprintf("%llu B", (unsigned long long)b);
  if (b < 1024ull * 1024) return strprintf("%.1f KB", b / 1024.0);
  if (b < 1024ull * 1024 * 1024) return strprintf("%.1f MB", b / (1024.0 * 1024.0));
  return strprintf("%.2f GB", b / (1024.0 * 1024.0 * 1024.0));
}

std::string to_lower(std::string s) {
  for (char &c : s) c = (char)std::tolower((unsigned char)c);
  return s;
}

std::string forward_slashes(std::string path) {
  std::replace(path.begin(), path.end(), '\\', '/');
  return path;
}

std::vector<std::pair<std::string, int>> count_notes(const std::vector<std::string> &notes) {
  std::vector<std::pair<std::string, int>> out;
  for (const std::string &n : notes) {
    auto it = std::find_if(out.begin(), out.end(), [&](const std::pair<std::string, int> &e) { return e.first == n; });
    if (it == out.end()) out.push_back({n, 1});
    else it->second++;
  }
  return out;
}

std::vector<std::string> split_ws(const std::string &s) {
  std::vector<std::string> out;
  std::istringstream is(s);
  std::string t;
  while (is >> t) out.push_back(t);
  return out;
}

std::vector<std::string> split_list(const std::string &s, char sep) {
  std::vector<std::string> out;
  std::istringstream is(s);
  std::string part;
  while (std::getline(is, part, sep)) {
    const size_t a = part.find_first_not_of(' ');
    if (a == std::string::npos) continue;
    out.push_back(part.substr(a, part.find_last_not_of(' ') - a + 1));
  }
  return out;
}

bool fs::is_web_address(const std::string &p) {
  const size_t at = p.find("://");
  if (at == std::string::npos || at == 0) return false;
  for (size_t i = 0; i < at; i++)
    if (!std::isalpha((unsigned char)p[i])) return false;  // a scheme ("https"), not "C:" or a path
  return true;
}

bool starts_with(const std::string &s, const char *prefix) {
  size_t n = std::strlen(prefix);
  return s.size() >= n && s.compare(0, n, prefix) == 0;
}

/* ------------------------------------------------------------- File system */

namespace fs {

static stdfs::path P(const std::string &s) {
  return stdfs::u8path(s);
}
static std::string S(const stdfs::path &p) {
  return p.generic_u8string();
}

std::string join(const std::string &a, const std::string &b) {
  if (a.empty()) return b;
  return S(P(a) / P(b));
}
std::string parent(const std::string &path) { return S(P(path).parent_path()); }
std::string filename(const std::string &path) { return S(P(path).filename()); }
std::string extension(const std::string &path) { return to_lower(S(P(path).extension())); }
std::string stem(const std::string &path) { return S(P(path).stem()); }

bool exists(const std::string &path) {
  std::error_code ec;
  return stdfs::exists(P(path), ec);
}
bool is_dir(const std::string &path) {
  std::error_code ec;
  return stdfs::is_directory(P(path), ec);
}
bool make_dirs(const std::string &path) {
  std::error_code ec;
  stdfs::create_directories(P(path), ec);
  return is_dir(path);
}

std::vector<std::string> find_files(const std::string &dir, const std::string &ext, int max_depth) {
  std::vector<std::string> out;
  std::function<void(const stdfs::path &, const std::string &, int)> walk = [&](const stdfs::path &d, const std::string &rel, int depth) {
    if (depth > max_depth) return;
    std::error_code ec;
    for (stdfs::directory_iterator it(d, ec), end; !ec && it != end; it.increment(ec)) {
      const std::string name = S(it->path().filename());
      if (name.empty() || name[0] == '.') continue;
      std::error_code ec2;
      const std::string r = rel.empty() ? name : rel + "/" + name;
      if (it->is_directory(ec2)) {
        walk(it->path(), r, depth + 1);
        continue;
      }
      if (name.size() > ext.size() && to_lower(name.substr(name.size() - ext.size())) == ext) out.push_back(r);
    }
  };
  walk(P(dir), "", 0);
  std::sort(out.begin(), out.end());
  return out;
}

std::vector<DirEntry> list(const std::string &dir) {
  std::vector<DirEntry> out;
  std::error_code ec;
  for (stdfs::directory_iterator it(P(dir), ec), end; !ec && it != end; it.increment(ec)) {
    DirEntry e;
    e.name = S(it->path().filename());
    if (e.name.empty() || e.name[0] == '.') continue;
    std::error_code ec2;
    e.is_dir = it->is_directory(ec2);
    if (!e.is_dir) e.size = (uint64_t)it->file_size(ec2);
    auto ft = it->last_write_time(ec2);
    if (!ec2) {
      auto sys = std::chrono::time_point_cast<std::chrono::seconds>(
          ft - stdfs::file_time_type::clock::now() + std::chrono::system_clock::now());
      e.mtime = (int64_t)sys.time_since_epoch().count();
    }
    out.push_back(e);
  }
  std::sort(out.begin(), out.end(), [](const DirEntry &a, const DirEntry &b) {
    if (a.is_dir != b.is_dir) return a.is_dir;
    return to_lower(a.name) < to_lower(b.name);
  });
  return out;
}

bool read_file(const std::string &path, std::string &out) {
  /* (Round 508: on Linux a folder opens as a stream whose end is at the largest offset there is - the string was sized to
   * it and threw std::length_error, on a picture's read worker the end of the program. A folder is not a file.) */
  std::error_code ec;
  if (std::filesystem::is_directory(P(path), ec)) return false;
  std::ifstream f(P(path), std::ios::binary);
  if (!f) return false;
  /* Task 0210: the size first, then one read into the string (through a stream buffer and a copy it was most of opening
   * a big scene). A file that can't seek, says it is empty or reads short (a pipe, /proc, one being written) is read
   * through the stream as before. */
  f.seekg(0, std::ios::end);
  const std::streamoff size = f ? (std::streamoff)f.tellg() : -1;
  if (size > 0 && (unsigned long long)size < (unsigned long long)out.max_size()) {
    f.seekg(0);
    out.resize((size_t)size);
    f.read(&out[0], (std::streamsize)size);
    if (f.gcount() == (std::streamsize)size) return true;
  }
  f.clear();
  f.seekg(0);
  std::ostringstream ss;
  ss << f.rdbuf();
  out = ss.str();
  return true;
}

bool read_prefix(const std::string &path, size_t n, std::string &out) {
  std::ifstream f(P(path), std::ios::binary);
  if (!f) return false;
  out.assign(n, '\0');
  f.read(&out[0], (std::streamsize)n);
  out.resize((size_t)std::max<std::streamsize>(0, f.gcount()));
  return true;
}

bool write_file(const std::string &path, const std::string &data) {
  std::ofstream f(P(path), std::ios::binary | std::ios::trunc);
  if (!f) return false;
  f.write(data.data(), (std::streamsize)data.size());
  return (bool)f;
}

bool copy_file(const std::string &from, const std::string &to) {
  std::error_code ec;
  stdfs::copy_file(P(from), P(to), stdfs::copy_options::overwrite_existing, ec);
  return !ec;
}

bool move(const std::string &from, const std::string &to) {
  std::error_code ec;
  if (stdfs::exists(P(to), ec)) return false;
  stdfs::rename(P(from), P(to), ec);
  if (!ec) return true;
  /* Another drive: copy, then remove the original. */
  ec.clear();
  stdfs::copy(P(from), P(to), stdfs::copy_options::recursive, ec);
  if (ec) return false;
  stdfs::remove_all(P(from), ec);
  return true;
}

std::string current_dir() {
  std::error_code ec;
  return S(stdfs::current_path(ec));
}

std::string normalize(const std::string &path) {
  std::error_code ec;
  auto p = stdfs::weakly_canonical(P(path), ec);
  return ec ? path : S(p);
}

/* Tests: BLENDITY_TRASH names a scratch folder that stands in for the user's Trash (`used` says it did). */
static bool move_to_test_trash(const std::string &path, std::string *error, bool &used) {
  const char *dir = std::getenv("BLENDITY_TRASH");
  used = dir && *dir;
  if (!used) return false;
  make_dirs(dir);
  std::string target = join(dir, filename(normalize(path)));
  for (int i = 2; exists(target); i++) target = join(dir, strprintf("%s.%d", filename(normalize(path)).c_str(), i));
  if (move(path, target)) return true;
  if (error) *error = "could not move it to BLENDITY_TRASH";
  return false;
}

#ifdef _WIN32
static std::wstring widen(const std::string &s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0);
  std::wstring w(n > 0 ? n - 1 : 0, L'\0');
  if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n);
  return w;
}

std::string executable_dir() {
  wchar_t buf[4096];
  DWORD n = GetModuleFileNameW(nullptr, buf, 4096);
  return S(stdfs::path(std::wstring(buf, n)).parent_path());
}

std::string home_dir() {
  const char *up = std::getenv("USERPROFILE");
  return up ? std::string(up) : current_dir();
}

bool move_to_trash(const std::string &path, std::string *error) {
  if (!exists(path)) {
    if (error) *error = "not found";
    return false;
  }
  bool used;
  if (const bool ok = move_to_test_trash(path, error, used); used) return ok;
  /* SHFileOperation with FOF_ALLOWUNDO: the Recycle Bin (double-NUL-terminated path). */
  std::wstring w = widen(normalize(path));
  for (auto &c : w)
    if (c == L'/') c = L'\\';
  w.push_back(L'\0');
  SHFILEOPSTRUCTW op{};
  op.wFunc = FO_DELETE;
  op.pFrom = w.c_str();
  op.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_SILENT | FOF_NOERRORUI;
  const int r = SHFileOperationW(&op);
  if (r != 0 || op.fAnyOperationsAborted) {
    if (error) *error = strprintf("the Recycle Bin refused it (code %d)", r);
    return false;
  }
  return !exists(path);
}

void open_external(const std::string &path) {
  std::wstring w = widen(path);
  if (!is_web_address(path))  // (a web address keeps its slashes)
    for (auto &c : w)
      if (c == L'/') c = L'\\';
  ShellExecuteW(nullptr, L"open", w.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}
#else
std::string executable_dir() {
#  ifdef __APPLE__
  char buf[4096];
  uint32_t size = sizeof(buf);
  if (_NSGetExecutablePath(buf, &size) == 0) return S(P(normalize(buf)).parent_path());
  return current_dir();
#  else
  std::error_code ec;
  auto p = stdfs::read_symlink("/proc/self/exe", ec);
  return ec ? current_dir() : S(p.parent_path());
#  endif
}

std::string home_dir() {
  const char *h = std::getenv("HOME");
  return h ? std::string(h) : current_dir();
}

/* The freedesktop.org Trash (~/.local/share/Trash: files/ and info/), which
 * file managers on Linux show and restore from; ~/.Trash on macOS. */
bool move_to_trash(const std::string &path, std::string *error) {
  if (!exists(path)) {
    if (error) *error = "not found";
    return false;
  }
  bool used;
  if (const bool ok = move_to_test_trash(path, error, used); used) return ok;
#  ifdef __APPLE__
  const std::string files = join(home_dir(), ".Trash"), info;
#  else
  const char *xdg = std::getenv("XDG_DATA_HOME");
  const std::string base = xdg && *xdg ? join(xdg, "Trash") : join(home_dir(), ".local/share/Trash");
  const std::string files = join(base, "files"), info = join(base, "info");
  make_dirs(info);
#  endif
  make_dirs(files);
  const std::string name = filename(normalize(path));
  std::string target = join(files, name), leaf = name;
  for (int i = 2; exists(target) || (!info.empty() && exists(join(info, leaf + ".trashinfo"))); i++) {
    leaf = strprintf("%s.%d", name.c_str(), i);
    target = join(files, leaf);
  }
  if (!info.empty()) {
    char when[32];
    const time_t t = time(nullptr);
    struct tm lt;
    localtime_r(&t, &lt);
    strftime(when, sizeof(when), "%Y-%m-%dT%H:%M:%S", &lt);
    write_file(join(info, leaf + ".trashinfo"), "[Trash Info]\nPath=" + normalize(path) + "\nDeletionDate=" + when + "\n");
  }
  if (!move(path, target)) {
    if (!info.empty()) {
      std::error_code ec;
      stdfs::remove(P(join(info, leaf + ".trashinfo")), ec);
    }
    if (error) *error = "could not move it to " + files;
    return false;
  }
  return true;
}

/* A child nobody waits for (a viewer, the restarted editor), reaped by a thread of its own. (Not SIGCHLD ignored for
 * the whole process: that would take run_program's exit codes too - curl's, the probe's.) */
void reap_in_background(pid_t pid) {
  std::thread([pid] {
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
  }).detach();
}

void open_external(const std::string &path) {
#  ifdef __APPLE__
  const char *tool = "open";
#  else
  const char *tool = "xdg-open";
#  endif
  pid_t pid;
  char *argv[] = {(char *)tool, (char *)path.c_str(), nullptr};
  if (posix_spawnp(&pid, tool, nullptr, nullptr, argv, environ) != 0) return Log::warn("Could not launch '%s' to open %s", tool, path.c_str());
  reap_in_background(pid);
}
#endif

std::string temp_dir() {
  std::error_code ec;
  const stdfs::path p = stdfs::temp_directory_path(ec);
  return ec ? std::string(".") : S(p);
}

bool remove_file(const std::string &path) {
  std::error_code ec;
  return stdfs::remove(P(path), ec);
}

}  // namespace fs

namespace sys {

uint64_t physical_memory_bytes() {
#ifdef _WIN32
  MEMORYSTATUSEX ms;
  ms.dwLength = sizeof(ms);
  return GlobalMemoryStatusEx(&ms) ? (uint64_t)ms.ullTotalPhys : 0;
#elif defined(__APPLE__)
  uint64_t mem = 0;
  size_t len = sizeof(mem);
  return sysctlbyname("hw.memsize", &mem, &len, nullptr, 0) == 0 ? mem : 0;
#else
  const long pages = sysconf(_SC_PHYS_PAGES), page = sysconf(_SC_PAGE_SIZE);
  return pages > 0 && page > 0 ? (uint64_t)pages * (uint64_t)page : 0;
#endif
}

#ifndef _WIN32
/* Linux: a "VmRSS:" / "VmHWM:" line of /proc/self/status, in kB. */
static uint64_t proc_status_kb(const char *key) {
  std::ifstream f("/proc/self/status");
  std::string line;
  const size_t n = std::strlen(key);
  while (std::getline(f, line))
    if (line.compare(0, n, key) == 0) return (uint64_t)std::strtoull(line.c_str() + n, nullptr, 10) * 1024;
  return 0;
}
#endif

uint64_t working_set_bytes() {
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS pmc;
  return K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)) ? (uint64_t)pmc.WorkingSetSize : 0;
#elif defined(__APPLE__)
  mach_task_basic_info info;
  mach_msg_type_number_t count = MACH_TASK_BASIC_INFO_COUNT;
  return task_info(mach_task_self(), MACH_TASK_BASIC_INFO, (task_info_t)&info, &count) == KERN_SUCCESS ? (uint64_t)info.resident_size : 0;
#else
  return proc_status_kb("VmRSS:");
#endif
}

uint64_t peak_working_set_bytes() {
#ifdef _WIN32
  PROCESS_MEMORY_COUNTERS pmc;
  return K32GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)) ? (uint64_t)pmc.PeakWorkingSetSize : 0;
#elif defined(__APPLE__)
  struct rusage ru;
  return getrusage(RUSAGE_SELF, &ru) == 0 ? (uint64_t)ru.ru_maxrss : 0;  // bytes on macOS
#else
  return proc_status_kb("VmHWM:");
#endif
}

int hardware_threads() {
  static const int available = [] {
#ifdef __linux__
    // Pools inherit the launcher's affinity. Read the main thread's mask even if first called by a worker.
    for (int bits = CPU_SETSIZE; bits <= INT_MAX / 2; bits *= 2) {
      cpu_set_t *mask = CPU_ALLOC(bits);
      if (!mask) break;
      const size_t bytes = CPU_ALLOC_SIZE(bits);
      const int result = sched_getaffinity(getpid(), bytes, mask);
      const int error = errno;
      const int count = result == 0 ? CPU_COUNT_S(bytes, mask) : 0;
      CPU_FREE(mask);
      if (count > 0) return count;
      if (result == 0 || error != EINVAL) break;
    }
#endif
    return (int)std::max(1u, std::thread::hardware_concurrency());
  }();
  return available;
}

/* One argument as the C runtime splits a command line: quotes round it when it has a space, tab or quote; a quote
 * escaped by a backslash, and backslashes doubled only before a quote. */
static std::string quote_argument(const std::string &a) {
  if (!a.empty() && a.find_first_of(" \t\"") == std::string::npos) return a;
  std::string q = "\"";
  size_t slashes = 0;
  for (char c : a) {
    if (c == '\\') {
      slashes++;
      continue;
    }
    q.append(c == '"' ? slashes * 2 + 1 : slashes, '\\');
    slashes = 0;
    q += c;
  }
  q.append(slashes * 2, '\\');
  return q + "\"";
}

#ifdef _WIN32
std::vector<std::string> utf8_arguments() {
  int n = 0;
  LPWSTR *w = CommandLineToArgvW(GetCommandLineW(), &n);
  std::vector<std::string> out;
  for (int i = 0; w && i < n; i++) {
    const int len = WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr);
    std::string s(len > 0 ? len - 1 : 0, '\0');
    if (len > 1) WideCharToMultiByte(CP_UTF8, 0, w[i], -1, &s[0], len, nullptr, nullptr);
    out.push_back(s);
  }
  if (w) LocalFree(w);
  return out;
}
#else
std::vector<std::string> utf8_arguments() { return {}; }
#endif

std::string windows_command_line(const std::vector<std::string> &argv) {
  std::string line;
  for (const std::string &a : argv) line += (line.empty() ? "" : " ") + quote_argument(a);
  return line;
}

std::string find_program(const std::string &name) {
  const char *path = std::getenv("PATH");
  if (!path || name.empty()) return "";
#ifdef _WIN32
  const char sep = ';';
  const std::string file = name + ".exe";
#else
  const char sep = ':';
  const std::string &file = name;
#endif
  for (const std::string &dir : split_list(path, sep)) {
    const std::string p = fs::join(dir, file);
    if (fs::exists(p) && !fs::is_dir(p)) return p;
  }
  return "";
}

#ifdef _WIN32
int run_program(const std::vector<std::string> &argv, int timeout_s) {
  if (argv.empty()) return -1;
  std::wstring line = fs::widen(windows_command_line(argv));
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(nullptr, &line[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) return -1;
  if (WaitForSingleObject(pi.hProcess, timeout_s > 0 ? (DWORD)timeout_s * 1000 : INFINITE) == WAIT_TIMEOUT) {
    TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, INFINITE);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return kExitTimedOut;
  }
  DWORD code = 1;
  GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return (int)code;
}
bool start_program(const std::vector<std::string> &argv) {
  if (argv.empty()) return false;
  std::wstring line = fs::widen(windows_command_line(argv));
  STARTUPINFOW si{};
  si.cb = sizeof(si);
  PROCESS_INFORMATION pi{};
  if (!CreateProcessW(nullptr, &line[0], nullptr, nullptr, FALSE, 0, nullptr, nullptr, &si, &pi)) return false;
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return true;
}
#else
bool start_program(const std::vector<std::string> &argv) {
  if (argv.empty()) return false;
  std::vector<char *> args;
  for (const std::string &a : argv) args.push_back((char *)a.c_str());
  args.push_back(nullptr);
  pid_t pid;
  if (posix_spawnp(&pid, args[0], nullptr, nullptr, args.data(), environ) != 0) return false;
  fs::reap_in_background(pid);
  return true;
}

int run_program(const std::vector<std::string> &argv, int timeout_s) {
  if (argv.empty()) return -1;
  std::vector<char *> args;
  for (const std::string &a : argv) args.push_back((char *)a.c_str());
  args.push_back(nullptr);
  pid_t pid;
  if (posix_spawnp(&pid, args[0], nullptr, nullptr, args.data(), environ) != 0) return -1;
  const auto t0 = std::chrono::steady_clock::now();
  int status = 0;
  while (true) {
    const pid_t r = waitpid(pid, &status, timeout_s > 0 ? WNOHANG : 0);
    if (r == pid) break;
    if (r < 0 && errno == ECHILD) return kExitUnknown;  // (reaped elsewhere: the code is lost)
    if (r < 0 && errno != EINTR) return -1;
    if (timeout_s > 0 && std::chrono::steady_clock::now() - t0 > std::chrono::seconds(timeout_s)) {
      kill(pid, SIGKILL);
      waitpid(pid, &status, 0);
      return kExitTimedOut;
    }
    if (r == 0) std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
#endif

#ifdef _WIN32
int run_streaming(const std::vector<std::string> &argv, const std::function<void(const std::string &)> &out,
                  const std::atomic<bool> *cancel, int timeout_s) {
  if (argv.empty()) return -1;
  SECURITY_ATTRIBUTES sa{sizeof(sa), nullptr, TRUE};
  HANDLE rd = nullptr, wr = nullptr;
  if (!CreatePipe(&rd, &wr, &sa, 0)) return -1;
  SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);  // (only the child's end is inherited)
  HANDLE nul = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr);
  /* The child inherits these two handles and no others: a program started meanwhile on another thread keeps no copy
   * of this pipe (which would hold it open after the child ended). */
  HANDLE inherit[2] = {wr, nul};
  SIZE_T bytes = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &bytes);
  std::vector<char> attr_mem(bytes);
  auto *attrs = (LPPROC_THREAD_ATTRIBUTE_LIST)attr_mem.data();
  const bool listed = InitializeProcThreadAttributeList(attrs, 1, 0, &bytes) &&
                      UpdateProcThreadAttribute(attrs, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, inherit,
                                                (nul != INVALID_HANDLE_VALUE ? 2 : 1) * sizeof(HANDLE), nullptr, nullptr);
  std::wstring line = fs::widen(windows_command_line(argv));
  STARTUPINFOEXW si{};
  si.StartupInfo.cb = sizeof(si);
  si.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  si.StartupInfo.hStdInput = nul;
  si.StartupInfo.hStdOutput = si.StartupInfo.hStdError = wr;
  si.lpAttributeList = listed ? attrs : nullptr;
  PROCESS_INFORMATION pi{};
  const DWORD flags = CREATE_NO_WINDOW | (listed ? EXTENDED_STARTUPINFO_PRESENT : 0);
  const BOOL started = CreateProcessW(nullptr, &line[0], nullptr, nullptr, TRUE, flags, nullptr, nullptr, &si.StartupInfo, &pi);
  if (listed) DeleteProcThreadAttributeList(attrs);
  CloseHandle(wr);  // (ours: the pipe ends when the child's copy closes)
  if (nul != INVALID_HANDLE_VALUE) CloseHandle(nul);
  if (!started) {
    CloseHandle(rd);
    return -1;
  }
  const auto t0 = std::chrono::steady_clock::now();
  int result = 0;
  char buf[4096];
  for (;;) {
    /* Whatever has arrived, then a short wait for the child: cancel and the timeout are looked at every pass. */
    DWORD avail = 0;
    PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr);
    if (avail > 0) {
      DWORD got = 0;
      if (ReadFile(rd, buf, (DWORD)std::min<size_t>(sizeof(buf), avail), &got, nullptr) && got > 0) out(std::string(buf, got));
    }
    const bool done = WaitForSingleObject(pi.hProcess, avail > 0 ? 0 : 20) == WAIT_OBJECT_0;
    if (done) {  // (ended: what is left in the pipe, then the end)
      while (PeekNamedPipe(rd, nullptr, 0, nullptr, &avail, nullptr) && avail > 0) {
        DWORD got = 0;
        if (!ReadFile(rd, buf, (DWORD)std::min<size_t>(sizeof(buf), avail), &got, nullptr) || got == 0) break;
        out(std::string(buf, got));
      }
      break;
    }
    const bool cancelled = cancel && cancel->load();
    const bool late = timeout_s > 0 && std::chrono::steady_clock::now() - t0 > std::chrono::seconds(timeout_s);
    if (!cancelled && !late) continue;
    TerminateProcess(pi.hProcess, 1);
    WaitForSingleObject(pi.hProcess, INFINITE);
    result = cancelled ? kExitCancelled : kExitTimedOut;
    break;
  }
  DWORD code = 1;
  if (result == 0) GetExitCodeProcess(pi.hProcess, &code);
  CloseHandle(rd);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return result != 0 ? result : (int)code;
}
#else
int run_streaming(const std::vector<std::string> &argv, const std::function<void(const std::string &)> &out,
                  const std::atomic<bool> *cancel, int timeout_s) {
  if (argv.empty()) return -1;
  int fds[2];
  if (pipe(fds) != 0) return -1;
  /* Close-on-exec: a program started meanwhile elsewhere keeps no copy of this pipe (the child's dup2'd 1 and 2 don't
   * carry the flag). */
  fcntl(fds[0], F_SETFD, FD_CLOEXEC);
  fcntl(fds[1], F_SETFD, FD_CLOEXEC);
  posix_spawn_file_actions_t fa;
  posix_spawn_file_actions_init(&fa);
  posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
  posix_spawn_file_actions_adddup2(&fa, fds[1], 1);
  posix_spawn_file_actions_adddup2(&fa, fds[1], 2);
  std::vector<char *> args;
  for (const std::string &a : argv) args.push_back((char *)a.c_str());
  args.push_back(nullptr);
  pid_t pid;
  const int sp = posix_spawnp(&pid, args[0], &fa, nullptr, args.data(), environ);
  posix_spawn_file_actions_destroy(&fa);
  close(fds[1]);
  if (sp != 0) {
    close(fds[0]);
    return -1;
  }
  const auto t0 = std::chrono::steady_clock::now();
  int result = 0, status = 0;
  bool reaped = false;
  char buf[4096];
  auto drain = [&] {  // (what is left once it has ended)
    for (;;) {
      pollfd p{fds[0], POLLIN, 0};
      if (poll(&p, 1, 0) <= 0) return;
      const ssize_t got = read(fds[0], buf, sizeof(buf));
      if (got <= 0) return;
      out(std::string(buf, (size_t)got));
    }
  };
  for (;;) {
    pollfd p{fds[0], POLLIN, 0};
    if (poll(&p, 1, 20) > 0) {
      const ssize_t got = read(fds[0], buf, sizeof(buf));
      if (got > 0) out(std::string(buf, (size_t)got));
    }
    /* The child's end, whether or not something else still holds the pipe. */
    const pid_t r = waitpid(pid, &status, WNOHANG);
    if (r == pid) {
      reaped = true;
      drain();
      break;
    }
    if (r < 0 && errno != EINTR) break;
    const bool cancelled = cancel && cancel->load();
    const bool late = timeout_s > 0 && std::chrono::steady_clock::now() - t0 > std::chrono::seconds(timeout_s);
    if (!cancelled && !late) continue;
    kill(pid, SIGKILL);
    result = cancelled ? kExitCancelled : kExitTimedOut;
    break;
  }
  close(fds[0]);
  while (!reaped && waitpid(pid, &status, 0) < 0 && errno == EINTR) {
  }
  if (result != 0) return result;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}
#endif

int run_capture(const std::vector<std::string> &argv, std::string &out, int timeout_s) {
  out.clear();
  return run_streaming(argv, [&](const std::string &s) { out += s; }, nullptr, timeout_s);
}

}  // namespace sys
}  // namespace bl

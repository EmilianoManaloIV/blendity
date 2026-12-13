// SPDX-License-Identifier: GPL-2.0-or-later
#include "command_capture.h"
#include "core.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <filesystem>

#ifdef _WIN32
#  define WIN32_LEAN_AND_MEAN
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#else
#  include <fcntl.h>
#  include <poll.h>
#  include <signal.h>
#  include <spawn.h>
#  include <sys/wait.h>
#  include <unistd.h>
extern char **environ;
#endif

namespace bl::sys {
namespace {

using Environment = std::map<std::string, std::optional<std::string>>;
using Clock = std::chrono::steady_clock;

struct Capture {
  CapturedCommand result;
  size_t remaining;
  void add(std::string &destination, const char *bytes, size_t size) {
    const size_t accepted = std::min(size, remaining);
    destination.append(bytes, accepted);
    remaining -= accepted;
    result.truncated |= accepted != size;
  }
};

bool executable(const std::filesystem::path &path) {
  if (!path.is_absolute()) return false;
  std::error_code error;
  if (!std::filesystem::is_regular_file(path, error)) return false;
#ifdef _WIN32
  return to_lower(path.extension().u8string()) == ".exe";
#else
  return access(path.c_str(), X_OK) == 0;
#endif
}

bool valid_environment(const Environment &environment) {
  for (const auto &[name, value] : environment) {
    if (name.empty() || name.find('=') != std::string::npos || name.find('\0') != std::string::npos ||
        (value && value->find('\0') != std::string::npos)) return false;
  }
  return true;
}

int stop_reason(const Capture &capture, const std::atomic<bool> *cancel, int seconds, Clock::time_point start) {
  if (capture.result.truncated || (cancel && cancel->load())) return kExitCancelled;
  if (seconds > 0 && Clock::now() - start >= std::chrono::seconds(seconds)) return kExitTimedOut;
  return 0;
}

#ifdef _WIN32

std::wstring utf16(const std::string &text) {
  const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, nullptr, 0);
  if (count <= 0) return {};
  std::wstring wide(static_cast<size_t>(count), L'\0');
  if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.c_str(), -1, wide.data(), count))
    return {};
  wide.pop_back();
  return wide;
}

struct Handle {
  HANDLE value = nullptr;
  Handle() = default;
  explicit Handle(HANDLE h) : value(h) {}
  Handle(const Handle &) = delete;
  Handle &operator=(const Handle &) = delete;
  ~Handle() { close(); }
  explicit operator bool() const { return value && value != INVALID_HANDLE_VALUE; }
  void close() {
    if (*this) CloseHandle(value);
    value = nullptr;
  }
};

struct Pipe {
  Handle read, write;
  bool open(SECURITY_ATTRIBUTES &security) {
    return CreatePipe(&read.value, &write.value, &security, 0) &&
           SetHandleInformation(read.value, HANDLE_FLAG_INHERIT, 0);
  }
  bool drain(Capture &capture, std::string &target) {
    DWORD available = 0, count = 0;
    char bytes[4096];
    if (!PeekNamedPipe(read.value, nullptr, 0, nullptr, &available, nullptr) || !available ||
        !ReadFile(read.value, bytes, std::min<DWORD>(available, sizeof(bytes)), &count, nullptr) || !count)
      return false;
    capture.add(target, bytes, count);
    return true;
  }
};

struct EnvironmentOrder {
  bool operator()(const std::wstring &left, const std::wstring &right) const {
    return CompareStringOrdinal(left.c_str(), -1, right.c_str(), -1, TRUE) == CSTR_LESS_THAN;
  }
};

std::wstring child_environment(const Environment &environment) {
  auto *original = GetEnvironmentStringsW();
  if (!original) return {};
  std::map<std::wstring, std::wstring, EnvironmentOrder> values;
  for (const wchar_t *item = original; *item;) {
    std::wstring entry(item);
    const auto equals = entry.find(L'=', 1);
    if (equals != std::wstring::npos) values[entry.substr(0, equals)] = entry.substr(equals + 1);
    item += entry.size() + 1;
  }
  FreeEnvironmentStringsW(original);
  for (const auto &[name, value] : environment) {
    const auto key = utf16(name);
    if (key.empty()) return {};
    if (value) {
      auto wide = utf16(*value);
      if (wide.empty() && !value->empty()) return {};
      values[key] = std::move(wide);
    } else {
      values.erase(key);
    }
  }
  std::wstring block;
  for (const auto &[name, value] : values) {
    block += name + L'=' + value;
    block.push_back(L'\0');
  }
  if (block.empty()) block.push_back(L'\0');
  block.push_back(L'\0');
  return block;
}

CapturedCommand capture_child(const std::vector<std::string> &argv, const Environment &environment,
                              const std::atomic<bool> *cancel, int seconds, size_t byte_limit) {
  auto block = child_environment(environment);
  auto command = utf16(windows_command_line(argv));
  const auto program = utf16(argv.front());
  if (block.empty() || command.empty() || program.empty()) return {};

  SECURITY_ATTRIBUTES security{sizeof(security), nullptr, TRUE};
  Handle input(CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &security,
                           OPEN_EXISTING, 0, nullptr));
  Pipe out, err;
  Handle job(CreateJobObjectW(nullptr, nullptr));
  if (!input || !job || !out.open(security) || !err.open(security)) return {};

  SIZE_T size = 0;
  InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
  if (!size) return {};
  std::vector<unsigned char> memory(size);
  auto *attributes = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(memory.data());
  if (!InitializeProcThreadAttributeList(attributes, 1, 0, &size)) return {};

  STARTUPINFOEXW startup{};
  startup.StartupInfo.cb = sizeof(startup);
  startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
  startup.StartupInfo.hStdInput = input.value;
  startup.StartupInfo.hStdOutput = out.write.value;
  startup.StartupInfo.hStdError = err.write.value;
  startup.lpAttributeList = attributes;
  HANDLE handles[] = {input.value, out.write.value, err.write.value};
  PROCESS_INFORMATION child{};
  const bool started =
      UpdateProcThreadAttribute(attributes, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, handles, sizeof(handles),
                                nullptr, nullptr) &&
      CreateProcessW(program.c_str(), command.data(), nullptr, nullptr, TRUE,
                     CREATE_UNICODE_ENVIRONMENT | CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT | CREATE_SUSPENDED,
                     block.data(), nullptr, &startup.StartupInfo, &child);
  DeleteProcThreadAttributeList(attributes);
  if (!started) return {};
  Handle process(child.hProcess), thread(child.hThread);
  out.write.close();
  err.write.close();
  if (!AssignProcessToJobObject(job.value, process.value) || ResumeThread(thread.value) == DWORD(-1)) {
    TerminateProcess(process.value, 1);
    WaitForSingleObject(process.value, INFINITE);
    return {};
  }

  Capture capture{{}, byte_limit};
  const auto start = Clock::now();
  const auto drain = [&] {
    const bool stdout_read = out.drain(capture, capture.result.stdout_bytes);
    return err.drain(capture, capture.result.stderr_bytes) || stdout_read;
  };
  for (;;) {
    const bool read = drain();
    const int stop = stop_reason(capture, cancel, seconds, start);
    if (stop) {
      TerminateJobObject(job.value, 1);
      WaitForSingleObject(process.value, INFINITE);
      capture.result.exit_code = stop;
      return capture.result;
    }
    const DWORD waited = WaitForSingleObject(process.value, read ? 0 : 20);
    if (waited == WAIT_TIMEOUT) continue;
    if (waited != WAIT_OBJECT_0) {
      TerminateJobObject(job.value, 1);
      return capture.result;
    }
    while (!capture.result.truncated && drain()) {}
    if (capture.result.truncated) {
      TerminateJobObject(job.value, 1);
      capture.result.exit_code = kExitCancelled;
      return capture.result;
    }
    DWORD code = 0;
    if (GetExitCodeProcess(process.value, &code)) capture.result.exit_code = static_cast<int>(code);
    return capture.result;
  }
}

#else

struct Pipe {
  int read_end = -1, write_end = -1;
  Pipe() = default;
  Pipe(const Pipe &) = delete;
  Pipe &operator=(const Pipe &) = delete;
  ~Pipe() {
    if (read_end >= 0) close(read_end);
    close_writer();
  }
  void close_writer() {
    if (write_end >= 0) close(write_end);
    write_end = -1;
  }
  bool open() {
    int ends[2];
#ifdef __linux__
    if (pipe2(ends, O_CLOEXEC) != 0) return false;
#else
    if (pipe(ends) != 0) return false;
#endif
    read_end = ends[0];
    write_end = ends[1];
    for (int *end : {&read_end, &write_end}) {
      if (*end < 3) {
        const int replacement = fcntl(*end, F_DUPFD_CLOEXEC, 3);
        if (replacement < 0) return false;
        close(*end);
        *end = replacement;
      }
      if (fcntl(*end, F_SETFD, FD_CLOEXEC) < 0) return false;
    }
    return fcntl(read_end, F_SETFL, O_NONBLOCK) == 0;
  }
  bool drain(Capture &capture, std::string &target) {
    if (read_end < 0) return false;
    char bytes[4096];
    const auto count = read(read_end, bytes, sizeof(bytes));
    if (count > 0) {
      capture.add(target, bytes, static_cast<size_t>(count));
      return true;
    }
    if (count == 0 || (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)) {
      close(read_end);
      read_end = -1;
    }
    return false;
  }
};

pid_t spawn_child(const std::vector<std::string> &argv, const Environment &overrides,
                  const Pipe &out, const Pipe &err) {
  Environment values;
  for (auto **item = environ; item && *item; ++item) {
    const std::string_view entry(*item);
    const auto equals = entry.find('=');
    if (equals != std::string_view::npos)
      values[std::string(entry.substr(0, equals))] = std::string(entry.substr(equals + 1));
  }
  for (const auto &[name, value] : overrides) values[name] = value;
  std::vector<std::string> environment;
  for (const auto &[name, value] : values)
    if (value) environment.push_back(name + '=' + *value);
  std::vector<char *> env, args;
  for (auto &entry : environment) env.push_back(entry.data());
  for (const auto &arg : argv) args.push_back(const_cast<char *>(arg.c_str()));
  env.push_back(nullptr);
  args.push_back(nullptr);

  posix_spawn_file_actions_t actions;
  if (posix_spawn_file_actions_init(&actions) != 0) return -1;
  posix_spawnattr_t attributes;
  if (posix_spawnattr_init(&attributes) != 0) {
    posix_spawn_file_actions_destroy(&actions);
    return -1;
  }
  pid_t pid = -1;
  const bool started =
      posix_spawn_file_actions_addopen(&actions, STDIN_FILENO, "/dev/null", O_RDONLY, 0) == 0 &&
      posix_spawn_file_actions_adddup2(&actions, out.write_end, STDOUT_FILENO) == 0 &&
      posix_spawn_file_actions_adddup2(&actions, err.write_end, STDERR_FILENO) == 0 &&
      posix_spawnattr_setpgroup(&attributes, 0) == 0 &&
      posix_spawnattr_setflags(&attributes, POSIX_SPAWN_SETPGROUP) == 0 &&
      posix_spawn(&pid, argv.front().c_str(), &actions, &attributes, args.data(), env.data()) == 0;
  posix_spawnattr_destroy(&attributes);
  posix_spawn_file_actions_destroy(&actions);
  return started ? pid : -1;
}

CapturedCommand capture_child(const std::vector<std::string> &argv, const Environment &environment,
                              const std::atomic<bool> *cancel, int seconds, size_t byte_limit) {
  Pipe out, err;
  if (!out.open() || !err.open()) return {};
  const pid_t pid = spawn_child(argv, environment, out, err);
  if (pid < 0) return {};
  out.close_writer();
  err.close_writer();
  Capture capture{{}, byte_limit};
  int status = 0;
  const auto start = Clock::now();
  const auto drain = [&] {
    const bool stdout_read = out.drain(capture, capture.result.stdout_bytes);
    return err.drain(capture, capture.result.stderr_bytes) || stdout_read;
  };
  for (;;) {
    drain();
    // Keep the leader's PID until the final drain has decided whether to cancel the group.
    siginfo_t state{};
    const int waited = waitid(P_PID, static_cast<id_t>(pid), &state, WEXITED | WNOHANG | WNOWAIT);
    if (waited == 0 && state.si_pid == pid) {
      while (!capture.result.truncated && drain()) {}
      if (capture.result.truncated) {
        kill(-pid, SIGKILL);
        capture.result.exit_code = kExitCancelled;
      }
      pid_t reaped;
      do { reaped = waitpid(pid, &status, 0); } while (reaped < 0 && errno == EINTR);
      if (!capture.result.truncated && reaped == pid && WIFEXITED(status))
        capture.result.exit_code = WEXITSTATUS(status);
      return capture.result;
    }
    if (waited < 0 && errno != EINTR) return capture.result;
    const int stop = stop_reason(capture, cancel, seconds, start);
    if (stop) {
      kill(-pid, SIGKILL);
      while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
      capture.result.exit_code = stop;
      return capture.result;
    }
    pollfd streams[] = {{out.read_end, POLLIN, 0}, {err.read_end, POLLIN, 0}};
    poll(streams, 2, 20);
  }
}

#endif

}  // namespace

std::string find_executable(std::string_view name) {
  if (name.empty() || name.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_-") !=
                          std::string_view::npos) return {};
#ifdef _WIN32
  constexpr char separator = ';';
  const std::string filename = std::string(name) + ".exe";
  const auto *environment_path = _wgetenv(L"PATH");
  const std::string path_list = environment_path ? std::filesystem::path(environment_path).u8string() : "";
#else
  constexpr char separator = ':';
  const std::string filename(name);
  const auto *environment_path = std::getenv("PATH");
  const std::string path_list = environment_path ? environment_path : "";
#endif
  const auto directories = split_list(path_list, separator);
  for (auto directory : directories) {
#ifdef _WIN32
    if (directory.size() > 1 && directory.front() == '"' && directory.back() == '"')
      directory = directory.substr(1, directory.size() - 2);
#endif
    const auto path = std::filesystem::u8path(directory) / std::filesystem::u8path(filename);
    if (executable(path)) return path.u8string();
  }
  return {};
}

CapturedCommand run_captured(const std::vector<std::string> &argv, const Environment &environment,
                             const std::atomic<bool> *cancel, int timeout_s, size_t byte_limit) {
  if (cancel && cancel->load()) return {kExitCancelled, {}, {}, false};
  if (argv.empty() || !valid_environment(environment) ||
      std::any_of(argv.begin(), argv.end(), [](const auto &arg) { return arg.find('\0') != std::string::npos; }) ||
      !executable(std::filesystem::u8path(argv.front()))) return {};
  return capture_child(argv, environment, cancel, timeout_s, byte_limit);
}

}  // namespace bl::sys

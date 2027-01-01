// SPDX-License-Identifier: GPL-2.0-or-later
#include "diagnostic_events.h"
#include "core.h"
#include "launch.h"
#include "releases.h"

#include <chrono>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <sstream>
#include <thread>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include "../platform/platform.h"
#include "../render/canvas.h"
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach-o/dyld.h>
#endif
#endif

namespace bl::diagnostics {
bool allowed(const std::string &operation);
bool publish(const std::string &path, const std::string &contents);
void start_writer(const std::string &path, const std::string &build);
void stop_writer();
void flush_writer();

namespace {
namespace disk = std::filesystem;
using namespace std::chrono;

// An OS-held lock distinguishes a live editor from an abandoned record,
// including when another editor starts with the same preferences.
struct Lease {
#ifdef _WIN32
  HANDLE handle = INVALID_HANDLE_VALUE;
  bool acquire(const std::string &path) {
    handle = CreateFileW(disk::u8path(path).c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
    return handle != INVALID_HANDLE_VALUE;
  }
  void release() {
    if (handle != INVALID_HANDLE_VALUE) CloseHandle(handle);
    handle = INVALID_HANDLE_VALUE;
  }
#else
  int fd = -1;
  bool acquire(const std::string &path) {
    fd = open(path.c_str(), O_CREAT | O_WRONLY | O_CLOEXEC | O_NOFOLLOW, 0600);
    if (fd < 0) return false;
    if (flock(fd, LOCK_EX | LOCK_NB) == 0) return true;
    release();
    return false;
  }
  void release() {
    if (fd >= 0) close(fd);
    fd = -1;
  }
#endif
  ~Lease() { release(); }
};

Lease editor;
std::string session;
bool interrupt_probe = false, interrupt_after = false;

bool valid_id(const std::string &id) {
  const auto dash = id.find('-');
  return dash > 0 && dash < id.size() - 1 && id.size() <= 40 &&
         id.find_first_not_of("0123456789-") == std::string::npos && id.rfind('-') == dash;
}

std::string program() {
#ifdef _WIN32
  wchar_t path[32768];
  const auto n = GetModuleFileNameW(nullptr, path, 32768);
  return n && n < 32768 ? disk::path(std::wstring(path, n)).u8string() : "";
#elif defined(__APPLE__)
  char path[4096];
  uint32_t size = sizeof(path);
  return _NSGetExecutablePath(path, &size) == 0 ? std::string(path) : "";
#else
  return "/proc/self/exe";
#endif
}

std::string outcome(const std::string &id) {
#ifdef _WIN32
  Lease probe;
  if (probe.acquire(fs::join(directory(), id) + ".live")) return "Unexpected exit";
  const auto pid = std::strtoul(id.c_str() + id.find('-') + 1, nullptr, 10);
  HANDLE process = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (process) {
    DWORD code = 0;
    const bool done = [&] {
      while (WaitForSingleObject(process, 300) == WAIT_TIMEOUT)
        if (probe.acquire(fs::join(directory(), id) + ".live")) return false;
      return true;
    }() &&
                      GetExitCodeProcess(process, &code);
    CloseHandle(process);
    if (done && (code == EXCEPTION_ACCESS_VIOLATION || code == EXCEPTION_STACK_OVERFLOW ||
                 code == EXCEPTION_ILLEGAL_INSTRUCTION || code == EXCEPTION_INT_DIVIDE_BY_ZERO ||
                 code == 0xC0000409u))
      return strprintf("Crash (0x%08lX)", (unsigned long)code);
  }
#else
  (void)id;
#endif
  return "Unexpected exit";
}

std::string report(const std::string &id, const std::string &reason, const std::string &raw) {
  std::string build = "unavailable";
  const auto start = raw.find('\n') + 1;
  if (start && raw.compare(start, 6, "build ") == 0) {
    const auto info = raw.substr(start + 6, raw.find('\n', start + 6) - start - 6);
    const auto space = info.find(' ');
    if (space > 0 && space <= 15 && info.find_first_not_of("0123456789.") == space) {
      const auto edition = info.substr(space + 1);
      const auto end = edition.find(' ');
      if (edition.substr(0, end) == "Full" || edition.substr(0, end) == "Lite") {
        build = info.substr(0, space + 1) + edition.substr(0, end);
        if (end != std::string::npos && edition.size() == end + 13 &&
            edition.find_first_not_of("0123456789abcdef", end + 1) == std::string::npos)
          build += edition.substr(end);
      }
    }
  }
  std::string text = "Blendity report 1\nSession: " + id + "\nBuild: " + build +
                     "\nOutcome: " + reason + "\nStack: unavailable\n";
  std::istringstream lines(raw);
  std::string line;
  std::getline(lines, line);
  if (line == "saving") text += "Save was in progress. Check the scene before continuing.\n";
  else if (line != "idle") return text + "Recent operations unavailable.\n";
  text += "Recent operations:\n";
  while (std::getline(lines, line)) {
    if (line == "missing") {
      text += "Some operations could not be recorded.\n";
      continue;
    }
    const auto after = line.find(" after ");
    if (after != std::string::npos) {
      const auto gap = line.substr(after + 7);
      if (gap.size() < 4 || gap.size() > 13 || gap.substr(gap.size() - 3) != " ms" ||
          gap.substr(0, gap.size() - 3).find_first_not_of("0123456789") != std::string::npos) continue;
    }
    const auto label = line.substr(0, after);
    const auto repeat = label.find(" x");
    if (repeat != std::string::npos && (label.size() - repeat > 8 || repeat + 2 == label.size() ||
        label.find_first_not_of("0123456789", repeat + 2) != std::string::npos)) continue;
    if (allowed(label.substr(0, repeat))) text += line + "\n";
  }
  return text;
}

std::string complete(const std::string &id, const std::string &reason) {
  const auto path = fs::join(directory(), id);
  if (!fs::exists(path + ".pending")) return {};
  Lease claim;
  if (!claim.acquire(path + ".live")) return {};
  std::string bytes;
  if (!fs::read_prefix(path + ".pending", 1024 * 1024 + 32, bytes)) return {};
  if (bytes.rfind("idle\n", 0) != 0 && bytes.rfind("saving\n", 0) != 0) return {};
  auto text = report(id, reason, bytes);
  if (fs::exists(path + ".report")) {
    std::string previous;
    if (!fs::read_prefix(path + ".report", 1024 * 1024 + 1024, previous)) return {};
    // A helper may have published the confirmed exception just before it lost
    // access to the marker. Reconstruct the entire record before trusting it.
    if (previous != text) {
      const auto pos = previous.find("\nOutcome: Crash (0x");
      if (pos == std::string::npos) return {};
      const auto code = previous.substr(pos + 19, 8);
      if (code.size() != 8 || code.find_first_not_of("0123456789ABCDEF") != std::string::npos) return {};
      text = report(id, "Crash (0x" + code + ")", bytes);
      if (text != previous) return {};
    }
  } else if (!publish(path + ".report", text)) return text;
  if (!publish(path + ".new", "")) return text;
  if (!fs::remove_file(path + ".pending")) return text;
  claim.release();
  fs::remove_file(path + ".live");
  return text;
}

#ifdef _WIN32
void dialog(const std::string &text) {
  const auto preview = text.substr(0, 850) + (text.size() > 850 ? "\n...\n" : "");
  const auto message = disk::u8path(preview + "\nCopy the full report to the clipboard?").wstring();
  if (MessageBoxW(nullptr, message.c_str(), L"Blendity - Crash report",
                  MB_YESNO | MB_ICONERROR | MB_SETFOREGROUND | MB_DEFBUTTON2) != IDYES) return;
  const auto wide = disk::u8path(text).wstring();
  const size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
  HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE, bytes);
  bool copied = false;
  if (data) {
    auto *buffer = GlobalLock(data);
    if (buffer) {
      std::memcpy(buffer, wide.c_str(), bytes);
      GlobalUnlock(data);
      // EmptyClipboard needs an owner for SetClipboardData to succeed.
      HWND owner = CreateWindowExW(0, L"STATIC", L"Blendity", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
      if (owner && OpenClipboard(owner)) {
        copied = EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, data);
        CloseClipboard();
      }
      if (owner) DestroyWindow(owner);
    }
    if (!copied) GlobalFree(data);
  }
  if (!copied) MessageBoxW(nullptr, L"Clipboard unavailable. Open Reports in Blendity to try again.",
                            L"Blendity", MB_OK | MB_ICONWARNING);
}
#else
void dialog(const std::string &text) {
  using namespace platform;
  auto *window = create_window("Blendity - Crash report", 620, 400);
  if (!window) return;
  Font font;
  font.load_system_ui_font(15);
  Canvas canvas;
  Image image;
  std::vector<std::string> lines;
  std::istringstream input(text);
  std::string line;
  while (std::getline(input, line)) lines.push_back(line);
  int scroll = 0;
  bool done = false;
  std::string label = "Copy report";
  while (!done) {
    int w, h;
    get_framebuffer_size(window, w, h);
    const int rows = std::max(1, (h - 75) / 20);
    scroll = std::clamp(scroll, 0, std::max(0, int(lines.size()) - rows));
    const Recti copy{14, h - 46, 174, 34};
    const Recti close{w - 106, h - 46, 92, 34};
    if (w > 0 && h > 0) {
      image.resize(w, h);
      canvas.begin(&image);
      canvas.fill_rect({0, 0, w, h}, 0xff24272d);
      for (int i = 0; i < rows && i + scroll < int(lines.size()); ++i)
        canvas.text(font, 14, 12 + i * 20, lines[i + scroll], 0xfff0f1f2);
      canvas.fill_rect(copy, 0xff345e91);
      canvas.fill_rect(close, 0xff414650);
      canvas.text(font, 24, h - 39, label, 0xffffffff);
      canvas.text(font, w - 87, h - 39, "Close", 0xffffffff);
      present(window, image.pixels.data(), w, h);
    }
    std::vector<Event> events;
    poll_events(window, events, 500);
    for (const auto &e : events) {
      if (e.type == EventType::Quit || (e.type == EventType::KeyDown && e.key == KEY_ESCAPE)) done = true;
      if (e.type == EventType::Wheel) scroll += e.wheel_y > 0 ? -3 : 3;
      if (e.type != EventType::MouseUp || e.button != 0) continue;
      if (close.contains(e.x, e.y)) done = true;
      if (copy.contains(e.x, e.y)) {
        set_clipboard(window, text);
        label = get_clipboard(window) == text ? "Copied" : "Copy failed";
      }
    }
  }
  destroy_window(window);
}
#endif
}  // namespace

std::shared_ptr<void> claim_history() {
  auto lease = std::make_shared<Lease>();
  if (!lease->acquire(fs::join(directory(), "history.lock"))) return {};
  return lease;
}

void recover() {
  for (const auto &entry : fs::list(directory())) {
    if (entry.is_dir || fs::extension(entry.name) != ".pending") continue;
    const auto id = fs::stem(entry.name);
    if (valid_id(id)) complete(id, "Unexpected exit");
  }
}

void begin() {
  if (!session.empty() || !fs::make_dirs(directory())) return;
  const auto now = duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
#ifdef _WIN32
  const auto pid = GetCurrentProcessId();
#else
  const auto pid = getpid();
#endif
  const auto id = std::to_string(now) + "-" + std::to_string(pid);
  const auto path = fs::join(directory(), id);
  if (!editor.acquire(path + ".live")) return;
  std::string build = std::string("build ") + releases::version() + (launch::status().full ? " Full" : " Lite");
  const std::string tag = releases::build_tag();
  if (tag.size() >= 40 && tag.find_first_not_of("0123456789abcdef", tag.size() - 40) == std::string::npos)
    build += " " + tag.substr(tag.size() - 40, 12);
  build += "\n";
  if (!publish(path + ".pending", "idle\n" + build)) {
    editor.release();
    fs::remove_file(path + ".live");
    return;
  }
  session = path;
  start_writer(path + ".pending", build);
  const auto exe = program();
  if (!exe.empty()) sys::start_program({exe, "--blendity-crash-monitor", id});
}

void finish() {
  if (session.empty()) return;
  stop_writer();
  fs::remove_file(session + ".pending");
  editor.release();
  fs::remove_file(session + ".live");
  session.clear();
}

void before_save_write() {
  flush_writer();
  if (interrupt_probe) std::_Exit(73);
}

void after_save_write(bool saved) {
  if (interrupt_after) std::_Exit(saved ? 73 : 75);
}

bool monitor(int argc, char **argv, void (*save_probe)()) {
  if (argc == 3 && std::strcmp(argv[1], "--blendity-crash-monitor") == 0) {
    const std::string id = argv[2];
    if (!valid_id(id)) return true;
    const auto path = fs::join(directory(), id);
    if (!fs::exists(path + ".pending")) return true;
    const auto reason = outcome(id);
    while (fs::exists(path + ".pending")) {
      Lease claim;
      if (claim.acquire(path + ".live")) {
        claim.release();
        const auto text = complete(id, reason);
        if (!text.empty()) dialog(text);
        break;
      }
      std::this_thread::sleep_for(milliseconds(100));
    }
    return true;
  }
  if (argc != 2) return false;
  const bool clean = std::strcmp(argv[1], "--diagnostic-probe-clean") == 0;
  const bool after = std::strcmp(argv[1], "--diagnostic-probe-after") == 0;
  if (!clean && !after && std::strcmp(argv[1], "--diagnostic-probe") != 0) return false;
  const auto *test = std::getenv("BLENDITY_DIAGNOSTIC_TEST");
  const auto *prefs = std::getenv("BLENDITY_PREFS_DIR");
  const auto *project = std::getenv("BLENDITY_PROJECT");
  if (!test || std::strcmp(test, "1") != 0 || !prefs || !*prefs || !project || !*project) return true;
  if (fs::exists(fs::join(project, "Probe.scene"))) return true;
  begin();
  if (!clean) {
    interrupt_probe = !after;
    interrupt_after = after;
    save_probe();
    std::_Exit(74);  // The real save did not reach the worker.
  }
  finish();
  return true;
}

}  // namespace bl::diagnostics

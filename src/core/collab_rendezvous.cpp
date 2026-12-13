// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_rendezvous.h"
#include "collab_transport.h"
#include "core.h"

#include <algorithm>
#include <chrono>
#include <regex>
#include <condition_variable>
#include <deque>
#include <thread>
#ifdef _WIN32
#  define NOMINMAX
#  include <windows.h>
#  include <winhttp.h>
#else
#  include <cerrno>
#  include <cstdlib>
#  include <fcntl.h>
#  include <unistd.h>
#endif

namespace bl::collab {
namespace {
using Status = RendezvousStatus;
constexpr size_t limit = PeerTransport::max_invite;
const std::string root = "/v1/rooms";

bool hex(const std::string &s, size_t n) {
  return s.size() == n && s.find_first_not_of("0123456789abcdef") == std::string::npos;
}
bool sdp(const std::string &s) {
  return !s.empty() && s.size() <= limit && (s.rfind("v=0\r\n", 0) == 0 || s.rfind("v=0\n", 0) == 0) &&
         s.find("\nm=application ") != std::string::npos && std::none_of(s.begin(), s.end(), [](unsigned char c) {
           return c < 32 && c != '\n' && c != '\r' && c != '\t';
         });
}
bool origin_ok(const RendezvousEndpoint &e) {
  static const std::regex pattern(R"(^(https?)://([A-Za-z0-9.-]+|\[[A-Fa-f0-9:]+\])(:([0-9]{1,5}))?$)");
  std::smatch m;
  if (e.origin.size() > 320 || !std::regex_match(e.origin, m, pattern)) return false;
  if (m[4].matched && (std::stoi(m[4]) < 1 || std::stoi(m[4]) > 65535)) return false;
  return m[1] == "https" || (e.loopback_test && (m[2] == "127.0.0.1" || m[2] == "[::1]"));
}
struct Reply { int code = 0; std::string body; };
#ifdef _WIN32
struct Handle {
  HINTERNET value;
  ~Handle() { if (value) WinHttpCloseHandle(value); }
};
std::wstring wide(const std::string &s) { return {s.begin(), s.end()}; }
Reply exchange_http(const std::string &url, const std::string &method, const std::string &key, const std::string &data) {
  const auto address = wide(url);
  URL_COMPONENTS parts{};
  parts.dwStructSize = sizeof(parts);
  parts.dwHostNameLength = parts.dwUrlPathLength = DWORD(-1);
  if (!WinHttpCrackUrl(address.c_str(), 0, 0, &parts)) return {};
  const std::wstring host(parts.lpszHostName, parts.dwHostNameLength), path(parts.lpszUrlPath, parts.dwUrlPathLength);
  bool secure = parts.nScheme == INTERNET_SCHEME_HTTPS;
  Handle session{WinHttpOpen(L"Blendity", secure ? WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY : WINHTTP_ACCESS_TYPE_NO_PROXY,
                             nullptr, nullptr, 0)};
  if (!session.value || !WinHttpSetTimeouts(session.value, 2500, 2500, 2500, 2500)) return {};
  Handle conn{WinHttpConnect(session.value, host.c_str(), parts.nPort, 0)};
  if (!conn.value) return {};
  Handle req{WinHttpOpenRequest(conn.value, wide(method).c_str(), path.c_str(), nullptr, nullptr, nullptr,
                                secure ? WINHTTP_FLAG_SECURE : 0)};
  DWORD disabled = WINHTTP_DISABLE_REDIRECTS | WINHTTP_DISABLE_COOKIES | WINHTTP_DISABLE_AUTHENTICATION;
  if (!req.value || !WinHttpSetOption(req.value, WINHTTP_OPTION_DISABLE_FEATURE, &disabled, sizeof(disabled))) return {};
  const auto headers = wide("Content-Type: application/octet-stream\r\n" +
                            (key.empty() ? std::string{} : "Authorization: Bearer " + key + "\r\n"));
  if (!WinHttpSendRequest(req.value, headers.c_str(), DWORD(-1), data.empty() ? nullptr : const_cast<char *>(data.data()),
                          DWORD(data.size()), DWORD(data.size()), 0) || !WinHttpReceiveResponse(req.value, nullptr)) return {};
  DWORD code = 0, len = sizeof(code);
  if (!WinHttpQueryHeaders(req.value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                           nullptr, &code, &len, nullptr)) return {};
  Reply reply{int(code), {}};
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
  char buf[4096];
  while (std::chrono::steady_clock::now() < deadline) {
    DWORD got = 0;
    if (!WinHttpReadData(req.value, buf, sizeof(buf), &got) || reply.body.size() + got > limit) return {};
    if (!got) return reply;
    reply.body.append(buf, got);
  }
  return {};
}
#else
// curl reads the mailbox credential and the exact SDP from mode-0600 files. Neither appears in argv.
struct PrivateFile {
  char name[32] = "/tmp/blendity-rv-XXXXXX";
  bool created = false;
  bool write_data(const std::string &s) {
    int fd = mkstemp(name);
    if (fd < 0) return false;
    created = true;
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    size_t n = 0;
    while (n < s.size()) {
      ssize_t count = write(fd, s.data() + n, s.size() - n);
      if (count < 0 && errno == EINTR) continue;
      if (count <= 0) break;
      n += size_t(count);
    }
    return close(fd) == 0 && n == s.size();
  }
  ~PrivateFile() { if (created) unlink(name); }
};
Reply exchange_http(const std::string &url, const std::string &method, const std::string &key, const std::string &data) {
  PrivateFile header, payload;
  const bool secure = url.rfind("https://", 0) == 0;
  std::vector<std::string> args = {"curl", "--disable", "--silent", "--globoff", "--proto", secure ? "=https" : "=http",
      "--max-time", "5", "--max-filesize", std::to_string(limit), "--write-out", "%{http_code}", "--request", method,
      "--header", "Content-Type: application/octet-stream"};
  if (!secure) args.insert(args.end(), {"--noproxy", "*"});
  if (!key.empty()) {
    if (!header.write_data("Authorization: Bearer " + key + "\n")) return {};
    args.insert(args.end(), {"--header", "@" + std::string(header.name)});
  }
  if (!data.empty()) {
    if (!payload.write_data(data)) return {};
    args.insert(args.end(), {"--data-binary", "@" + std::string(payload.name)});
  } else if (method == "POST") {
    args.insert(args.end(), {"--data-binary", ""});
  }
  args.push_back(url);
  std::string bytes;
  std::atomic<bool> oversized{false};
  int rc = sys::run_streaming(args, [&](const std::string &chunk) {
    if (chunk.size() <= limit + 3 - bytes.size()) bytes += chunk;
    else oversized = true;
  }, &oversized, 6);
  if (rc != 0 || oversized || bytes.size() < 3) return {};
  const auto code = bytes.substr(bytes.size() - 3);
  if (code.find_first_not_of("0123456789") != std::string::npos) return {};
  bytes.resize(bytes.size() - 3);
  return {std::stoi(code), std::move(bytes)};
}
#endif

Status call(const std::string &origin, const std::string &method, const std::string &path,
            const std::string &key, const std::string &data, std::string &out) {
  out.clear();
  if (origin.empty()) return Status::invalid;
  Reply reply = exchange_http(origin + path, method, key, data);
  switch (reply.code) {
    case 200: case 201: out.swap(reply.body); return Status::ok;
    case 204: return Status::pending;
    case 404: return Status::missing;
    case 403: return Status::denied;
    case 429: return Status::full;
    case 400: case 409: case 413: return Status::invalid;
    default: return Status::failed;
  }
}
template<class Credentials>
Status allocate(const std::string &origin, const std::string &path, Credentials &out) {
  out = {};
  std::string wire;
  auto status = call(origin, "POST", path, {}, {}, wire);
  if (status != Status::ok) return status;
  if (wire.size() != 97 || wire[32] != '\n' || !hex(wire.substr(0, 32), 32) || !hex(wire.substr(33), 64))
    return Status::failed;
  out = {wire.substr(0, 32), wire.substr(33)};
  return Status::ok;
}
Status entry(const std::string &origin, const std::string &room, const std::string &id, const std::string &key,
             const std::string &method, const std::string &side, const std::string &data, std::string &out) {
  out.clear();
  if (!hex(room, 32) || !hex(id, 32) || !hex(key, 64) || (method == "PUT" && !sdp(data))) return Status::invalid;
  auto status = call(origin, method, root + "/" + room + "/requests/" + id + side, key, data, out);
  if (status == Status::ok && method == "GET" && !sdp(out)) {
    out.clear();
    return Status::failed;
  }
  return status;
}
}  // namespace

Rendezvous::Rendezvous(RendezvousEndpoint e) : origin_(origin_ok(e) ? std::move(e.origin) : std::string{}) {}
bool Rendezvous::valid() const { return !origin_.empty(); }
RendezvousStatus Rendezvous::create(RendezvousRoom &room) const { return allocate(origin_, root, room); }
RendezvousStatus Rendezvous::request(const std::string &room, RendezvousRequest &guest) const {
  guest = {};
  if (!hex(room, 32)) return Status::invalid;
  return allocate(origin_, root + "/" + room + "/requests", guest);
}
RendezvousStatus Rendezvous::next(const RendezvousRoom &room, std::string &id) const {
  id.clear();
  if (!hex(room.id, 32) || !hex(room.control, 64)) return Status::invalid;
  auto status = call(origin_, "GET", root + "/" + room.id + "/next", room.control, {}, id);
  if (status == Status::ok && !hex(id, 32)) {
    id.clear();
    return Status::failed;
  }
  return status;
}
RendezvousStatus Rendezvous::offer(const RendezvousRoom &r, const std::string &id, const std::string &s) const {
  std::string ignored;
  return entry(origin_, r.id, id, r.control, "PUT", "/offer", s, ignored);
}
RendezvousStatus Rendezvous::read_offer(const std::string &r, const RendezvousRequest &g, std::string &s) const {
  return entry(origin_, r, g.id, g.control, "GET", "/offer", {}, s);
}
RendezvousStatus Rendezvous::answer(const std::string &r, const RendezvousRequest &g, const std::string &s) const {
  std::string ignored;
  return entry(origin_, r, g.id, g.control, "PUT", "/answer", s, ignored);
}
RendezvousStatus Rendezvous::read_answer(const RendezvousRoom &r, const std::string &id, std::string &s) const {
  return entry(origin_, r.id, id, r.control, "GET", "/answer", {}, s);
}
RendezvousStatus Rendezvous::dismiss(const RendezvousRoom &r, const std::string &id) const {
  std::string ignored;
  return entry(origin_, r.id, id, r.control, "DELETE", "", {}, ignored);
}
RendezvousStatus Rendezvous::close(const RendezvousRoom &r) const {
  if (!hex(r.id, 32) || !hex(r.control, 64)) return Status::invalid;
  std::string ignored;
  return call(origin_, "DELETE", root + "/" + r.id, r.control, {}, ignored);
}
namespace {
enum class Op { offer, answer, dismiss };
struct Command { Op op; std::string id, data; };
}  // namespace

struct RendezvousPump::Impl {
  std::mutex mutex;
  std::condition_variable wake;
  std::deque<Command> commands;
  std::deque<RendezvousEvent> events;
  bool started = false, stopping = false, host = false;
  std::thread thread;
  // Below this line only the network thread accesses the state.
  RendezvousRoom room;
  RendezvousRequest guest;
  std::string announced;
  std::deque<std::string> waiting;
  bool got_offer = false;

  bool start(RendezvousEndpoint endpoint, std::string id, bool hosting) {
    Rendezvous client(std::move(endpoint));
    if (!client.valid() || (!hosting && !hex(id, 32))) return false;
    std::lock_guard<std::mutex> lock(mutex);
    if (started || stopping) return false;
    started = true;
    host = hosting;
    room.id = std::move(id);
    thread = std::thread([this, client = std::move(client)] { run(client); });
    return true;
  }
  bool queue(Op op, std::string id, std::string data = {}) {
    if (!hex(id, 32) || (op != Op::dismiss && !sdp(data))) return false;
    std::lock_guard<std::mutex> lock(mutex);
    if (!started || stopping || commands.size() >= 16 || host == (op == Op::answer)) return false;
    commands.push_back({op, std::move(id), std::move(data)});
    wake.notify_one();
    return true;
  }
  void stop() {
    std::lock_guard<std::mutex> lock(mutex);
    stopping = true;
    wake.notify_one();
  }
  void emit(RendezvousEventType type, const std::string &id, std::string s = {}, Status status = Status::ok) {
    std::lock_guard<std::mutex> lock(mutex);
    if (stopping) return;
    if (events.size() >= 32) {
      events.clear();
      events.push_back({RendezvousEventType::failed, {}, {}, Status::full});
      stopping = true;
      return;
    }
    events.push_back({type, id, std::move(s), status});
  }
  bool check(Status status, const std::string &id) {
    if (status == Status::ok) return true;
    emit(RendezvousEventType::failed, id, {}, status);
    return false;
  }
  bool command(const Rendezvous &client, const Command &c) {
    if (!host) {
      Status result = c.id == guest.id && got_offer ? client.answer(room.id, guest, c.data) : Status::invalid;
      check(result, c.id);
      return false;  // Answer is retained by the service for the host.
    }
    if (c.op == Op::dismiss) {
      auto result = client.dismiss(room, c.id);
      if (result != Status::missing) check(result, c.id);
      waiting.erase(std::remove(waiting.begin(), waiting.end(), c.id), waiting.end());
    } else if (c.id == announced && check(client.offer(room, c.id, c.data), c.id)) {
      waiting.push_back(c.id);
    } else if (c.id != announced) {
      check(Status::missing, c.id);
    }
    if (c.id == announced) announced.clear();
    return true;
  }
  bool poll_host(const Rendezvous &client) {
    std::string id;
    auto result = client.next(room, id);
    if (result != Status::ok && result != Status::pending) return check(result, {});
    if (id != announced) {
      if (!announced.empty()) check(Status::missing, announced);
      announced = id;
      if (!id.empty()) emit(RendezvousEventType::join_request, id);
    }
    if (waiting.empty()) return true;
    id = waiting.front();
    waiting.pop_front();
    std::string answer;
    result = client.read_answer(room, id, answer);
    if (result == Status::pending) waiting.push_back(id);
    else if (check(result, id)) emit(RendezvousEventType::answer, id, std::move(answer));
    return true;
  }
  bool poll_guest(const Rendezvous &client) {
    if (got_offer) return true;
    std::string offer;
    auto result = client.read_offer(room.id, guest, offer);
    if (result == Status::pending) return true;
    if (!check(result, guest.id)) return false;
    got_offer = true;
    emit(RendezvousEventType::offer, guest.id, std::move(offer));
    return true;
  }
  void run(const Rendezvous &client) {
    const auto result = host ? client.create(room) : client.request(room.id, guest);
    bool active = check(result, {});
    if (active) emit(RendezvousEventType::ready, room.id);
    while (active) {
      Command cmd{};
      bool received = false;
      {
        std::unique_lock<std::mutex> lock(mutex);
        wake.wait_for(lock, std::chrono::milliseconds(300), [&] { return stopping || !commands.empty(); });
        if (stopping) break;
        if (!commands.empty()) {
          cmd = std::move(commands.front());
          commands.pop_front();
          received = true;
        }
      }
      if (received) active = command(client, cmd);
      else active = host ? poll_host(client) : poll_guest(client);
    }
    stop();
    if (host && !room.control.empty()) client.close(room);
  }
};
RendezvousPump::RendezvousPump() : impl_(std::make_unique<Impl>()) {}
RendezvousPump::~RendezvousPump() {
  close();
  if (impl_->thread.joinable()) impl_->thread.join();
}
bool RendezvousPump::start_host(RendezvousEndpoint e) { return impl_->start(std::move(e), {}, true); }
bool RendezvousPump::start_guest(RendezvousEndpoint e, std::string id) {
  return impl_->start(std::move(e), std::move(id), false);
}
bool RendezvousPump::poll(RendezvousEvent &e) {
  std::lock_guard<std::mutex> lock(impl_->mutex);
  if (impl_->events.empty()) return false;
  e = std::move(impl_->events.front());
  impl_->events.pop_front();
  return true;
}
bool RendezvousPump::offer(std::string id, std::string s) { return impl_->queue(Op::offer, std::move(id), std::move(s)); }
bool RendezvousPump::answer(std::string id, std::string s) { return impl_->queue(Op::answer, std::move(id), std::move(s)); }
bool RendezvousPump::dismiss(std::string id) { return impl_->queue(Op::dismiss, std::move(id)); }
void RendezvousPump::close() { impl_->stop(); }

}  // namespace bl::collab

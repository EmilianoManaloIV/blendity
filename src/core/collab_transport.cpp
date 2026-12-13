// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_transport.h"
#include "net.h"
#ifdef BL_WITH_DATACHANNEL
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <unistd.h>
#endif
#include <rtc/rtc.h>
#include <rtc/version.h>
#if RTC_VERSION_MAJOR != 0 || RTC_VERSION_MINOR != 25 || RTC_VERSION_PATCH != 0
#error Blendity collaboration requires the libdatachannel 0.25.0 SDK
#endif
#include <array>
#include <deque>
#include <mutex>
#include <unordered_map>
#endif

namespace bl::collab {
struct PeerTransport::Impl {
  std::string peer;
  PeerState phase = PeerState::idle;
#ifdef BL_WITH_DATACHANNEL
  int pc = -1, dc = -1;
  bool offerer = false;
  bool complete = false, failed = false, ended = false;
  std::deque<std::string> messages;
  size_t queued = 0;
  static constexpr size_t budget = 1024 * 1024;

  // Library callbacks can overlap teardown. Resolve IDs under the same lock that retires them.
  static std::mutex mutex;
  static std::unordered_map<int, Impl *> active;
  static void RTC_API gathering(int id, rtcGatheringState state, void *) {
    std::lock_guard<std::mutex> lock(mutex);
    auto it = active.find(id);
    if (it != active.end()) it->second->complete = state == RTC_GATHERING_COMPLETE;
  }
  static void RTC_API changed(int id, rtcState state, void *) {
    std::lock_guard<std::mutex> lock(mutex);
    auto it = active.find(id);
    if (it == active.end()) return;
    if (state == RTC_FAILED) it->second->failed = true;
    if (state == RTC_CLOSED || state == RTC_DISCONNECTED) it->second->ended = true;
  }
  static void RTC_API message(int id, const char *bytes, int size, void *) {
    std::lock_guard<std::mutex> lock(mutex);
    auto it = active.find(id);
    if (it == active.end()) return;
    auto &p = *it->second;
    if (p.failed) return;
    if (size <= 0 || size_t(size) > max_message || p.queued + size_t(size) > budget ||
        p.messages.size() >= 256) {
      p.failed = true;
      return;
    }
    p.messages.emplace_back(bytes, size_t(size));
    p.queued += size_t(size);
  }
  bool start(const TransportOptions &opt, bool offer) {
    if (opt.ice_servers.size() > 8 || opt.bind_address.size() > 64 ||
        opt.bind_address.find('\0') != std::string::npos) return false;
    std::vector<const char *> servers;
    bool turn = false;
    for (const auto &s : opt.ice_servers) {
      bool relay = s.rfind("turn:", 0) == 0 || s.rfind("turns:", 0) == 0;
      if ((!relay && s.rfind("stun:", 0) != 0) || s.size() > 2048 || s.find('\0') != std::string::npos)
        return false;
      turn |= relay;
      servers.push_back(s.c_str());
    }
    if (opt.relay_only && !turn) return false;
    rtcConfiguration config{};
    config.disableAutoNegotiation = true;
    config.maxMessageSize = int(max_message);
    config.iceServers = servers.data();
    config.iceServersCount = int(servers.size());
    config.bindAddress = opt.bind_address.empty() ? nullptr : opt.bind_address.c_str();
    config.iceTransportPolicy = opt.relay_only ? RTC_TRANSPORT_POLICY_RELAY : RTC_TRANSPORT_POLICY_ALL;
    offerer = offer;
    pc = rtcCreatePeerConnection(&config);
    if (pc < 0) return false;
    rtcDataChannelInit init{};
    init.negotiated = init.manualStream = true;
    dc = rtcCreateDataChannelEx(pc, "blendity.collab.v1", &init);
    if (dc < 0) return false;
    {
      std::lock_guard<std::mutex> lock(mutex);
      active.emplace(pc, this);
      active.emplace(dc, this);
    }
    return rtcSetGatheringStateChangeCallback(pc, gathering) == 0 &&
           rtcSetStateChangeCallback(pc, changed) == 0 && rtcSetMessageCallback(dc, message) == 0;
  }
  ~Impl() {
    {
      std::lock_guard<std::mutex> lock(mutex);
      active.erase(pc);
      active.erase(dc);
    }
    if (dc >= 0) rtcDeleteDataChannel(dc);
    if (pc >= 0) rtcDeletePeerConnection(pc);
  }
#endif
};
#ifdef BL_WITH_DATACHANNEL
std::mutex PeerTransport::Impl::mutex;
std::unordered_map<int, PeerTransport::Impl *> PeerTransport::Impl::active;
#endif
PeerTransport::PeerTransport() : impl_(std::make_unique<Impl>()) {}
PeerTransport::~PeerTransport() = default;
bool PeerTransport::available() {
#ifdef BL_WITH_DATACHANNEL
  return true;
#else
  return false;
#endif
}
std::string PeerTransport::invite_digest(const std::string &s) {
  if (s.empty() || s.size() > max_invite || s.find('\0') != std::string::npos) return {};
  return net::sha256(s);
}
void PeerTransport::close() {
  impl_ = std::make_unique<Impl>();
  impl_->phase = PeerState::closed;
}
bool PeerTransport::host(const TransportOptions &options) {
  close();
#ifdef BL_WITH_DATACHANNEL
  if (impl_->start(options, true) && rtcSetLocalDescription(impl_->pc, "offer") == 0) {
    impl_->phase = PeerState::gathering;
    return true;
  }
  close();
#else
  (void)options;
#endif
  impl_->phase = PeerState::failed;
  return false;
}
bool PeerTransport::join(const std::string &offer, const std::string &digest, const TransportOptions &options) {
  close();
#ifdef BL_WITH_DATACHANNEL
  if (digest.size() == 64 && invite_digest(offer) == digest && impl_->start(options, false) &&
      rtcSetRemoteDescription(impl_->pc, offer.c_str(), "offer") == 0 &&
      rtcSetLocalDescription(impl_->pc, "answer") == 0) {
    impl_->peer = digest;
    impl_->phase = PeerState::gathering;
    return true;
  }
  close();
#else
  (void)offer; (void)digest; (void)options;
#endif
  impl_->phase = PeerState::failed;
  return false;
}
bool PeerTransport::approve_answer(const std::string &answer, const std::string &digest) {
#ifdef BL_WITH_DATACHANNEL
  if (state() != PeerState::awaiting_peer || digest.size() != 64 || invite_digest(answer) != digest) return false;
  if (rtcSetRemoteDescription(impl_->pc, answer.c_str(), "answer") < 0) {
    close();
    impl_->phase = PeerState::failed;
    return false;
  }
  impl_->peer = digest;
  return true;
#else
  (void)answer; (void)digest;
  return false;
#endif
}
std::string PeerTransport::local_invite() const {
#ifdef BL_WITH_DATACHANNEL
  {
    std::lock_guard<std::mutex> lock(Impl::mutex);
    if (!impl_->complete || impl_->failed || impl_->ended) return {};
  }
  std::array<char, max_invite + 1> buf{};
  if (rtcGetLocalDescription(impl_->pc, buf.data(), int(buf.size())) > 0) return buf.data();
#endif
  return {};
}
std::string PeerTransport::peer_id() const { return impl_->peer; }
PeerState PeerTransport::state() const {
#ifdef BL_WITH_DATACHANNEL
  if (impl_->dc >= 0) {
    {
      std::lock_guard<std::mutex> lock(Impl::mutex);
      if (impl_->failed) return PeerState::failed;
      if (impl_->ended) return PeerState::closed;
      if (!impl_->complete) return PeerState::gathering;
    }
    if (impl_->peer.empty()) return PeerState::awaiting_peer;
    if (rtcIsClosed(impl_->dc)) return PeerState::closed;
    return rtcIsOpen(impl_->dc) ? PeerState::connected : PeerState::connecting;
  }
#endif
  return impl_->phase;
}
SendResult PeerTransport::send(const std::string &bytes) {
  if (bytes.empty() || bytes.size() > max_message) return SendResult::invalid;
#ifdef BL_WITH_DATACHANNEL
  if (state() == PeerState::connected) {
    int pending = rtcGetBufferedAmount(impl_->dc);
    if (pending < 0) return SendResult::disconnected;
    if (size_t(pending) + bytes.size() > Impl::budget) return SendResult::busy;
    if (rtcSendMessage(impl_->dc, bytes.data(), int(bytes.size())) == 0) return SendResult::sent;
  }
#endif
  return SendResult::disconnected;
}
bool PeerTransport::receive(std::string &bytes) {
  bytes.clear();
#ifdef BL_WITH_DATACHANNEL
  std::lock_guard<std::mutex> lock(Impl::mutex);
  if (impl_->peer.empty() || impl_->failed || impl_->messages.empty()) return false;
  bytes = std::move(impl_->messages.front());
  impl_->messages.pop_front();
  impl_->queued -= bytes.size();
  return true;
#else
  return false;
#endif
}
namespace {
#ifdef BL_WITH_DATACHANNEL
#ifdef _WIN32
using Socket = SOCKET;
using SockLen = int;
constexpr Socket invalid_socket = INVALID_SOCKET;
#else
using Socket = int;
using SockLen = socklen_t;
constexpr Socket invalid_socket = -1;
#endif
bool datagram(Socket fd, const LanAddress &to, const std::string &bytes) {
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(to.port);
  if (!to.port || to.ipv4.size() > 15 || to.ipv4.find('\0') != std::string::npos ||
      inet_pton(AF_INET, to.ipv4.c_str(), &addr.sin_addr) != 1) return false;
  return sendto(fd, bytes.data(), int(bytes.size()), 0,
                reinterpret_cast<sockaddr *>(&addr), sizeof(addr)) == int(bytes.size());
}
#endif
}
struct LanSignaling::Impl {
  unsigned short port = 0;
#ifdef BL_WITH_DATACHANNEL
  Socket fd = invalid_socket;
  bool advertise = false;
#ifdef _WIN32
  bool winsock = false;
#endif
  ~Impl() {
#ifdef _WIN32
    if (fd != invalid_socket) closesocket(fd);
    if (winsock) WSACleanup();
#else
    if (fd != invalid_socket) ::close(fd);
#endif
  }
#endif
};
LanSignaling::LanSignaling() : impl_(std::make_unique<Impl>()) {}
LanSignaling::~LanSignaling() = default;
void LanSignaling::close() { impl_ = std::make_unique<Impl>(); }
unsigned short LanSignaling::port() const { return impl_->port; }
bool LanSignaling::open(bool advertise, unsigned short port_number) {
  close();
#ifdef BL_WITH_DATACHANNEL
  auto next = std::make_unique<Impl>();
#ifdef _WIN32
  WSADATA data{};
  if (WSAStartup(MAKEWORD(2, 2), &data) != 0) return false;
  next->winsock = true;
#endif
  next->fd = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (next->fd == invalid_socket) return false;
  int yes = 1;
  if (setsockopt(next->fd, SOL_SOCKET, SO_BROADCAST, reinterpret_cast<const char *>(&yes), sizeof(yes)) != 0)
    return false;
#ifdef _WIN32
  unsigned long nonblocking = 1;
  if (ioctlsocket(next->fd, FIONBIO, &nonblocking) != 0) return false;
#else
  if (fcntl(next->fd, F_SETFL, O_NONBLOCK) < 0) return false;
#endif
  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(advertise && !port_number ? discovery_port : port_number);
  SockLen length = sizeof(addr);
  if (bind(next->fd, reinterpret_cast<sockaddr *>(&addr), length) != 0 ||
      getsockname(next->fd, reinterpret_cast<sockaddr *>(&addr), &length) != 0) return false;
  next->port = ntohs(addr.sin_port);
  next->advertise = advertise;
  impl_ = std::move(next);
  return true;
#else
  (void)advertise; (void)port_number;
  return false;
#endif
}
bool LanSignaling::discover(const LanAddress &to) {
#ifdef BL_WITH_DATACHANNEL
  return impl_->port && datagram(impl_->fd, to, "BL0734?1");
#else
  (void)to;
  return false;
#endif
}
bool LanSignaling::send_invite(const LanAddress &to, const std::string &invite) {
#ifdef BL_WITH_DATACHANNEL
  return impl_->port && !invite.empty() && invite.size() <= PeerTransport::max_invite &&
         invite.find('\0') == std::string::npos && datagram(impl_->fd, to, "BL0734SD" + invite);
#else
  (void)to; (void)invite;
  return false;
#endif
}
LanEvent LanSignaling::poll(LanAddress &source, std::string &invite) {
  source = {};
  invite.clear();
#ifdef BL_WITH_DATACHANNEL
  if (!impl_->port) return LanEvent::none;
  std::array<char, PeerTransport::max_invite + 9> buf;
  sockaddr_in from{};
  SockLen len = sizeof(from);
  int count = int(recvfrom(impl_->fd, buf.data(), int(buf.size()), 0, reinterpret_cast<sockaddr *>(&from), &len));
  if (count < 8 || count >= int(buf.size())) return LanEvent::none;
  char address[INET_ADDRSTRLEN]{};
  if (!inet_ntop(AF_INET, &from.sin_addr, address, sizeof(address))) return LanEvent::none;
  LanAddress sender{address, ntohs(from.sin_port)};
  std::string packet(buf.data(), size_t(count));
  if (packet == "BL0734?1" && impl_->advertise) {
    datagram(impl_->fd, sender, "BL0734!1");
    source = sender;
    return LanEvent::requested;
  }
  if (packet == "BL0734!1") {
    source = sender;
    return LanEvent::discovered;
  }
  if (packet.compare(0, 8, "BL0734SD") == 0 && count > 8 && packet.find('\0') == std::string::npos) {
    invite = packet.substr(8);
    source = sender;
    return LanEvent::invite;
  }
#endif
  return LanEvent::none;
}
}  // namespace bl::collab

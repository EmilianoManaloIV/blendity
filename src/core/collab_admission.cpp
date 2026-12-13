// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_admission.h"
#include "net.h"

#include <array>
#include <cstdio>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <bcrypt.h>
#pragma comment(lib, "bcrypt.lib")
#endif

namespace bl::collab {
namespace {

bool random_bytes(std::array<unsigned char, 32> &bytes) {
#ifdef _WIN32
  return BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()),
                         BCRYPT_USE_SYSTEM_PREFERRED_RNG) == 0;
#else
  std::FILE *device = std::fopen("/dev/urandom", "rb");
  if (!device) return false;
  const bool ok = std::fread(bytes.data(), 1, bytes.size(), device) == bytes.size();
  std::fclose(device);
  return ok;
#endif
}

std::string from_hex(std::string_view hex) {
  const auto digit = [](char c) { return c >= 'a' ? c - 'a' + 10 : c - '0'; };
  std::string bytes;
  bytes.reserve(hex.size() / 2);
  for (size_t i = 0; i < hex.size(); i += 2)
    bytes.push_back(static_cast<char>((digit(hex[i]) << 4) | digit(hex[i + 1])));
  return bytes;
}

// RFC 2104 with SHA-256. The fixed-length key comes from an OS-generated code.
std::string hmac(std::string_view code, const std::string &message) {
  std::string key = from_hex(code);
  key.resize(64, '\0');
  std::string inner = key, outer = key;
  for (size_t i = 0; i < key.size(); ++i) {
    inner[i] ^= 0x36;
    outer[i] ^= 0x5c;
  }
  return net::sha256(outer + from_hex(net::sha256(inner + message)));
}

}  // namespace

std::string random_join_code() {
  std::array<unsigned char, 32> bytes{};
  if (!random_bytes(bytes)) return {};
  return net::sha256(std::string(reinterpret_cast<const char *>(bytes.data()), bytes.size()));
}

bool valid_join_code(std::string_view code) {
  if (code.size() != 64) return false;
  for (char c : code)
    if (!(c >= '0' && c <= '9') && !(c >= 'a' && c <= 'f')) return false;
  return true;
}

std::string admission_proof(std::string_view code, std::string_view session,
                            std::string_view offer, std::string_view answer, bool host) {
  if (!valid_join_code(code) || !valid_join_code(session) ||
      !valid_join_code(offer) || !valid_join_code(answer)) return {};
  // Hashes cover each complete SDP, including its DTLS fingerprint and fresh ICE credentials.
  std::string transcript = host ? "Blendity admission 1 host" : "Blendity admission 1 guest";
  transcript.append(session).append(offer).append(answer);
  return hmac(code, transcript);
}

bool proof_matches(std::string_view expected, std::string_view supplied) {
  if (!valid_join_code(expected) || !valid_join_code(supplied)) return false;
  unsigned difference = 0;
  for (size_t i = 0; i < expected.size(); ++i)
    difference |= static_cast<unsigned char>(expected[i] ^ supplied[i]);
  return difference == 0;
}

bool HostAdmission::start(AccessMode mode, size_t limit) {
  if (active() || !set_limit(limit)) return false;
  session_ = random_join_code();
  if (session_.empty()) return false;
  mode_ = mode;
  if (mode != AccessMode::Passcode || rotate_passcode()) return true;
  stop();
  return false;
}

bool HostAdmission::set_limit(size_t limit) {
  if (limit < minimum || limit > maximum) return false;
  limit_ = limit;
  return true;
}

void HostAdmission::stop() {
  session_.clear();
  passcode_.clear();
  invites_.clear();
}

void HostAdmission::expire(Clock::time_point now) {
  for (auto it = invites_.begin(); it != invites_.end();) {
    if (it->second <= now) it = invites_.erase(it);
    else ++it;
  }
}

std::string HostAdmission::issue_invite(Clock::time_point now) {
  expire(now);
  if (!active() || invites_.size() >= 32) return {};
  std::string code = random_join_code();
  if (code.empty() || !invites_.emplace(code, now + std::chrono::hours(24)).second) return {};
  return code;
}

void HostAdmission::revoke_invites() { invites_.clear(); }

bool HostAdmission::rotate_passcode() {
  if (!active() || mode_ != AccessMode::Passcode) return false;
  auto code = random_join_code();
  if (code.empty()) return false;
  passcode_ = std::move(code);
  return true;
}

bool HostAdmission::authenticate(std::string_view proof, std::string_view offer, std::string_view answer,
                                 Clock::time_point now, std::string &reply, AdmissionRole &role) {
  reply.clear();
  if (!active() || !valid_join_code(offer) || !valid_join_code(answer)) return false;
  expire(now);
  if (mode_ == AccessMode::Public && proof.empty()) {
    // The caller must deliver public offers through the authenticated HTTPS mailbox.
    reply = admission_proof(session_, session_, offer, answer, true);
    role = AdmissionRole::Viewer;
    return true;
  }
  if (mode_ == AccessMode::Passcode &&
      proof_matches(admission_proof(passcode_, session_, offer, answer, false), proof)) {
    reply = admission_proof(passcode_, session_, offer, answer, true);
    role = AdmissionRole::Viewer;
    return true;
  }
  for (auto it = invites_.begin(); it != invites_.end(); ++it) {
    if (!proof_matches(admission_proof(it->first, session_, offer, answer, false), proof)) continue;
    reply = admission_proof(it->first, session_, offer, answer, true);
    invites_.erase(it);
    role = AdmissionRole::Editor;
    return true;
  }
  return false;
}

}  // namespace bl::collab

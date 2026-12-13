// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_identity.h"
#include "../../extern/monocypher/optional/monocypher-ed25519.h"

#include <algorithm>
#include <cstring>

namespace bl::collab {
namespace {
const uint8_t *bytes(std::string_view s) {
  return reinterpret_cast<const uint8_t *>(s.empty() ? "" : s.data());
}

struct KeyPair {
  uint8_t secret[64], public_key[32];
  explicit KeyPair(std::string_view seed) {
    uint8_t copy[32];
    std::memcpy(copy, seed.data(), sizeof(copy));
    crypto_ed25519_key_pair(secret, public_key, copy);  // Upstream wipes copy.
  }
  ~KeyPair() { crypto_wipe(secret, sizeof(secret)); }
  KeyPair(const KeyPair &) = delete;
  KeyPair &operator=(const KeyPair &) = delete;
};

bool usable_point(const uint8_t *point) {
  // RFC 8032 encoded y must be below 2^255 - 19. The top bit is the sign of x.
  if ((point[31] & 127) == 127 && point[0] >= 237 &&
      std::all_of(point + 1, point + 31, [](uint8_t x) { return x == 255; })) return false;

  // Monocypher's cofactored verifier accepts low-order points. RFC 7748
  // section 6.1's all-zero check detects them using a public clamped scalar.
  // The input's curve membership is checked by crypto_ed25519_check.
  constexpr uint8_t scalar_input[32] = {};
  uint8_t montgomery[32], multiple[32];
  crypto_eddsa_to_x25519(montgomery, point);
  crypto_x25519(multiple, scalar_input, montgomery);
  return crypto_verify32(multiple, scalar_input) != 0;
}
}  // namespace

std::string identity_public_key(std::string_view seed) {
  if (seed.size() != 32) return {};
  KeyPair key(seed);
  return {reinterpret_cast<const char *>(key.public_key), sizeof(key.public_key)};
}
std::string identity_sign(std::string_view seed, std::string_view transcript) {
  if (seed.size() != 32 || transcript.size() > identity_transcript_limit) return {};
  KeyPair key(seed);
  std::string signature(64, '\0');
  crypto_ed25519_sign(reinterpret_cast<uint8_t *>(signature.data()), key.secret, bytes(transcript), transcript.size());
  return signature;
}
bool identity_verify(std::string_view public_key, std::string_view transcript, std::string_view signature) {
  if (public_key.size() != 32 || signature.size() != 64 || transcript.size() > identity_transcript_limit) return false;
  return usable_point(bytes(public_key)) && usable_point(bytes(signature)) &&
         crypto_ed25519_check(bytes(signature), bytes(public_key), bytes(transcript), transcript.size()) == 0;
}
}  // namespace bl::collab

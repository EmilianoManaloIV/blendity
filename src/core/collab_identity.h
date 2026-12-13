// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <cstddef>
#include <string>
#include <string_view>

namespace bl::collab {
inline constexpr std::size_t identity_transcript_limit = 64 * 1024;
// All parameters and results are exact binary bytes. A device generates its
// identity by supplying 32 OS-random bytes and imports it with the same seed.
// Only the caller owns seed storage. Empty output means invalid input.
std::string identity_public_key(std::string_view seed);
std::string identity_sign(std::string_view seed, std::string_view transcript);
bool identity_verify(std::string_view public_key, std::string_view transcript, std::string_view signature);
}  // namespace bl::collab

// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <map>
#include <string>

namespace bl { struct Json; }
namespace bl::ll125 {

// Strict document validation shared by bounded reference packets and hello parsing.
bool parse_document(const std::string &line, Json &j);

struct Offer {
  bool extended = false, ready = false;
  std::string peer, reason;
  std::map<std::string, int> features;
};

struct Decision {
  bool supported = false;
  std::string reason;
};

struct Binding {
  std::string peer, scene, session;
};

// Cache once per connection after the first complete line. Keep legacy gates separate.
Offer parse_offer(const std::string &hello);
Decision check(const Offer &offer, const std::string &feature, int version);

// Sender supplies a fresh session on reconnect or scene switch. No trailing newline.
std::string session_line(const Offer &offer, const Binding &binding);
bool matches(const Binding &active, const Binding &incoming);

}  // namespace bl::ll125

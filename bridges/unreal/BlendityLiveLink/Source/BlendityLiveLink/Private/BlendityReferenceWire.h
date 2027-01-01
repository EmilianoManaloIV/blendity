// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "BlendityProjectWire.h"

namespace blendity_link::project126 {
struct ReferenceDocument {
  static constexpr size_t limit = 8u << 20;
  static constexpr const char* end = "],\"deleted\":[]}";
  std::string bytes = "{\"complete\":false,\"rows\":[";
  size_t count = 0;
  std::string deleted;

  bool confirm(const std::string& target) {
    if (target.empty() || target.size() > limit || deleted.size() + target.size() + 1 >
        limit - bytes.size() - std::char_traits<char>::length(end)) return false;
    if (!deleted.empty()) deleted += ',';
    deleted += target;
    return true;
  }

  void finish() {
    bytes += "],\"deleted\":[";
    bytes += deleted;
    bytes += "]}";
  }

  bool add(const char* row, size_t size) {
    if (!size || size > limit || count == 65536 || size + deleted.size() + (count ? 1 : 0) > limit - bytes.size() - std::char_traits<char>::length(end))
      return false;
    if (count++) bytes += ',';
    bytes.append(row,size);
    return true;
  }
};

struct ReferenceTransfer {
  std::string pair, peer, session, document;
  uint64_t request = 0;
  size_t next = 0;

  // Exactly one grant per editor poll. Neither stale offsets nor a repeated
  // first poll can cause geometry from two captures to be spliced together.
  template<class Capture, class Encode>
  std::string reply(const State& state, const Json& binding, const Json& j, Capture capture, Encode encode) {
    if (state.mode.empty() || !state.scope(j) || !state.session(j,binding) ||
        j["t"].str != "referencePoll127" || j.obj.size() != 8 ||
        !j["offset"].integer_token || j["offset"].num >= ReferenceDocument::limit) return {};
    const auto ticket = decimal(j["request"].str);
    if (!ticket || ticket < request) return {};
    const auto offset = size_t(j["offset"].num);
    if (ticket != request) {
      if (offset) return {};
      *this = {};
      pair = state.pair;
      peer = binding["peer"].str;
      session = binding["session"].str;
      request = ticket;
      ReferenceDocument snapshot;
      if (!capture(snapshot)) return {};
      snapshot.finish();
      document = std::move(snapshot.bytes);
    }
    if (document.empty() || offset != next || pair != state.pair ||
        peer != binding["peer"].str || session != binding["session"].str) return {};
    const auto prefix = "{\"t\":\"referenceChunk127\",\"peer\":\"" + peer + "\",\"session\":\"" +
        session + "\",\"request\":\"" + std::to_string(request) + "\",\"total\":" +
        std::to_string(document.size()) + ",\"offset\":";
    std::string lines;
    for (unsigned n = 0; n < 16 && next < document.size(); ++n) {
      const auto length = std::min<size_t>(2048,document.size()-next);
      lines += prefix + std::to_string(next) + ",\"data\":\"" + encode(document.data()+next,length) + "\"}\n";
      next += length;
    }
    if (next == document.size()) std::string{}.swap(document);
    return lines;
  }
};
} // namespace blendity_link::project126

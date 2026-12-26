// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "../../scene/ll125/ll125_protocol.h"
#include <cstddef>
#include <cstdint>
#include <list>
#include <string>

namespace bl::net { class Server; }

namespace bl::ll125 {

// Framing and current session only. The dispatcher must check negotiated
// capabilities, outstanding receipts and edit permissions separately.
bool valid_return_line(const std::string &line, const Binding &active);

struct TransferLimits {
  size_t bytes = 64u << 20, jobs = 64, chunk = 65536;
};

struct TransferCursor {
  Binding binding;
  std::string key;
  uint64_t revision = 0;
  size_t total = 0, offset = 0;
  uint32_t crc = 0;
};

struct TransferChunk {
  TransferCursor cursor;
  size_t raw = 0;
  std::string codec, bin;
  std::string line() const;
};

// Single owner per peer and direction. Gate transport=1 and the inner feature
// before use. Prepare large payloads on a worker (push scans the input once).
class TransferQueue {
 public:
  explicit TransferQueue(Binding binding, TransferLimits limits = {});
  bool push(const std::string &key, uint64_t revision, const std::string &data, bool interactive = false);
  bool peek(TransferChunk &out) const;
  bool advance(const TransferChunk &sent);
  // On success report the framed bytes accepted, including bin count and newline.
  bool pump(net::Server &server, int client, size_t *wire_bytes = nullptr);

  // Receiver side. Complete is cleared on every call. Validate the inner
  // feature, ownership and committed revision separately before applying it.
  bool receive(const TransferChunk &part, std::string &complete);
  bool prefix(const std::string &key, TransferCursor &out) const;
  // On reconnect rebind both ends, then resume only from fresh receiver evidence.
  bool rebind(const Binding &fresh);
  bool resume(const TransferCursor &prefix);
  void cancel();
  void cancel(const std::string &key);
  size_t depth() const { return jobs_.size(); }
  size_t bytes() const { return bytes_; }

 private:
  struct Job {
    TransferCursor cursor;
    std::string data;
    bool interactive, incoming;
    uint32_t running = 0;
  };
  using Jobs = std::list<Job>;
  Jobs::const_iterator next() const;
  bool fits(size_t old, size_t total) const;
  Binding binding_;
  TransferLimits limits_;
  Jobs jobs_;
  size_t bytes_ = 0;
};

}  // namespace bl::ll125

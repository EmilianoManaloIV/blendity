// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_transport.h"
#include "../../core/net_server.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace bl::ll125 {
namespace {

uint32_t checksum(const std::string &data, uint32_t previous = 0) {
  static constexpr auto table = [] {
    std::array<uint32_t, 256> values{};
    for (uint32_t i = 0; i < 256; ++i) {
      uint32_t v = i;
      for (int j = 0; j < 8; ++j) v = (v >> 1) ^ ((v & 1) ? 0xedb88320u : 0u);
      values[i] = v;
    }
    return values;
  }();
  uint32_t v = ~previous;
  for (unsigned char c : data) v = table[(v ^ c) & 255] ^ (v >> 8);
  return ~v;
}

bool valid_key(const std::string &key) {
  return !key.empty() && key.size() <= 640 && key.find_first_not_of(
      "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-.:/") == std::string::npos;
}

bool same(const TransferCursor &a, const TransferCursor &b) {
  return matches(a.binding, b.binding) && a.key == b.key && a.revision == b.revision &&
         a.total == b.total && a.crc == b.crc;
}

bool decode(const TransferChunk &part, std::string &out) {
  if (part.codec == "raw") {
    if (part.bin.size() != part.raw) return false;
    out = part.bin;
    return true;
  }
  if (part.codec != "rle" || part.bin.size() >= part.raw || part.bin.size() % 2) return false;
  out.reserve(part.raw);
  for (size_t i = 0; i < part.bin.size(); i += 2) {
    const auto n = static_cast<unsigned char>(part.bin[i]);
    if (!n || n > part.raw - out.size()) return false;
    out.append(n, part.bin[i + 1]);
  }
  return out.size() == part.raw;
}

}  // namespace

std::string TransferChunk::line() const {
  const auto &c = cursor;
  if (!matches(c.binding, c.binding) || !valid_key(c.key) || (codec != "raw" && codec != "rle")) return {};
  return R"({"t":"ll125_chunk","peer":")" + c.binding.peer + R"(","scene":")" + c.binding.scene +
         R"(","session":")" + c.binding.session + R"(","key":")" + c.key +
         R"(","rev":")" + std::to_string(c.revision) + R"(","offset":)" + std::to_string(c.offset) +
         R"(,"total":)" + std::to_string(c.total) + R"(,"raw":)" + std::to_string(raw) +
         R"(,"codec":")" + codec + R"(","crc":)" + std::to_string(c.crc) + "}";
}

TransferQueue::TransferQueue(Binding binding, TransferLimits limits) : binding_(std::move(binding)) {
  limits_.bytes = std::min(limits_.bytes, limits.bytes);
  limits_.jobs = std::min(limits_.jobs, limits.jobs);
  limits_.chunk = std::min(limits_.chunk, limits.chunk);
}

bool TransferQueue::fits(size_t old, size_t total) const {
  return total && limits_.chunk && (old || depth() < limits_.jobs) &&
         total <= limits_.bytes - (bytes_ - old);
}

bool TransferQueue::push(const std::string &key, uint64_t revision, const std::string &data, bool interactive) {
  if (!matches(binding_, binding_) || !valid_key(key) || !revision) return false;
  auto it = std::find_if(jobs_.begin(), jobs_.end(), [&](const Job &j) { return j.cursor.key == key; });
  const bool replace = it != jobs_.end();
  if (replace && (it->incoming || revision <= it->cursor.revision)) return false;
  const size_t old = replace ? it->cursor.total : 0;
  if (!fits(old, data.size())) return false;
  TransferCursor cursor{binding_, key, revision, data.size(), 0, checksum(data)};
  if (replace) jobs_.erase(it);
  jobs_.push_back({std::move(cursor), data, interactive, false});
  bytes_ = bytes_ - old + data.size();
  return true;
}

TransferQueue::Jobs::const_iterator TransferQueue::next() const {
  auto first = jobs_.end();
  for (auto it = jobs_.begin(); it != jobs_.end(); ++it) {
    if (it->incoming) continue;
    if (it->interactive) return it;
    if (first == jobs_.end()) first = it;
  }
  return first;
}

bool TransferQueue::peek(TransferChunk &out) const {
  auto it = next();
  if (it == jobs_.end()) return false;
  const auto &c = it->cursor;
  const size_t n = std::min(limits_.chunk, c.total - c.offset);
  const char *p = it->data.data() + c.offset;
  std::string packed;
  for (size_t i = 0; i < n && packed.size() + 2 < n;) {
    size_t run = 1;
    while (run < 255 && i + run < n && p[i + run] == p[i]) ++run;
    packed += static_cast<char>(run);
    packed += p[i];
    i += run;
    if (i == n) {
      out = {c, n, "rle", std::move(packed)};
      return true;
    }
  }
  out = {c, n, "raw", std::string(p, n)};
  return true;
}

bool TransferQueue::advance(const TransferChunk &sent) {
  auto it = next();
  if (it == jobs_.end() || !same(it->cursor, sent.cursor) || it->cursor.offset != sent.cursor.offset ||
      sent.raw != std::min(limits_.chunk, sent.cursor.total - sent.cursor.offset)) return false;
  if (sent.cursor.offset + sent.raw == sent.cursor.total) cancel(sent.cursor.key);
  else resume({binding_, sent.cursor.key, sent.cursor.revision, sent.cursor.total,
               sent.cursor.offset + sent.raw, sent.cursor.crc});
  return true;
}

bool TransferQueue::pump(net::Server &server, int client) {
  TransferChunk part;
  return peek(part) && server.try_send_idle(client, part.line(), part.bin) && advance(part);
}

bool TransferQueue::receive(const TransferChunk &part, std::string &complete) {
  complete.clear();
  const auto &c = part.cursor;
  if (!matches(binding_, c.binding) || !valid_key(c.key) || !c.revision || c.offset >= c.total ||
      !part.raw || part.raw > limits_.chunk || part.raw > c.total - c.offset) return false;
  auto it = std::find_if(jobs_.begin(), jobs_.end(), [&](const Job &j) { return j.cursor.key == c.key; });
  const bool exists = it != jobs_.end();
  if (exists && (!it->incoming || c.revision < it->cursor.revision)) return false;
  const bool fresh = !exists || c.revision > it->cursor.revision;
  if (!fresh && !same(it->cursor, c)) return false;
  if (c.offset && (fresh || c.offset != it->cursor.offset)) return false;
  if (!fits(exists ? it->cursor.total : 0, c.total)) return false;
  std::string decoded;
  if (!decode(part, decoded)) return false;
  const auto crc = checksum(decoded, c.offset ? it->running : 0);
  const bool last = c.offset + part.raw == c.total;
  if (last && crc != c.crc) return false;
  if (!c.offset) {
    cancel(c.key);
    jobs_.push_back({c, {}, false, true});
    it = std::prev(jobs_.end());
    bytes_ += c.total;
    it->data.reserve(c.total);
  }
  it->data += decoded;
  it->running = crc;
  it->cursor.offset += part.raw;
  if (last) {
    complete = std::move(it->data);
    cancel(c.key);
  }
  return true;
}

bool TransferQueue::prefix(const std::string &key, TransferCursor &out) const {
  for (const auto &job : jobs_) {
    if (job.incoming && job.cursor.key == key) {
      out = job.cursor;
      return true;
    }
  }
  return false;
}

bool TransferQueue::rebind(const Binding &fresh) {
  if (!matches(fresh, fresh) || fresh.peer != binding_.peer || fresh.scene != binding_.scene ||
      fresh.session == binding_.session) return false;
  binding_ = fresh;
  for (auto &job : jobs_) {
    job.cursor.binding = fresh;
    if (!job.incoming) job.cursor.offset = 0;
  }
  return true;
}

bool TransferQueue::resume(const TransferCursor &prefix) {
  for (auto &job : jobs_) {
    if (!job.incoming && same(job.cursor, prefix) && prefix.offset < prefix.total) {
      job.cursor.offset = prefix.offset;
      return true;
    }
  }
  return false;
}

void TransferQueue::cancel() {
  jobs_.clear();
  bytes_ = 0;
}

void TransferQueue::cancel(const std::string &key) {
  for (auto it = jobs_.begin(); it != jobs_.end(); ++it) {
    if (it->cursor.key != key) continue;
    bytes_ -= it->cursor.total;
    jobs_.erase(it);
    return;
  }
}

}  // namespace bl::ll125

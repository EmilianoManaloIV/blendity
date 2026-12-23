// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_transport.h"
#include "../../core/net_server.h"

#include "../../core/json.h"

#include <charconv>
#include <cstring>
#include <set>
#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace bl::ll125 {
namespace {

// Same strict lexical checks as the private hello reader in
// scene/ll125/ll125_protocol.cpp, with the larger return-line ceiling.
bool utf8(const std::string &s) {
  for (size_t i = 0; i < s.size();) {
    unsigned c = (unsigned char)s[i++];
    if (c < 128) continue;
    if (c < 194 || c > 244) return false;
    int n = c < 224 ? 1 : c < 240 ? 2 : 3;
    unsigned code = c & (63u >> n);
    for (int j = 0; j < n; ++j) {
      if (i == s.size() || (s[i] & 192) != 128) return false;
      code = code * 64 + (s[i++] & 63);
    }
    if ((n == 2 && code < 2048) || (n == 3 && code < 65536) ||
        (code >= 0xd800 && code <= 0xdfff) || code > 0x10ffff) return false;
  }
  return true;
}

bool unicode_unit(const std::string &s, size_t &i, unsigned &code) {
  if (s.size() - i < 4) return false;
  const char *end = s.data() + i + 4;
  auto r = std::from_chars(s.data() + i, end, code, 16);
  i += 4;
  return r.ec == std::errc() && r.ptr == end;
}

bool quoted(const std::string &s, size_t &i) {
  while (i < s.size() && s[i] != '"') {
    if ((unsigned char)s[i] < 32) return false;
    if (s[i++] != '\\') continue;
    if (i == s.size() || !s[i] || !std::strchr("\"\\/bfnrtu", s[i])) return false;
    if (s[i++] != 'u') continue;
    unsigned code;
    if (!unicode_unit(s, i, code) || (code >= 0xdc00 && code <= 0xdfff)) return false;
    if (code < 0xd800 || code >= 0xdc00) continue;
    if (s.compare(i, 2, "\\u")) return false;
    i += 2;
    if (!unicode_unit(s, i, code) || code < 0xdc00 || code > 0xdfff) return false;
  }
  if (i == s.size()) return false;
  ++i;
  return true;
}

// Bound the tree before allocation. The shared reader accepts some non-JSON tokens and
// truncated containers, so require complete delimiters, valid escapes and JSON numbers here.
bool tokens(const std::string &s) {
  if (!utf8(s)) return false;
  int depth = 0;
  auto digit = [&](size_t i) { return i < s.size() && s[i] >= '0' && s[i] <= '9'; };
  for (size_t i = 0; i < s.size();) {
    char c = s[i++];
    if (c == '\r' && i == s.size()) continue;
    if (c == ' ' || c == '\t') continue;
    if (c == '{' || c == '[') {
      if (++depth > 10) return false;
    } else if (c == '}' || c == ']') {
      if (--depth < 0) return false;
    } else if (c == '"') {
      if (!quoted(s, i)) return false;
    } else if (c == '-' || digit(i - 1)) {
      if (c != '-') --i;
      if (!digit(i)) return false;
      if (s[i] == '0') {
        if (digit(++i)) return false;
      } else while (digit(i)) ++i;
      if (i < s.size() && s[i] == '.') {
        if (!digit(++i)) return false;
        while (digit(i)) ++i;
      }
      if (i < s.size() && (s[i] == 'e' || s[i] == 'E')) {
        ++i;
        if (i < s.size() && (s[i] == '+' || s[i] == '-')) ++i;
        if (!digit(i)) return false;
        while (digit(i)) ++i;
      }
    } else if (c == 't' && !s.compare(i, 3, "rue")) i += 3;
    else if (c == 'f' && !s.compare(i, 4, "alse")) i += 4;
    else if (c == 'n' && !s.compare(i, 3, "ull")) i += 3;
    else if (c != ',' && c != ':') return false;
  }
  return depth == 0;
}

bool unique(const Json &j) {
  std::set<std::string> keys;
  if (j.str.find('\0') != std::string::npos) return false;
  for (const auto &kv : j.obj)
    if (kv.first.find('\0') != std::string::npos || !keys.insert(kv.first).second || !unique(kv.second)) return false;
  for (const auto &v : j.arr) if (!unique(v)) return false;
  return true;
}

bool parse(const std::string &line, Json &j) {
  if (line.empty() || line.size() > 4096 || !tokens(line)) return false;
  JsonParser p{line.data(), line.data() + line.size()};
  j = p.value();
  p.ws();
  return p.ok && p.p == p.e && j.type == Json::Obj && unique(j);
}

bool feature_name(const std::string &s) {
  if (s.empty() || s.size() > 32) return false;
  for (char c : s) {
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) continue;
    if (c == '_' || c == '-' || c == '.' || c == ':') continue;
    return false;
  }
  return true;
}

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

bool valid_return_line(const std::string &line, const Binding &active) {
  Json j;
  if (!parse(line, j) || j["v"].number() != 1 || !feature_name(j["feature"].str) ||
      !matches(active, {j["peer"].str, j["scene"].str, j["session"].str})) return false;
  for (const auto &field : j.obj) {
    if (field.first == "bin" || (field.first == "version" && field.second.number() != 1)) return false;
  }
  if (j["t"].str == "ll125_proposal")
    return j["feature"].str == "edits" && j["kind"].str == "proposal" && j["changes"].size() > 0;
  if (j["t"].str != "ll125_ack" || j["owner"].str.empty() ||
      (j["status"].str != "applied" && j["status"].str != "rejected")) return false;
  const auto &revision = j["revision"].str;
  if (revision.empty() || revision.front() == '0') return false;
  uint64_t number;
  const auto end = revision.data() + revision.size();
  auto r = std::from_chars(revision.data(), end, number);
  return r.ec == std::errc() && r.ptr == end;
}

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

bool TransferQueue::pump(net::Server &server, int client, size_t *wire_bytes) {
  if (wire_bytes) *wire_bytes = 0;
  TransferChunk part;
  if (!peek(part)) return false;
  const auto line = part.line();
  if (!server.try_send_idle(client, line, part.bin) || !advance(part)) return false;
  // net_server.cpp frame() inserts ,"bin":N before the closing brace.
  if (wire_bytes)
    *wire_bytes = line.size() + 8 + std::to_string(part.bin.size()).size() + part.bin.size();
  return true;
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

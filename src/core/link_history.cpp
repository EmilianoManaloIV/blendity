// SPDX-License-Identifier: GPL-2.0-or-later
#include "link_history.h"
#include "link_history_path.h"
#include "net.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>

namespace bl {
namespace {

namespace disk = std::filesystem;
using Path = disk::path;
using Entries = std::vector<LinkHistoryEntry>;
constexpr std::uint64_t max_index = 64 * 1024 * 1024;
constexpr char index_name[] = "history-v1.index";

bool outside_imports(const Path &path) {
  for (const auto &part : path) {
    auto name = part.u8string();
    for (char &c : name)
      if (c >= 'A' && c <= 'Z') c = char(c + 'a' - 'A');
    while (!name.empty() && (name.back() == '.' || name.back() == ' ')) name.pop_back();
    if (name == "assets" || name == "content") return false;
  }
  return true;
}

bool cache_path(const std::string &root, Path &path) {
  if (root.empty() || root.find('\0') != std::string::npos) return false;
  try {
    path = disk::u8path(root);
  } catch (const disk::filesystem_error &) {
    return false;
  }
  if (!path.is_absolute() || !outside_imports(path)) return false;
  std::error_code ec;
  path = disk::weakly_canonical(path, ec);
  if (ec || path == path.root_path() || !outside_imports(path)) return false;
#ifdef _WIN32
  // A valid cache directory can still exceed MAX_PATH once a SHA-256
  // filename is appended. Extend the checked native path for all file I/O.
  const auto full = path.make_preferred().native();
  if (full.compare(0, 4, L"\\\\?\\") == 0) return true;
  if (full.compare(0, 2, L"\\\\") == 0)
    path = Path(L"\\\\?\\UNC\\" + full.substr(2));
  else
    path = Path(L"\\\\?\\" + full);
#endif
  return true;
}

bool valid(const ChangeRecord &change) {
  return !change.stream.empty() && change.revision && !change.content_id.empty();
}

auto locate(Entries &entries, const ChangeRecord &change) {
  return std::find_if(entries.begin(), entries.end(), [&](const LinkHistoryEntry &entry) {
    return entry.change.stream == change.stream && entry.change.revision == change.revision;
  });
}

bool load_bytes(const Path &path, std::uint64_t limit, std::string &out) {
  std::error_code ec;
  if (!disk::is_regular_file(disk::symlink_status(path, ec))) return false;
  const auto size = disk::file_size(path, ec);
  if (ec || !size || size > limit || size > out.max_size()) return false;
  std::ifstream file(path, std::ios::binary);
  if (!file) return false;
  out.resize(static_cast<size_t>(size));
  return file.read(out.data(), static_cast<std::streamsize>(size)) && file.peek() == EOF && !file.bad();
}

// Stage in the same directory so a failed write never truncates the live index.
bool publish(const Path &path, const std::string &data) {
  std::error_code ec;
  const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
  const Path temp = path.parent_path() / ("history.pending-" + std::to_string(stamp));
  if (!disk::create_directory(temp, ec)) return false;
  const auto staged = temp / "data";
  std::ofstream file(staged, std::ios::binary);
  file.write(data.data(), static_cast<std::streamsize>(data.size()));
  file.close();
  if (file) disk::rename(staged, path, ec);
  const bool ok = file && !ec;
  if (!ok) disk::remove(staged, ec);
  disk::remove(temp, ec);
  return ok;
}

bool save(const Path &root, const Entries &entries) {
  std::ostringstream body;
  body.imbue(std::locale::classic());
  body << "BLH1 " << entries.size() << '\n';
  for (const auto &entry : entries) {
    const auto &c = entry.change;
    body << std::quoted(c.stream) << ' ' << c.revision << ' ' << std::quoted(c.content_id)
         << ' ' << entry.sha256 << ' ' << entry.bytes << ' ' << entry.last_used << '\n';
  }
  const auto data = body.str();
  return body && data.size() <= max_index - 64 && publish(root / index_name, net::sha256(data) + data);
}

bool load_index(const Path &root, Entries &entries) {
  std::error_code ec;
  const auto path = root / index_name;
  if (disk::symlink_status(path, ec).type() == disk::file_type::not_found) return true;
  std::string data;
  if (!load_bytes(path, max_index, data) || data.size() <= 64) return false;
  const auto checksum = data.substr(0, 64);
  data.erase(0, 64);
  if (net::sha256(data) != checksum) return false;
  std::istringstream body(data);
  body.imbue(std::locale::classic());
  std::string magic;
  size_t count;
  if (!(body >> magic >> count) || magic != "BLH1") return false;
  std::set<std::pair<std::string, std::uint64_t>> seen;
  for (size_t i = 0; i < count; ++i) {
    LinkHistoryEntry entry;
    auto &c = entry.change;
    if (!(body >> std::quoted(c.stream) >> c.revision >> std::quoted(c.content_id)
               >> entry.sha256 >> entry.bytes >> entry.last_used)) return false;
    if (!valid(c) || !entry.bytes || !entry.last_used || entry.sha256.size() != 64 ||
        entry.sha256.find_first_not_of("0123456789abcdef") != std::string::npos ||
        !seen.emplace(c.stream, c.revision).second) return false;
    entries.push_back(std::move(entry));
  }
  body >> std::ws;
  return body.eof();
}

std::uint64_t next_use(const Entries &entries) {
  std::uint64_t latest = 0;
  for (const auto &entry : entries) latest = std::max(latest, entry.last_used);
  return latest + 1;
}

}  // namespace

std::filesystem::path history_cache_path(const std::string &root) {
  Path path;
  return cache_path(root, path) ? path : Path{};
}

bool LinkHistory::verify(const LinkHistoryEntry &entry, const std::string &payload) {
  return valid(entry.change) && !payload.empty() && payload.size() == entry.bytes &&
         net::sha256(payload) == entry.sha256;
}

bool LinkHistory::distinct_cache(const LinkHistory &other) const {
  Path local, copy;
  if (!cache_path(root_, local) || !cache_path(other.root_, copy)) return false;
  std::error_code ec;
  const bool same = disk::equivalent(local, copy, ec);
  return !ec && !same;
}

bool LinkHistory::list(std::vector<LinkHistoryEntry> &out) const {
  Path root;
  Entries entries;
  if (!cache_path(root_, root) || !load_index(root, entries)) return false;
  out.swap(entries);
  return true;
}

bool LinkHistory::store(const ChangeRecord &completed, const std::string &payload) {
  Path root;
  Entries entries;
  if (!valid(completed) || payload.empty() || !cache_path(root_, root) || !load_index(root, entries))
    return false;
  const auto digest = net::sha256(payload);
  const auto prior = locate(entries, completed);
  if (prior != entries.end() && (prior->change.content_id != completed.content_id ||
                                 prior->sha256 != digest || prior->bytes != payload.size())) return false;

  std::error_code ec;
  const auto blob = root / (digest + ".blob");
  const bool missing = disk::symlink_status(blob, ec).type() == disk::file_type::not_found;
  if (missing) {
    if (prior != entries.end()) return false;
    disk::create_directories(root, ec);
    if (ec || !publish(blob, payload)) return false;
  }
  std::string stored;
  if (!load_bytes(blob, payload.size(), stored) || stored != payload) {
    if (missing) disk::remove(blob, ec);
    return false;
  }
  if (prior != entries.end()) return true;
  const auto order = next_use(entries);
  entries.push_back({completed, digest, payload.size(), order});
  if (order && save(root, entries)) return true;
  if (missing) disk::remove(blob, ec);
  return false;
}

bool LinkHistory::read(const ChangeRecord &change, std::string &out) {
  Path root;
  Entries entries;
  if (!cache_path(root_, root) || !load_index(root, entries)) return false;
  const auto entry = locate(entries, change);
  if (entry == entries.end() || entry->change.content_id != change.content_id) return false;
  std::string payload;
  if (!load_bytes(root / (entry->sha256 + ".blob"), entry->bytes, payload) ||
      !verify(*entry, payload)) return false;
  entry->last_used = next_use(entries);
  if (!entry->last_used || !save(root, entries)) return false;
  out.swap(payload);
  return true;
}

bool LinkHistory::erase(const ChangeRecord &change) {
  Path root;
  Entries entries;
  if (!cache_path(root_, root) || !load_index(root, entries)) return false;
  const auto entry = locate(entries, change);
  if (entry == entries.end() || entry->change.content_id != change.content_id) return false;
  const auto removed = *entry;
  entries.erase(entry);
  for (const auto &other : entries)
    if (other.sha256 == removed.sha256) return save(root, entries);

  const auto blob = root / (removed.sha256 + ".blob");
  std::error_code ec;
  const auto status = disk::symlink_status(blob, ec);
  if (status.type() == disk::file_type::not_found) return save(root, entries);
  if (!disk::is_regular_file(status) || !save(root, entries)) return false;
  if (disk::remove(blob, ec) || !ec) return true;
  // Keep the entry available for retry if an open handle blocked expiry.
  entries.push_back(removed);
  save(root, entries);
  return false;
}

}  // namespace bl

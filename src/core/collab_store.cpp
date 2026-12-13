// SPDX-License-Identifier: GPL-2.0-or-later
#include "collab_store.h"
#include "net.h"
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <set>
#include <stdexcept>
#include <string_view>
#include <tuple>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <io.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace bl::collab {
namespace {
namespace fs = std::filesystem;
using Path = fs::path;
constexpr size_t snapshot_limit = 256u << 20, manifest_limit = 16u << 20;
constexpr size_t key_limit = 4096, record_limit = 100000, history_limit = 100000;
constexpr size_t draft_limit = (32u << 20) + 64;

void require(bool valid, const char *why) {
  if (!valid) throw std::runtime_error(why);
}
template<class F> bool checked(std::string &error, F fn) {
  error.clear();
  try { fn(); return true; }
  catch (const std::exception &ex) { error = ex.what(); return false; }
}
void check_id(const std::string &id) {
  require(id.size() == 64 && id.find_first_not_of("0123456789abcdef") == id.npos, "Invalid revision or blob hash");
}
Path store_absolute_path(const Path &path) {
#ifdef _WIN32
  const auto &input = path.native();
  if (input.compare(0, 4, L"\\\\?\\") == 0) return path;
  const auto full = (path.is_absolute() ? path : fs::absolute(path)).lexically_normal().make_preferred().native();
  // Native publishing adds a content hash to the local path. Use the extended
  // form so a nested View does not depend on the machine's MAX_PATH setting.
  if (full.compare(0, 2, L"\\\\") == 0) return Path(L"\\\\?\\UNC\\" + full.substr(2));
  return Path(L"\\\\?\\" + full);
#else
  return fs::absolute(path);
#endif
}

void sync_dir(const Path &path) {
#ifndef _WIN32
  int fd = ::open(path.c_str(), O_RDONLY | O_DIRECTORY);
  require(fd >= 0, "Cannot open storage directory");
  int result = fsync(fd);
  close(fd);
  require(result == 0, "Cannot flush storage directory");
#else
  (void)path; // MoveFileExW below requests write-through publication.
#endif
}
// Persist each newly created entry in its containing directory, including
// missing ancestors above the metadata directory.
void create_store_root(const Path &root) {
  std::vector<Path> missing;
  Path current = root;
  while (!fs::exists(current)) {
    require(current.has_relative_path(), "Storage volume is unavailable");
    missing.push_back(current);
    current = current.parent_path();
  }
  // A prior attempt may have stopped between mkdir and its parent flush.
  if (current.has_relative_path()) sync_dir(current.parent_path());
  for (auto it = missing.rbegin(); it != missing.rend(); ++it) {
    fs::create_directory(*it);
    sync_dir(it->parent_path());
  }
}
// OS-held writer lock disappears on process exit, including an interrupted commit.
struct Writer {
#ifdef _WIN32
  HANDLE handle;
  explicit Writer(const Path &root) {
    handle = CreateFileW((root / "lock").c_str(), GENERIC_WRITE, 0, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    require(handle != INVALID_HANDLE_VALUE, "Store busy or inaccessible");
  }
  ~Writer() { CloseHandle(handle); }
#else
  int fd;
  explicit Writer(const Path &root) {
    fd = ::open((root / "lock").c_str(), O_CREAT | O_RDWR | O_CLOEXEC, 0600);
    require(fd >= 0, "Cannot open store lock");
    if (flock(fd, LOCK_EX | LOCK_NB)) { close(fd); throw std::runtime_error("Store busy"); }
  }
  ~Writer() { close(fd); }
#endif
};
std::string load_file(const Path &path, size_t limit) {
  std::ifstream file(path, std::ios::binary | std::ios::ate);
  auto n = file.tellg();
  require(n >= 0 && uint64_t(n) <= limit, "Missing or oversized store object");
  std::string bytes(size_t(n), '\0');
  file.seekg(0);
  require(bool(file.read(bytes.data(), n)), "Cannot read store object");
  return bytes;
}
// All writers hold Writer. An interrupted temporary is safely reused on the next write.
void publish(const Path &path, const std::string &bytes) {
  Path temp = path.parent_path() / "pending";
#ifdef _WIN32
  FILE *file = _wfopen(temp.c_str(), L"wb");
#else
  FILE *file = fopen(temp.c_str(), "wb");
#endif
  require(file != nullptr, "Cannot create temporary object");
  bool ok = fwrite(bytes.data(), 1, bytes.size(), file) == bytes.size() && fflush(file) == 0;
#ifdef _WIN32
  ok = ok && _commit(_fileno(file)) == 0;
#else
  ok = ok && fsync(fileno(file)) == 0;
#endif
  ok = fclose(file) == 0 && ok;
  require(ok, "Cannot flush temporary object");
#ifdef _WIN32
  require(MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0,
          "Cannot publish store object");
#else
  fs::rename(temp, path);
  sync_dir(path.parent_path());
#endif
}
void sync_objects(const Path &root) {
  // Reused objects may have been renamed just before a prior process stopped.
  sync_dir(root / "blobs");
  sync_dir(root / "revisions");
}
void publish_head(const Path &root, const std::string &id) {
  sync_objects(root);
  publish(root / "HEAD", id);
}
std::string disk_head(const Path &root) {
  if (!fs::exists(root / "HEAD")) return {};
  auto id = load_file(root / "HEAD", 64);
  check_id(id);
  return id;
}
std::string object(const Path &dir, const std::string &id, size_t limit) {
  check_id(id);
  auto bytes = load_file(dir / id, limit);
  require(net::sha256(bytes) == id, "Store object hash mismatch");
  return bytes;
}
void save_object(const Path &dir, const std::string &id, const std::string &bytes) {
  if (!fs::exists(dir / id)) publish(dir / id, bytes);
  else require(load_file(dir / id, bytes.size()) == bytes, "Existing store object differs");
}
void number(std::string &bytes, size_t value) {
  for (int shift = 24; shift >= 0; shift -= 8) bytes.push_back(char((value >> shift) & 255));
}
struct Cursor {
  const std::string &bytes;
  size_t at = 0;
  std::string take(size_t n) {
    require(n <= bytes.size() - at, "Truncated revision");
    auto value = bytes.substr(at, n);
    at += n;
    return value;
  }
  size_t count() {
    size_t n = 0;
    for (unsigned char c : take(4)) n = n * 256 + c;
    return n;
  }
};
using Parents = std::vector<std::string>;
struct Manifest { Parents parents; RecordMap hashes; };
Manifest manifest(const Path &root, const std::string &id) {
  auto bytes = object(root / "revisions", id, manifest_limit);
  Cursor cur{bytes};
  require(cur.take(4) == "BCR1", "Unknown revision format");
  size_t np = cur.count();
  require(np <= 2, "Too many parents");
  Manifest m;
  for (size_t i = 0; i < np; ++i) {
    auto parent = cur.take(64);
    check_id(parent);
    require(m.parents.empty() || parent != m.parents.front(), "Duplicate parent");
    m.parents.push_back(parent);
  }
  size_t count = cur.count();
  require(count <= record_limit, "Too many records");
  for (size_t i = 0; i < count; ++i) {
    size_t n = cur.count();
    require(n && n <= key_limit, "Invalid key length");
    auto key = cur.take(n), hash = cur.take(64);
    check_id(hash);
    require(m.hashes.empty() || key > m.hashes.rbegin()->first, "Unordered revision keys");
    m.hashes.emplace_hint(m.hashes.end(), std::move(key), std::move(hash));
  }
  require(cur.at == bytes.size(), "Trailing revision bytes");
  return m;
}
Revision read(const Path &root, const std::string &id) {
  auto m = manifest(root, id);
  size_t remaining = snapshot_limit;
  for (auto &entry : m.hashes) {
    auto value = object(root / "blobs", entry.second, remaining);
    remaining -= value.size();
    entry.second = std::move(value);
  }
  return {id, std::move(m.parents), std::move(m.hashes)};
}
std::string encode(const Parents &parents, const RecordMap &records, std::vector<std::string> &hashes) {
  require(parents.size() <= 2 && (parents.size() != 2 || parents[0] != parents[1]), "Invalid parents");
  require(records.size() <= record_limit, "Too many records");
  std::string bytes = "BCR1";
  number(bytes, parents.size());
  for (const auto &p : parents) { check_id(p); bytes += p; }
  number(bytes, records.size());
  size_t remaining = snapshot_limit;

  for (const auto &[key, value] : records) {
    require(!key.empty() && key.size() <= key_limit, "Invalid key length");
    require(value.size() <= remaining, "Snapshot too large");
    remaining -= value.size();
    require(bytes.size() + 68 + key.size() <= manifest_limit, "Manifest too large");
    number(bytes, key.size());
    bytes += key;
    hashes.push_back(net::sha256(value));
    bytes += hashes.back();
  }
  return bytes;
}
std::string save(const Path &root, const Parents &parents, const RecordMap &records, const std::string *expected) {
  std::vector<std::string> hashes;
  auto bytes = encode(parents, records, hashes);
  auto id = net::sha256(bytes);
  require(!expected || *expected == id, "Imported revision hash mismatch");
  for (const auto &p : parents) manifest(root, p);
  size_t i = 0;
  for (const auto &entry : records) save_object(root / "blobs", hashes[i++], entry.second);
  save_object(root / "revisions", id, bytes);
  return id;
}

using Graph = std::map<std::string, Parents>;
Graph ancestors(const Path &root, const std::string &tip) {
  Graph graph;
  Parents pending{tip};
  while (!pending.empty()) {
    auto id = std::move(pending.back());
    pending.pop_back();
    if (graph.count(id)) continue;
    require(graph.size() < history_limit, "Revision history limit exceeded");
    auto parents = manifest(root, id).parents;
    pending.insert(pending.end(), parents.begin(), parents.end());
    graph.emplace(std::move(id), std::move(parents));
  }
  return graph;
}
Parents common_bases(const Path &root, const std::string &a, const std::string &b) {
  auto left = ancestors(root, a);
  if (left.count(b)) return {b};
  auto right = ancestors(root, b);
  if (right.count(a)) return {a};
  std::set<std::string> best;
  for (const auto &entry : left) if (right.count(entry.first)) best.insert(entry.first);
  for (const auto &entry : left) if (right.count(entry.first))
    for (const auto &p : entry.second) best.erase(p);
  return Parents(best.begin(), best.end());
}


bool markdown(const std::string &key) {
  if (key.compare(0, 6, "notes/") && key.compare(0, 5, "docs/")) return false;
  auto ext = key.substr(key.size() - 3);
  return ext == ".md" || ext == ".MD" || ext == ".Md" || ext == ".mD";
}
using Lines = std::vector<std::string_view>;
bool lines(const std::string &s, Lines &out) {
  if (s.find('\0') != s.npos || s.size() > (4u << 20)) return false;
  for (size_t p = 0; p < s.size();) {
    if (out.size() >= 65536) return false;
    size_t q = s.find('\n', p);
    q = q == s.npos ? s.size() : q + 1;
    out.emplace_back(s.data() + p, q - p);
    p = q;
  }
  return true;
}
struct Edit {
  size_t begin, end;
  Lines replacement;
};
// Trim matching ends before bounded longest-common-subsequence alignment.
// Preserve delimiters in each line so CRLF and the final newline round-trip.
bool edits(const Lines &base, const Lines &side, std::vector<Edit> &out) {
  size_t first = 0, be = base.size(), se = side.size();
  while (first < be && first < se && base[first] == side[first]) ++first;
  while (be > first && se > first && base[be-1] == side[se-1]) { --be; --se; }
  size_t n = be - first, m = se - first;
  if ((n+1) > 4000000 / (m+1)) return false;
  std::vector<uint32_t> matrix((n+1)*(m+1));
  auto cell = [&](size_t i, size_t j) -> uint32_t& { return matrix[i*(m+1)+j]; };
  for (size_t i = n; i-- > 0;) for (size_t j = m; j-- > 0;)
    cell(i,j) = base[first+i] == side[first+j] ? 1 + cell(i+1,j+1) : std::max(cell(i+1,j), cell(i,j+1));
  size_t i = 0, j = 0;
  while (i < n || j < m) {
    if (i < n && j < m && base[first+i] == side[first+j]) { ++i; ++j; continue; }
    size_t start = i, from = j;
    while (i < n || j < m) {
      if (i < n && j < m && base[first+i] == side[first+j]) break;
      if (i < n && (j == m || cell(i+1,j) >= cell(i,j+1))) ++i;
      else ++j;
    }
    out.push_back({first+start, first+i, Lines(side.begin()+first+from, side.begin()+first+j)});
  }
  return true;
}
Value merge_text(const std::string &base, const std::string &local, const std::string &remote) {
  Lines b,l,r;
  std::vector<Edit> changes;
  if (!lines(base,b) || !lines(local,l) || !lines(remote,r) ||
      !edits(b,l,changes) || !edits(b,r,changes)) return {};
  std::sort(changes.begin(), changes.end(), [](const Edit &a, const Edit &z) {
    return std::tie(a.begin,a.end) < std::tie(z.begin,z.end);
  });
  std::string merged;
  size_t pos = 0;
  const Edit *last = nullptr;
  for (const Edit &edit : changes) {
    if (last && edit.begin == last->begin && edit.end == last->end) {
      if (edit.replacement != last->replacement) return {};
      continue;
    }
    if (edit.begin < pos) return {};
    while (pos < edit.begin) merged += b[pos++];
    for (auto line : edit.replacement) merged += line;
    pos = edit.end;
    last = &edit;
  }
  while (pos < b.size()) merged += b[pos++];
  return merged;
}
const std::string *lookup(const RecordMap &records, const std::string &key) {
  auto it = records.find(key);
  return it == records.end() ? nullptr : &it->second;
}
bool same(const std::string *a, const std::string *b) { return a == b || (a && b && *a == *b); }
Value original(const std::string *s) { return s ? Value(*s) : Value{}; }
MergeResult preview(const Path &root, const std::string &local, const std::string &remote) {
  auto theirs = read(root, remote);
  MergeResult result;
  result.local = local;
  result.remote = remote;
  if (local == remote || std::find(theirs.parents.begin(), theirs.parents.end(), local) != theirs.parents.end())
    result.bases = {local};
  else if (!local.empty())
    result.bases = common_bases(root, local, remote);
  if (!result.bases.empty()) result.base = result.bases.front();
  if (result.base == local) { result.records = std::move(theirs.records); return result; }
  auto ours = read(root, local);
  if (result.base == remote) { result.records = std::move(ours.records); return result; }
  RecordMap base;
  if (!result.base.empty()) base = read(root, result.base).records;
  // Criss-cross history can have several equally recent bases. Merge a key
  // normally only when those bases agree on its value.
  std::set<std::string> ambiguous;
  for (size_t i = 1; i < result.bases.size(); ++i) {
    auto other = read(root, result.bases[i]);
    for (const auto &entry : base)
      if (!same(&entry.second, lookup(other.records, entry.first))) ambiguous.insert(entry.first);
    for (const auto &entry : other.records)
      if (!base.count(entry.first)) ambiguous.insert(entry.first);
  }
  std::set<std::string> keys;
  for (auto *map : {&base, &ours.records, &theirs.records})
    for (const auto &entry : *map) keys.insert(entry.first);
  for (const auto &key : keys) {
    auto b = lookup(base,key), l = lookup(ours.records,key), r = lookup(theirs.records,key);
    const std::string *chosen = l;
    if (ambiguous.count(key) && !same(l,r)) {
      result.conflicts.emplace(key, Conflict{original(b), original(l), original(r)});
    }
    else if (same(l,b)) chosen = r;
    else if (!same(r,b) && !same(l,r)) {
      Value combined;
      if (markdown(key) && b && l && r) combined = merge_text(*b,*l,*r);
      if (combined) { result.records.emplace(key,std::move(*combined)); continue; }
      result.conflicts.emplace(key,Conflict{original(b),original(l),original(r)});
    }
    if (chosen) result.records.emplace(key,*chosen);
  }
  return result;
}
} // namespace

std::string revision_id(const std::vector<std::string> &parents, const RecordMap &records) {
  std::vector<std::string> hashes;
  try { return net::sha256(encode(parents, records, hashes)); }
  catch (const std::exception &) { return {}; }
}
Store::Store(std::filesystem::path root) : root_(std::move(root)) {}
bool Store::open(std::string &error) {
  opened_ = false;
  return checked(error, [&] {
    require(!root_.empty(), "Missing store directory");
    root_ = store_absolute_path(root_);
    create_store_root(root_);
    Writer lock(root_);
    fs::create_directories(root_ / "blobs");
    fs::create_directories(root_ / "revisions");
    sync_dir(root_);
    auto current = disk_head(root_);
    if (!current.empty()) read(root_, current);
    head_ = std::move(current);
    opened_ = true;
  });
}
bool Store::commit(const RecordMap &records, Revision &out, std::string &error) {
  return checked(error, [&] {
    require(opened_, "Open store first");
    Writer lock(root_);
    require(disk_head(root_) == head_, "Store head changed; reopen");
    Parents parents;
    if (!head_.empty()) parents.push_back(head_);
    Revision next{save(root_, parents, records, nullptr), parents, records};
    publish_head(root_, next.id);
    head_ = next.id;
    out = std::move(next);
  });
}
bool Store::read_revision(const std::string &id, Revision &out, std::string &error) const {
  return checked(error, [&] { require(opened_, "Open store first"); out = read(root_, id); });
}
bool Store::read_parents(const std::string &id, std::vector<std::string> &out, std::string &error,
                         const std::string &project) const {
  return checked(error, [&] {
    require(opened_, "Open store first");
    auto entry = manifest(root_, id);
    if (!project.empty()) {
      const auto project_id = entry.hashes.find("project/id");
      require(project_id != entry.hashes.end() && project_id->second == net::sha256(project),
              "Revision belongs to another project");
    }
    out = std::move(entry.parents);
  });
}
bool Store::read_draft(std::string &bytes, std::string &error) const {
  return checked(error, [&] {
    require(opened_, "Open store first");
    const Path draft = root_ / "EDIT_DRAFT";
    bytes = fs::exists(draft) ? load_file(draft, draft_limit) : std::string{};
  });
}
bool Store::write_draft(const std::string &bytes, const std::string &expected, std::string &error) {
  return checked(error, [&] {
    require(opened_ && bytes.size() <= draft_limit, "Guest draft is unavailable or oversized");
    Writer lock(root_);
    require(disk_head(root_) == head_, "Store head changed; reopen");
    const Path draft = root_ / "EDIT_DRAFT";
    require((fs::exists(draft) ? load_file(draft, draft_limit) : std::string{}) == expected,
            "Guest draft changed; reopen this project copy");
    publish(draft, bytes);
  });
}
bool Store::import_revision(const Revision &revision, std::string &error) {
  return checked(error, [&] {
    require(opened_, "Open store first");
    check_id(revision.id);
    Writer lock(root_);
    save(root_, revision.parents, revision.records, &revision.id);
    sync_objects(root_);
  });
}
bool Store::merge(const std::string &remote, MergeResult &out, std::string &error) const {
  return checked(error, [&] {
    require(opened_, "Open store first");
    out = preview(root_, head_, remote);
  });
}
bool Store::resolve(const MergeResult &plan, const std::map<std::string, Value> &choices,
                    Revision &out, std::string &error) {
  return checked(error, [&] {
    require(opened_, "Open store first");
    Writer lock(root_);
    require(plan.local == head_ && disk_head(root_) == head_, "Stale merge preview");
    auto current = preview(root_, head_, plan.remote);
    require(choices.size() == current.conflicts.size(), "Choose a value for every conflict");
    for (const auto &[key, choice] : choices) {
      require(current.conflicts.count(key) != 0, "Unknown conflict key");
      if (choice) current.records[key] = *choice;
      else current.records.erase(key);
    }
    Revision next;
    next.records = std::move(current.records);
    if (current.base == head_ || current.base == plan.remote) {
      next.id = current.base == head_ ? plan.remote : head_;
      next.parents = manifest(root_, next.id).parents;
    } else {
      next.parents = {head_, plan.remote};
      next.id = save(root_, next.parents, next.records, nullptr);
    }
    if (next.id != head_) publish_head(root_, next.id);
    head_ = next.id;
    out = std::move(next);
  });
}
bool Store::reconcile(const std::string &expected_local, const std::string &remote, const RecordMap &records,
                      Revision &out, std::string &error) {
  return checked(error, [&] {
    require(opened_, "Open store first");
    Writer lock(root_);
    require(expected_local == head_ && disk_head(root_) == head_, "Stale reconciliation");
    require(expected_local != remote, "Reconciliation requires distinct parents");
    read(root_, expected_local);
    read(root_, remote);
    Parents parents{expected_local, remote};
    Revision next{save(root_, parents, records, nullptr), parents, records};
    publish_head(root_, next.id);
    head_ = next.id;
    out = std::move(next);
  });
}
} // namespace bl::collab

// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <list>
#include <map>
#include <memory>
#include <optional>
#include <string>

namespace bl::artist126::transport {

enum class Stream : uint8_t { Mesh, Map };
enum class Stage : uint8_t { Preview, Final, Delete };
using Bytes = std::shared_ptr<const std::string>;

// A session binds the project, scene and receiver. The caller translates
// persistent identity routes to non-recycled IDs within that session.
struct Key {
  uint64_t id = 0;
  Stream stream = Stream::Mesh;
  bool operator==(const Key &other) const { return id == other.id && stream == other.stream; }
  bool operator<(const Key &other) const { return id == other.id ? stream < other.stream : id < other.id; }
};

struct Transfer {
  Key key;
  uint64_t revision = 0;
  Stage stage = Stage::Final;
  Bytes bytes;
};

struct Limits {
  size_t max_bytes = 64u << 20;
  size_t max_items = 64;
  size_t chunk_bytes = 64u << 10;
  size_t max_keys = 65536;
};

struct Chunk {
  Transfer transfer;
  uint64_t session = 0;
  size_t offset = 0, size = 0;
  uint64_t token = 0;

  bool last() const { return !transfer.bytes || offset + size == transfer.bytes->size(); }
};

enum class Result : uint8_t { Sent, Blocked, Failed };

// One serialized owner per receiver. Encode a standalone wire frame per chunk;
// finish only after that frame is accepted atomically by the underlying sender.
// Never hold a scheduler lock across blocking I/O. Keep at most one leased
// Chunk per session: its bytes can outlive an entry superseded during I/O.
// An admitted final stays queued ahead of standalone previews for the same key.
// A newer final or deletion can still supersede it.
class Queue {
 public:
  explicit Queue(Limits limits = {});
  bool reset(uint64_t session, bool previews);
  bool enqueue(Transfer transfer);
  bool enqueue_pair(Transfer preview, Transfer final);
  void set_active_mesh(uint64_t id) { active_mesh_ = id; }
  void set_byte_budget(size_t bytes);
  bool supports_previews() const { return previews_; }
  std::optional<Chunk> peek() const;
  bool finish(const Chunk &chunk, Result result);

  size_t size() const { return items_.size(); }
  size_t queued_bytes() const { return bytes_; }

 private:
  struct Entry {
    Transfer transfer;
    size_t offset;
    uint64_t token;
  };
  struct Watermark {
    uint64_t revision;
    Stage stage;
  };
  bool admit(Transfer transfer, std::optional<Transfer> preview);
  int priority(const Transfer &transfer) const;
  void remove(std::list<Entry>::iterator item);

  Limits limits_;
  size_t budget_ = 0, bytes_ = 0;
  uint64_t session_ = 0, next_token_ = 1, active_mesh_ = 0;
  bool previews_ = false;
  std::list<Entry> items_;
  std::map<Key, Watermark> watermarks_;
};

// An in-memory receiver view. Call after complete payload decoding and
// persistent identity validation. Only committed() may feed a save, bake,
// collider fit or other asset operation. Delete is transport-local retirement;
// cross-component deletion, restore and persistence belong to identity.
class Replica {
 public:
  bool reset(uint64_t session, bool previews);
  bool apply(uint64_t session, Transfer transfer);
  bool discard_preview(uint64_t session, Key key, uint64_t revision);
  Bytes displayed(Key key) const;
  Bytes committed(Key key) const;

 private:
  struct Slot {
    uint64_t revision = 0;
    Stage stage = Stage::Preview;
    Bytes exact, preview;
  };
  uint64_t session_ = 0;
  bool previews_ = false;
  std::map<Key, Slot> slots_;
};

}  // namespace bl::artist126::transport

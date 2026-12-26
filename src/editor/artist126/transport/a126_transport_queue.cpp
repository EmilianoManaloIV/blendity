// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_transport_queue.h"

#include <algorithm>
#include <limits>
#include <utility>

namespace bl::artist126::transport {
namespace {

size_t byte_count(const Transfer &transfer) {
  return transfer.bytes ? transfer.bytes->size() : 0;
}

bool valid(const Transfer &transfer, bool previews) {
  if (!transfer.key.id || !transfer.revision) return false;
  if (transfer.key.stream != Stream::Mesh && transfer.key.stream != Stream::Map) return false;
  switch (transfer.stage) {
    case Stage::Preview: return previews && byte_count(transfer) != 0;
    case Stage::Final: return byte_count(transfer) != 0;
    case Stage::Delete: return !transfer.bytes;
  }
  return false;
}

bool newer(const Transfer &transfer, uint64_t revision, Stage stage) {
  return transfer.revision > revision ||
         (transfer.revision == revision && stage == Stage::Preview && transfer.stage == Stage::Final);
}

}  // namespace

Queue::Queue(Limits limits) : limits_(limits), budget_(limits.max_bytes) {}

bool Queue::reset(uint64_t session, bool previews) {
  if (!session || session <= session_) return false;
  items_.clear();
  watermarks_.clear();
  bytes_ = 0;
  active_mesh_ = 0;
  session_ = session;
  previews_ = previews;
  return true;
}

void Queue::set_byte_budget(size_t bytes) {
  // In-flight finals remain intact when the profile shrinks the budget.
  budget_ = std::min(bytes, limits_.max_bytes);
}

bool Queue::enqueue(Transfer transfer) {
  return admit(std::move(transfer), std::nullopt);
}

bool Queue::enqueue_pair(Transfer preview, Transfer final) {
  if (!previews_) return enqueue(std::move(final));
  if (!(preview.key == final.key) || preview.revision != final.revision ||
      preview.stage != Stage::Preview || final.stage != Stage::Final || !valid(preview, true)) {
    return false;
  }
  return admit(std::move(final), std::move(preview));
}

bool Queue::admit(Transfer transfer, std::optional<Transfer> preview) {
  if (!session_ || !limits_.chunk_bytes || !valid(transfer, previews_)) return false;
  auto watermark = watermarks_.find(transfer.key);
  if (watermark == watermarks_.end()) {
    if (watermarks_.size() >= limits_.max_keys) return false;
  } else if (!newer(transfer, watermark->second.revision, watermark->second.stage)) {
    return false;
  }

  size_t kept_bytes = bytes_, kept_items = items_.size();
  for (const Entry &item : items_) {
    if (!(item.transfer.key == transfer.key)) continue;
    if (transfer.stage == Stage::Preview && item.transfer.stage == Stage::Final) return false;
    kept_bytes -= byte_count(item.transfer);
    --kept_items;
  }
  const size_t incoming = byte_count(transfer), preview_size = preview ? byte_count(*preview) : 0;
  // Skip an optional preview when admitting the exact result would otherwise fail.
  if (preview && (incoming > budget_ || preview_size > budget_ - incoming ||
                  kept_bytes > budget_ - incoming - preview_size ||
                  kept_items >= limits_.max_items || limits_.max_items - kept_items < 2)) {
    preview.reset();
  }
  const size_t total = incoming + (preview ? preview_size : 0);
  const size_t new_items = preview ? 2 : 1;
  // A final that fits the hard cap must still be able to transfer after older
  // jobs drain if it is larger than the adaptive preview budget.
  const size_t allowed = transfer.stage == Stage::Final ? std::max(budget_, incoming) : budget_;
  if (new_items > limits_.max_items || kept_items > limits_.max_items - new_items ||
      total > limits_.max_bytes || (total && (total > allowed || kept_bytes > allowed - total)) ||
      next_token_ > std::numeric_limits<uint64_t>::max() - new_items) {
    return false;
  }

  // Allocate first so replacing a pending transfer cannot leave a partial pair.
  std::list<Entry> additions;
  if (preview) additions.push_back({std::move(*preview), 0, next_token_});
  additions.push_back({std::move(transfer), 0, next_token_ + new_items - 1});
  const Transfer &latest = additions.back().transfer;
  watermarks_.insert_or_assign(latest.key, Watermark{latest.revision, latest.stage});
  for (auto it = items_.begin(); it != items_.end();) {
    if (it->transfer.key == latest.key) remove(it++);
    else ++it;
  }
  items_.splice(items_.end(), additions);
  next_token_ += new_items;
  bytes_ += total;
  return true;
}

int Queue::priority(const Transfer &transfer) const {
  if (transfer.stage == Stage::Delete) return 0;
  if (transfer.key.stream == Stream::Map) return 3;
  return transfer.key.id == active_mesh_ ? 1 : 2;
}

std::optional<Chunk> Queue::peek() const {
  auto next = items_.end();
  for (auto item = items_.begin(); item != items_.end(); ++item) {
    if (next == items_.end() || priority(item->transfer) < priority(next->transfer)) next = item;
  }
  if (next == items_.end()) return std::nullopt;
  const size_t length = std::min(limits_.chunk_bytes, byte_count(next->transfer) - next->offset);
  return Chunk{next->transfer, session_, next->offset, length, next->token};
}

void Queue::remove(std::list<Entry>::iterator item) {
  bytes_ -= byte_count(item->transfer);
  items_.erase(item);
}

bool Queue::finish(const Chunk &chunk, Result result) {
  if (chunk.session != session_) return false;
  const auto item = std::find_if(items_.begin(), items_.end(), [&](const Entry &entry) {
    return chunk.token == entry.token;
  });
  if (item == items_.end() || chunk.offset != item->offset ||
      chunk.size != std::min(limits_.chunk_bytes, byte_count(item->transfer) - item->offset) ||
      !(chunk.transfer.key == item->transfer.key) || chunk.transfer.revision != item->transfer.revision ||
      chunk.transfer.stage != item->transfer.stage || chunk.transfer.bytes != item->transfer.bytes) return false;
  switch (result) {
    case Result::Blocked: return true;
    case Result::Failed:
      // The caller abandons this wire instance. The revision watermark still
      // bars stale work. Error recovery should publish a fresh revision.
      remove(item);
      return true;
    case Result::Sent:
      item->offset += chunk.size;
      if (item->offset == byte_count(item->transfer)) remove(item);
      return true;
  }
  return false;
}

bool Replica::reset(uint64_t session, bool previews) {
  if (!session || session <= session_) return false;
  slots_.clear();
  session_ = session;
  previews_ = previews;
  return true;
}

bool Replica::apply(uint64_t session, Transfer transfer) {
  if (!session_ || session != session_ || !valid(transfer, previews_)) return false;
  Slot &slot = slots_[transfer.key];
  if (!newer(transfer, slot.revision, slot.stage)) return false;
  slot.revision = transfer.revision;
  slot.stage = transfer.stage;
  if (transfer.stage == Stage::Preview) {
    slot.preview = std::move(transfer.bytes);
    return true;
  }
  slot.preview.reset();
  slot.exact = std::move(transfer.bytes);
  return true;
}

bool Replica::discard_preview(uint64_t session, Key key, uint64_t revision) {
  if (!session_ || session != session_) return false;
  const auto slot = slots_.find(key);
  if (slot == slots_.end() || slot->second.revision != revision || !slot->second.preview) return false;
  slot->second.preview.reset();
  return true;
}

Bytes Replica::displayed(Key key) const {
  const auto slot = slots_.find(key);
  if (slot == slots_.end()) return {};
  return slot->second.preview ? slot->second.preview : slot->second.exact;
}

Bytes Replica::committed(Key key) const {
  const auto slot = slots_.find(key);
  return slot == slots_.end() ? Bytes{} : slot->second.exact;
}

}  // namespace bl::artist126::transport

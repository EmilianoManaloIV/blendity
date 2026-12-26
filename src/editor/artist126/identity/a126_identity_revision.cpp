// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_identity_revision.h"

#include "../../../core/json.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <utility>

namespace bl::artist126::identity {
namespace {

using Result = ApplyResult;

const char *op_name(Op op)
{
  switch (op) {
    case Op::Preview: return "preview";
    case Op::Final: return "final";
    case Op::Cancel: return "cancel";
    case Op::Delete: return "delete";
    case Op::Restore: return "restore";
    case Op::Ack: return "ack";
  }
  return "";
}

std::optional<Op> parse_op(std::string_view name)
{
  for (const auto op : {Op::Preview, Op::Final, Op::Cancel, Op::Delete, Op::Restore, Op::Ack})
    if (name == op_name(op)) return op;
  return std::nullopt;
}

bool barrier(Op op)
{
  return op == Op::Delete || op == Op::Restore;
}

bool valid(const Envelope &message)
{
  if (!valid_target(message.target) || !message.revision || !*op_name(message.op)) return false;
  if (message.op == Op::Ack) {
    if (message.ack_op == Op::Ack || !*op_name(message.ack_op)) return false;
  }
  else if (message.ack_op != Op::Ack) return false;
  const auto action = message.op == Op::Ack ? message.ack_op : message.op;
  return !barrier(action) || (message.target.component == "root" && message.target.asset.empty());
}

bool consume(JsonParser &parser, char expected)
{
  parser.ws();
  if (parser.p == parser.e || *parser.p != expected) return false;
  ++parser.p;
  return true;
}

bool hex_digit(char digit)
{
  return (digit >= '0' && digit <= '9') || (digit >= 'a' && digit <= 'f') ||
         (digit >= 'A' && digit <= 'F');
}

bool read_string(JsonParser &parser, std::string &value)
{
  parser.ws();
  if (parser.p == parser.e || *parser.p != '"') return false;

  // The general JSON reader tolerates unknown escapes. This envelope accepts strict JSON strings.
  for (auto cursor = parser.p + 1; cursor < parser.e; ++cursor) {
    const unsigned char byte = *cursor;
    if (byte == '"') {
      value = parser.string();
      return parser.ok;
    }
    if (byte < 0x20) return false;
    if (byte != '\\') continue;
    if (++cursor == parser.e) return false;
    if (*cursor == 'u') {
      if (parser.e - cursor < 5) return false;
      for (int i = 0; i < 4; ++i) if (!hex_digit(*++cursor)) return false;
    }
    else if (std::string_view("\"\\/bfnrt").find(*cursor) == std::string_view::npos)
      return false;
  }
  return false;
}

constexpr std::array<std::string_view, 10> fields = {
  "type", "project", "branch", "scene", "object", "component", "asset", "revision", "op", "ack_op"
};

bool parse_fields(std::string_view json, std::array<std::string, fields.size()> &values,
                  std::array<bool, fields.size()> &seen)
{
  if (json.empty() || json.size() > 8192) return false;
  JsonParser parser{json.data(), json.data() + json.size()};
  if (!consume(parser, '{')) return false;
  do {
    std::string key;
    if (!read_string(parser, key) || !consume(parser, ':')) return false;
    const auto field = std::find(fields.begin(), fields.end(), key);
    if (field == fields.end()) return false;
    const auto index = static_cast<std::size_t>(field - fields.begin());
    if (seen[index] || !read_string(parser, values[index])) return false;
    seen[index] = true;
  } while (consume(parser, ','));
  if (!consume(parser, '}')) return false;
  parser.ws();
  return parser.p == parser.e;
}

struct Applying {
  explicit Applying(bool &active) : active(active) { active = true; }
  ~Applying() { active = false; }
  bool &active;
};

}  // namespace

std::string encode(const Envelope &message)
{
  if (!valid(message)) return {};
  const auto &target = message.target;
  JsonWriter writer;
  writer.obj().key("type").str("revision126")
        .key("project").str(target.scope.project).key("branch").str(target.scope.branch)
        .key("scene").str(target.scope.scene).key("object").str(target.object)
        .key("component").str(target.component).key("asset").str(target.asset)
        .key("revision").str(std::to_string(message.revision)).key("op").str(op_name(message.op));
  if (message.op == Op::Ack) writer.key("ack_op").str(op_name(message.ack_op));
  return writer.end().out;
}

std::optional<Envelope> decode(std::string_view json)
{
  std::array<std::string, fields.size()> values;
  std::array<bool, fields.size()> seen{};
  if (!parse_fields(json, values, seen) || values[0] != "revision126") return std::nullopt;
  for (std::size_t i = 0; i < seen.size() - 1; ++i) if (!seen[i]) return std::nullopt;

  const auto &revision = values[7];
  if (revision.empty() || revision.front() == '0') return std::nullopt;
  std::uint64_t number = 0;
  const auto end = revision.data() + revision.size();
  const auto parsed = std::from_chars(revision.data(), end, number);
  if (parsed.ec != std::errc{} || parsed.ptr != end) return std::nullopt;
  const auto op = parse_op(values[8]);
  const auto ack = seen[9] ? parse_op(values[9]) : std::optional<Op>{Op::Ack};
  if (!op || !ack || seen[9] != (*op == Op::Ack)) return std::nullopt;

  Envelope message{{{values[1], values[2], values[3]}, values[4], values[5], values[6]},
                   number, *op, *ack};
  if (!valid(message)) return std::nullopt;
  return message;
}

std::optional<Envelope> make_ack(const Envelope &applied)
{
  if (!valid(applied) || applied.op == Op::Ack) return std::nullopt;
  return Envelope{applied.target, applied.revision, Op::Ack, applied.op};
}

std::optional<std::uint64_t> next_revision(std::uint64_t high_water)
{
  if (high_water == std::numeric_limits<std::uint64_t>::max()) return std::nullopt;
  return high_water + 1;
}

RevisionStore::RevisionStore(Scope scope) : scope_(std::move(scope))
{
}

ApplyResult RevisionStore::apply(const Envelope &message, bool negotiated, const Transaction &commit)
{
  if (applying_) return Result::Busy;
  if (!negotiated) return Result::NotNegotiated;
  if (!valid(message)) return Result::Invalid;
  const auto &[scope, object, component, asset] = message.target;
  if (!(scope == scope_)) return Result::WrongScope;
  if (message.op == Op::Ack) return Result::Acknowledgement;

  const auto current = objects_.find(object);
  const bool new_object = current == objects_.end();
  const ObjectState empty;
  const auto &previous = new_object ? empty : current->second;
  const auto revision = message.revision;
  const auto op = message.op;
  const bool object_wide = barrier(op);
  const auto stream = previous.components.find(component);
  const auto receipt = previous.receipts.find(revision);

  if (revision < previous.status.barrier ||
      (stream != previous.components.end() && revision < stream->second.latest)) return Result::Stale;
  if (receipt != previous.receipts.end()) {
    const auto &accepted = receipt->second;
    if (component != accepted.component || asset != accepted.asset) return Result::Conflict;
    if (op == accepted.op) return Result::Replay;
    if (op == Op::Preview && (accepted.op == Op::Final || accepted.op == Op::Cancel))
      return Result::Stale;
    if (accepted.op != Op::Preview || (op != Op::Final && op != Op::Cancel))
      return Result::Conflict;
  }

  if (object_wide && revision <= previous.status.high_water) return Result::Stale;
  if (previous.status.deleted && !object_wide) return Result::Deleted;
  if (op == Op::Restore && !previous.status.deleted) return Result::Invalid;

  std::map<std::string, ObjectState, std::less<>> pending;
  auto &staged = pending[object];
  staged.status = previous.status;
  staged.status.high_water = std::max(staged.status.high_water, revision);
  staged.receipts.emplace(revision, Receipt{component, asset, op});
  if (object_wide) {
    staged.status.barrier = revision;
    staged.status.deleted = op == Op::Delete;
  }
  else {
    auto &next = staged.components[component];
    if (stream != previous.components.end()) next = stream->second;
    next.latest = revision;
    next.preview.reset();
    if (op == Op::Preview) next.preview = message;
    if (op == Op::Final) next.final = message;
  }

  // Allocate the replacement nodes before the external transaction. Publishing them afterward
  // requires only node transfers, even when the durable journal is much larger than one object.
  Applying applying(applying_);
  const auto record = encode(message);
  if (journal_count_ == std::numeric_limits<std::size_t>::max() || !commit ||
      !commit(message, record, journal_count_ + 1)) return Result::NativeFailed;
  ++journal_count_;
  if (new_object) objects_.merge(pending);
  else {
    auto &applied = current->second;
    applied.status = staged.status;
    if (object_wide) {
      applied.components.clear();
      applied.receipts.clear();
    }
    else {
      applied.components.erase(component);
      applied.components.merge(staged.components);
      applied.receipts.erase(revision);
    }
    applied.receipts.merge(staged.receipts);
  }
  return Result::Applied;
}

bool RevisionStore::load_journal(const std::vector<std::string> &records, std::size_t committed_count)
{
  if (loaded_ || applying_ || !objects_.empty() || !valid_scope(scope_) ||
      records.size() != committed_count) return false;
  RevisionStore staged(scope_);
  for (const auto &record : records) {
    const auto message = decode(record);
    if (!message || staged.apply(*message, true, [](const Envelope &, std::string_view, std::size_t) {
          return true;
        }) != Result::Applied) return false;
  }
  // Reconnect restores fences and completed revisions. A preview is a session overlay.
  for (auto &object : staged.objects_)
    for (auto &component : object.second.components) component.second.preview.reset();
  objects_.swap(staged.objects_);
  journal_count_ = staged.journal_count_;
  loaded_ = true;
  return true;
}

const ComponentState *RevisionStore::inspect(const Target &target) const
{
  if (!(target.scope == scope_) || !valid_target(target)) return nullptr;
  const auto object = objects_.find(target.object);
  if (object == objects_.end()) return nullptr;
  const auto component = object->second.components.find(target.component);
  return component == object->second.components.end() ? nullptr : &component->second;
}

ObjectStatus RevisionStore::object_status(std::string_view object) const
{
  const auto found = objects_.find(object);
  return found == objects_.end() ? ObjectStatus{} : found->second.status;
}

}  // namespace bl::artist126::identity

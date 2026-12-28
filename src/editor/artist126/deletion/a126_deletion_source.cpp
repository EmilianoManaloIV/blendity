// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_deletion_source.h"
#include "a126_deletion_checkpoint.h"

#include <set>
#include <tuple>

namespace bl::artist126::deletion {

namespace {
constexpr std::string_view header = "BlendityDeletionSource 1\n";

auto key_fields(const Key &key)
{
  return std::tie(key.project, key.branch, key.scene, key.destination, key.owner);
}

bool unique_part_ids(const std::vector<Part> &inventory)
{
  std::set<std::string_view> ids;
  for (const Part &part : inventory) {
    if (part.id.empty() || !ids.insert(part.id).second) return false;
  }
  return true;
}

void plan_retirement(const Key &key, const std::vector<Part> &inventory, Retirement &retirement)
{
  std::set<std::string> removing, assets;
  for (const Part &part : inventory) {
    if (!(part.owner == key)) continue;
    retirement.parts.push_back(part);
    if (part.kind != PartKind::queued_work) removing.insert(part.id);
    if (!part.asset.empty()) assets.insert(part.asset);
  }
  for (const Part &part : inventory) {
    if (part.kind != PartKind::queued_work && !(part.owner == key) &&
        removing.count(part.parent))
      retirement.preserve_children.push_back(part.id);
  }
  retirement.assets.assign(assets.begin(), assets.end());
}
}  // namespace

bool Key::operator<(const Key &other) const { return key_fields(*this) < key_fields(other); }
bool Key::operator==(const Key &other) const { return key_fields(*this) == key_fields(other); }

bool Key::valid() const
{
  return detail::token(project) && detail::token(branch) && detail::token(scene) &&
         detail::token(destination) && detail::token(owner);
}

Result SourceLedger::apply(const Key &key, uint64_t revision, SourceOp op, Authority authority,
                           const std::vector<Part> &inventory, const SourceCommit &commit)
{
  if (committing_ || !key.valid() || !revision || !authority.committed || !authority.unpaused ||
      !authority.unique_ownership || !commit)
    return Result::rejected;
  const auto found = states_.find(key);
  if (found != states_.end() && revision <= found->second.revision) return Result::stale;
  const bool deleted = found != states_.end() && found->second.deleted;

  Retirement retirement;
  switch (op) {
    case SourceOp::remove:
      if (!unique_part_ids(inventory)) return Result::rejected;
      plan_retirement(key, inventory, retirement);
      break;
    case SourceOp::live:
      if (deleted) return Result::rejected;
      break;
    case SourceOp::restore:
      if (!deleted || !unique_part_ids(inventory)) return Result::rejected;
      break;
    default:
      return Result::rejected;
  }

  SourceLedger candidate = *this;
  candidate.states_.insert_or_assign(key, State{revision, op == SourceOp::remove});
  detail::CommitScope guard(committing_);
  if (!commit(candidate.save(), retirement)) return Result::commit_failed;
  states_.swap(candidate.states_);
  return Result::applied;
}

bool SourceLedger::allows_work(const Key &key, uint64_t revision, bool unpaused) const
{
  const auto found = states_.find(key);
  return !committing_ && unpaused && found != states_.end() && found->second.revision == revision &&
         !found->second.deleted;
}

std::string SourceLedger::save() const
{
  std::string bytes(header);
  for (const auto &[key, state] : states_) {
    bytes += detail::row_key(key) + std::to_string(state.revision) +
             (state.deleted ? "\tremoved\n" : "\tlive\n");
  }
  return bytes + "END\n";
}

bool SourceLedger::load(std::string_view checkpoint)
{
  if (committing_) return false;
  std::map<Key, State> states;
  const bool ok = detail::read_checkpoint(checkpoint, header, [&](const auto &fields) {
    uint64_t revision;
    if (fields.size() != 7 || !detail::positive(fields[5], revision) ||
        (fields[6] != "removed" && fields[6] != "live"))
      return false;
    const Key key = detail::read_key(fields);
    return key.valid() && states.emplace(key, State{revision, fields[6] == "removed"}).second;
  });
  if (ok) states_.swap(states);
  return ok;
}

}  // namespace bl::artist126::deletion

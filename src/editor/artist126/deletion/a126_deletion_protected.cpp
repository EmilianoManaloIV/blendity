// SPDX-License-Identifier: GPL-2.0-or-later
#include "a126_deletion_protected.h"
#include "a126_deletion_checkpoint.h"

namespace bl::artist126::deletion {

namespace {
constexpr std::string_view header = "BlendityDeletionDestination 1\n";

bool eligible(const RemovalEvidence &evidence)
{
  return evidence.local_event && evidence.source_revision && evidence.explicit_local_remove &&
         evidence.connected && evidence.scene_open && evidence.inventory_complete &&
         evidence.unique_ownership && evidence.sync_unpaused && evidence.source_live &&
         evidence.still_missing;
}
}  // namespace

Result DestinationLedger::observe_removal(const Key &key, const RemovalEvidence &evidence,
                                          Policy policy, const DestinationCommit &commit)
{
  if (committing_ || !key.valid() || !(key == evidence.key) || !eligible(evidence) || !commit) return Result::rejected;
  const auto found = records_.find(key);
  if (found != records_.end()) {
    if (evidence.local_event <= found->second.local_event ||
        evidence.source_revision < found->second.source_revision)
      return Result::stale;
    if (found->second.state == State::unlinked) return Result::rejected;
  }

  const Prompt event{key, evidence.local_event, evidence.source_revision, policy};
  switch (policy) {
    case Policy::protected_sync:
      return persist(event, State::protected_prompt, Effect::none, commit);
    case Policy::two_way:
      return persist(event, State::reverse_prompt, Effect::none, commit);
    case Policy::automatic_restore:
      return persist(event, State::finished, Effect::restore_destination, commit);
  }
  return Result::rejected;
}

std::optional<Prompt> DestinationLedger::pending(const Key &key, uint64_t source_revision) const
{
  const auto found = records_.find(key);
  if (found == records_.end() || found->second.source_revision != source_revision)
    return std::nullopt;
  const auto &record = found->second;
  if (record.state != State::protected_prompt && record.state != State::reverse_prompt)
    return std::nullopt;
  const Policy policy = record.state == State::protected_prompt ? Policy::protected_sync :
                                                                  Policy::two_way;
  return Prompt{key, record.local_event, record.source_revision, policy};
}

Result DestinationLedger::resolve(const Prompt &prompt, const RemovalEvidence &evidence,
                                  Policy current_policy, Choice choice,
                                  const DestinationCommit &commit)
{
  if (committing_ || !(prompt.key == evidence.key) || !eligible(evidence) || !commit ||
      current_policy != prompt.policy ||
      evidence.local_event != prompt.local_event || evidence.source_revision != prompt.source_revision)
    return Result::rejected;
  const auto active = pending(prompt.key, prompt.source_revision);
  if (!active || active->local_event != prompt.local_event || active->policy != prompt.policy)
    return Result::stale;

  if (prompt.policy == Policy::protected_sync) {
    if (choice == Choice::restore)
      return persist(prompt, State::finished, Effect::restore_destination, commit);
    if (choice == Choice::unlink)
      return persist(prompt, State::unlinked, Effect::unlink_destination, commit);
  }
  if (prompt.policy == Policy::two_way) {
    if (choice == Choice::keep_source)
      return persist(prompt, State::finished, Effect::none, commit);
    if (choice == Choice::delete_source)
      return persist(prompt, State::finished, Effect::remove_source, commit);
  }
  return Result::rejected;
}

bool DestinationLedger::linked(const Key &key) const
{
  const auto found = records_.find(key);
  return key.valid() && (found == records_.end() || found->second.state != State::unlinked);
}

Result DestinationLedger::persist(const Prompt &event, State state, Effect effect,
                                  const DestinationCommit &commit)
{
  DestinationLedger candidate = *this;
  candidate.records_.insert_or_assign(event.key, Record{event.local_event, event.source_revision, state});
  detail::CommitScope guard(committing_);
  if (!commit(candidate.save(), DestinationAction{event, effect})) return Result::commit_failed;
  records_.swap(candidate.records_);
  return Result::applied;
}

std::string DestinationLedger::save() const
{
  std::string bytes(header);
  for (const auto &[key, record] : records_) {
    std::string_view state;
    switch (record.state) {
      case State::protected_prompt: state = "protected"; break;
      case State::reverse_prompt: state = "reverse"; break;
      case State::finished: state = "finished"; break;
      case State::unlinked: state = "unlinked"; break;
    }
    bytes += detail::row_key(key) + std::to_string(record.local_event) + '\t' +
             std::to_string(record.source_revision) + '\t';
    bytes += state;
    bytes += '\n';
  }
  return bytes + "END\n";
}

bool DestinationLedger::load(std::string_view checkpoint)
{
  if (committing_) return false;
  std::map<Key, Record> records;
  const bool ok = detail::read_checkpoint(checkpoint, header, [&](const auto &fields) {
    uint64_t local_event, source_revision;
    if (fields.size() != 8 || !detail::positive(fields[5], local_event) ||
        !detail::positive(fields[6], source_revision))
      return false;
    State state;
    if (fields[7] == "protected") state = State::protected_prompt;
    else if (fields[7] == "reverse") state = State::reverse_prompt;
    else if (fields[7] == "finished") state = State::finished;
    else if (fields[7] == "unlinked") state = State::unlinked;
    else return false;
    const Key key = detail::read_key(fields);
    return key.valid() && records.emplace(key, Record{local_event, source_revision, state}).second;
  });
  if (ok) records_.swap(records);
  return ok;
}

}  // namespace bl::artist126::deletion

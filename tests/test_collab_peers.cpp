// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_peers.h"

namespace {

bool pass_frames(bl::collab::PeerProject &sender, const std::string &target,
                 bl::collab::PeerProject &receiver, const std::string &source, bool &moved) {
  for (std::string frame = sender.next(target); !frame.empty(); frame = sender.next(target)) {
    moved = true;
    if (!receiver.receive(source, frame)) return false;
    sender.sent(target);
  }
  return true;
}

bool settle(bl::collab::PeerProject &host, bl::collab::PeerProject &first, bl::collab::PeerProject &second,
            int exchanges = 64) {
  for (int cycle = 0; cycle < exchanges; ++cycle) {
    bool moved = false;
    if (!pass_frames(host, "first", first, "host", moved) || !pass_frames(first, "host", host, "first", moved) ||
        !pass_frames(host, "second", second, "host", moved) || !pass_frames(second, "host", host, "second", moved)) return false;
    if (!moved) return true;
  }
  return false;
}

}  // namespace

void run_collab_peer_tests() {
  using namespace bl::collab;
  test("Collaboration: a trusted host exposes only a majority-accepted edit", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("authority-" + new_collaboration_id());
    PeerProject host(root / "host"), guest(root / "guest"), unused(root / "unused");
    std::string error;
    CHECK(host.open(error) && guest.open(error));
    CHECK(host.project().create(new_collaboration_id(), "Trusted project", error));
    host.host();
    CHECK(host.add("first", false) && guest.add("host", true) && settle(host, guest, unused));
    const auto initial = host.project().head();
    Revision proposal;
    CHECK(host.defer_commits([&](const Revision &next, std::string &) {
      proposal = next;
      return true;
    }));
    CHECK(guest.submit({{{"notes/majority.md", {}, "Pending change"}}}, error));
    CHECK(settle(host, guest, unused));
    CHECK(host.editing() && guest.editing() && proposal.parents == std::vector<std::string>{initial});
    CHECK(host.project().head() == initial && guest.project().head() == initial);
    CHECK(!host.activate_committed(proposal.id, error));
    CHECK(host.project().store().import_revision(proposal, error));
    CHECK(host.activate_committed(proposal.id, error) && settle(host, guest, unused));
    CHECK(!host.editing() && !guest.editing());
    CHECK(host.project().head() == proposal.id && guest.project().head() == proposal.id);
    CHECK(record_value(guest.project().records(), "notes/majority.md") == std::string("Pending change"));
    CHECK(host.submit({{{"notes/other.md", {}, "Staged draft"}}}, error));
    host.abandon_deferred();
    CHECK(host.publication_failed());
    host.offline();
    CHECK(!host.submit({{{"notes/offline.md", {}, "Offline minority"}}}, error));
    CHECK(!record_value(host.project().records(), "notes/offline.md"));
  });
  test("Collaboration: a dropped filtered bootstrap leaves the original copy active", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("view-drop-" + new_collaboration_id());
    PeerProject guest(root);
    std::string error;
    const auto original = new_collaboration_id();
    CHECK(guest.open(error) && guest.project().create(original, "Original project", error));
    const auto original_head = guest.project().head();
    const auto view = new_collaboration_id();
    CHECK(guest.add("host", true, {}, true));
    MessageChunks incoming;
    CHECK(incoming.queue({MessageKind::Hello, {view, std::string(64, 'a')}}));
    CHECK(guest.receive("host", incoming.next()));
    CHECK(guest.project().id() == original && guest.project().head() == original_head);
    CHECK(!guest.submit({{{"notes/local.md", {}, "local only"}}}, error));
    guest.remove("host");
    CHECK(guest.select_original(error));
    CHECK(guest.project().id() == original && guest.project().head() == original_head);
    PeerProject reopened(root);
    CHECK(reopened.open(error) && reopened.project().id() == original);
  });
  test("Collaboration: a filtered guest can only fetch revisions from its own feed", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("filtered-" + new_collaboration_id());
    PeerProject host(root / "host"), viewer(root / "viewer"), unused(root / "unused");
    std::string error;
    CHECK(host.open(error) && viewer.open(error));
    CHECK(host.project().create(new_collaboration_id(), "Canonical project", error));
    CHECK(host.submit({{{"notes/hidden.md", {}, "private bytes"}}}, error));
    const std::string canonical = host.project().head();
    const std::string identity = new_collaboration_id();
    std::map<std::string, Revision> revisions;
    std::string tip;
    bool current = true;
    auto feed = std::make_shared<GuestFeed>();
    feed->current = [&] { return current; };
    feed->refresh = [&](std::string &project, std::string &head) {
      RecordMap records{{"project/id", identity}, {"project/name", "Exposed view"}};
      if (const auto note = record_value(host.project().records(), "notes/visible.md"))
        records["notes/visible.md"] = *note;
      if (tip.empty() || revisions.at(tip).records != records) {
        Revision revision;
        if (!tip.empty()) revision.parents.push_back(tip);
        revision.records = std::move(records);
        revision.id = revision_id(revision.parents, revision.records);
        tip = revision.id;
        revisions.emplace(tip, std::move(revision));
      }
      project = identity;
      head = tip;
      return true;
    };
    feed->find = [&](const std::string &id) -> const Revision * {
      const auto it = revisions.find(id);
      return it == revisions.end() ? nullptr : &it->second;
    };
    host.host();
    CHECK(host.add("first", false, feed) && viewer.add("host", true));
    CHECK(settle(host, viewer, unused));
    CHECK(viewer.project().id() == identity && viewer.project().head() == tip);
    CHECK(!record_value(viewer.project().records(), "notes/hidden.md"));
    CHECK(host.submit({{{"notes/visible.md", {}, "visible"}}}, error));
    CHECK(settle(host, viewer, unused));
    CHECK(record_value(viewer.project().records(), "notes/visible.md") == "visible");
    MessageChunks unexpected;
    CHECK(unexpected.queue({MessageKind::Want, {canonical}}));
    CHECK(!host.receive("first", unexpected.next()));
    CHECK(host.next("first").empty());
    current = false;
    CHECK(!host.connected("first") && host.next("first").empty());
  });
  test("Collaboration: chunked messages reassemble in order and reject offset changes", [] {
    MessageChunks send, receive, invalid;
    const std::string payload(150000, 'q');
    CHECK(send.queue({MessageKind::Revision, {payload}}));
    std::optional<Message> result;
    std::string first = send.next();
    CHECK(first.size() == MessageChunks::frame_limit);
    CHECK(receive.receive(first, result) && !result);
    auto corrupt = first;
    corrupt[7] = 1;
    CHECK(!invalid.receive(corrupt, result));
    for (send.sent();; send.sent()) {
      const std::string next = send.next();
      if (next.empty()) break;
      CHECK(receive.receive(next, result));
    }
    CHECK(result.has_value() && result->fields[0] == payload);
  });

  test("Collaboration: three replicas converge after independent edits and an offline conflict", [] {
    const std::filesystem::path root = std::filesystem::u8path(test_dir()) / ("collab-" + new_collaboration_id());
    PeerProject host(root / "host"), first(root / "first"), second(root / "second");
    std::string error;
    CHECK(host.project().open(error) && first.project().open(error) && second.project().open(error));
    CHECK(host.project().create("1234567890abcdef1234567890abcdef", "Replica test", error));
    host.host();
    CHECK(host.add("first", false) && first.add("host", true));
    CHECK(host.add("second", false) && second.add("host", true));
    if (!settle(host, first, second)) {
      CHECK(false);
      return;
    }
    CHECK(host.project().head() == first.project().head() && first.project().head() == second.project().head());
    CHECK(first.submit({{{"scenes/a/scene/transform/1", {}, "one"}}}, error));
    CHECK(second.submit({{{"scenes/b/scene/transform/1", {}, "two"}}}, error));
    CHECK(settle(host, first, second));
    CHECK(!first.editing() && !second.editing());
    CHECK(first.project().records() == second.project().records() && host.project().records() == first.project().records());
    CHECK(record_value(host.project().records(), "scenes/a/scene/transform/1") == "one");
    CHECK(record_value(host.project().records(), "scenes/b/scene/transform/1") == "two");
    first.remove("host");
    host.remove("first");
    CHECK(first.submit({{{"notes/project.md", {}, "Offline copy\n"}}}, error));
    CHECK(host.submit({{{"notes/project.md", {}, "Host copy\n"}}}, error));
    CHECK(settle(host, first, second));
    CHECK(host.add("first", false) && first.add("host", true));
    CHECK(settle(host, first, second));
    CHECK(host.conflict() && host.conflict()->conflicts.count("notes/project.md") == 1);
    CHECK(host.resolve({{"notes/project.md", "Reviewed copy\n"}}, error));
    CHECK(settle(host, first, second));
    CHECK(host.project().head() == first.project().head() && first.project().head() == second.project().head());
    CHECK(record_value(first.project().records(), "notes/project.md") == "Reviewed copy\n");
  });

  test("Collaboration: a late peer can load a project with more than 128 revisions", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("collab-history-" + new_collaboration_id());
    PeerProject host(root / "host"), first(root / "first"), unused(root / "unused");
    std::string error;
    CHECK(host.open(error) && first.open(error));
    CHECK(host.project().create("1234567890abcdef1234567890abcdef", "History test", error));
    Value before;
    for (int i = 0; i < 130; ++i) {
      const std::string after = "Revision " + std::to_string(i);
      if (!host.submit({{{"notes/project.md", before, after}}}, error)) {
        CHECK(false);
        return;
      }
      before = after;
    }
    host.host();
    CHECK(host.add("first", false) && first.add("host", true));
    CHECK(settle(host, first, unused, 1024));
    CHECK(first.project().head() == host.project().head());
    CHECK(record_value(first.project().records(), "notes/project.md") == "Revision 129");
  });

  test("Collaboration: late join streams history that retains a large attachment", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("collab-attachment-" + new_collaboration_id());
    PeerProject host(root / "host"), first(root / "first"), unused(root / "unused");
    std::string error;
    CHECK(host.open(error) && first.open(error));
    CHECK(host.project().create("1234567890abcdef1234567890abcdef", "Attachment history", error));
    constexpr size_t attachment_size = 8 * 1024 * 1024;
    CHECK(host.submit({{{"docs/files/1", {}, std::string(attachment_size, 'q')}}}, error));
    Value before;
    for (int i = 0; i < 16; ++i) {
      const std::string after = std::to_string(i);
      if (!host.submit({{{"notes/project.md", before, after}}}, error)) {
        CHECK(false);
        return;
      }
      before = after;
    }
    host.host();
    CHECK(host.add("first", false) && first.add("host", true));
    CHECK(settle(host, first, unused));
    CHECK(first.project().head() == host.project().head());
    CHECK(first.project().records() == host.project().records());
  });

  test("Collaboration: a peer rejects a revision that names itself as a parent", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("collab-cycle-" + new_collaboration_id());
    PeerProject guest(root);
    std::string error;
    CHECK(guest.open(error) && guest.add("host", true));
    const std::string tip(64, 'a');
    MessageChunks malicious;
    CHECK(malicious.queue({MessageKind::Hello, {"1234567890abcdef1234567890abcdef", tip}}));
    CHECK(guest.receive("host", malicious.next()));
    malicious.sent();
    CHECK(malicious.queue({MessageKind::Parents, {tip, tip}}));
    CHECK(!guest.receive("host", malicious.next()));
    CHECK(guest.project().head().empty());
  });

  test("Collaboration: shared snapshots reserve wire space for every header and parent", [] {
    constexpr size_t overhead = 9 + 4 + 4 + 64 + 8 + 2 * (4 + 64) + 8;
    RecordMap records{{"docs/files/1", ""}};
    auto &payload = records.begin()->second;
    payload.assign(max_wire_bytes - overhead - records.begin()->first.size(), 'a');
    CHECK(revision_fits(2, records));
    payload += 'a';
    CHECK(!revision_fits(2, records));
    CHECK(revision_fits(1, records));
  });

  test("Collaboration: resolving one conflict syncs the waiting participant's offline changes", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("collab-drain-" + new_collaboration_id());
    PeerProject host(root / "host"), first(root / "first"), second(root / "second");
    std::string error;
    CHECK(host.open(error) && first.open(error) && second.open(error));
    CHECK(host.project().create("1234567890abcdef1234567890abcdef", "Reconnect test", error));
    host.host();
    CHECK(host.add("first", false) && first.add("host", true));
    CHECK(host.add("second", false) && second.add("host", true));
    CHECK(settle(host, first, second));
    first.remove("host");
    host.remove("first");
    second.remove("host");
    host.remove("second");
    CHECK(host.submit({{{"notes/project.md", {}, "Host"}}}, error));
    CHECK(first.submit({{{"notes/project.md", {}, "First"}}}, error));
    CHECK(second.submit({{{"notes/other.md", {}, "Second"}}}, error));
    CHECK(host.add("first", false) && first.add("host", true));
    CHECK(settle(host, first, second));
    if (!host.conflict()) {
      CHECK(false);
      return;
    }
    CHECK(host.add("second", false) && second.add("host", true));
    CHECK(settle(host, first, second));
    CHECK(!record_value(host.project().records(), "notes/other.md"));
    CHECK(host.resolve({{"notes/project.md", "Reviewed"}}, error));
    CHECK(settle(host, first, second));
    CHECK(record_value(host.project().records(), "notes/other.md") == "Second");
    CHECK(host.project().head() == first.project().head() && host.project().head() == second.project().head());
  });

  test("Collaboration: reopening after a crash recovers a guest edit saved before host acknowledgement", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("collab-journal-" + new_collaboration_id());
    PeerProject host(root / "host"), unused(root / "unused");
    std::string error;
    CHECK(host.open(error));
    CHECK(host.project().create("1234567890abcdef1234567890abcdef", "Recovery test", error));
    host.host();
    {
      PeerProject first(root / "first");
      CHECK(first.open(error));
      CHECK(host.add("first", false) && first.add("host", true));
      CHECK(settle(host, first, unused));
      CHECK(first.submit({{{"notes/project.md", {}, "Saved locally"}}}, error));
      CHECK(first.editing());
      CHECK(!record_value(first.project().records(), "notes/project.md"));
      // Simulate losing the process without giving its connection any more work.
    }
    host.remove("first");
    PeerProject restarted(root / "first");
    CHECK(restarted.open(error));
    CHECK(!restarted.editing() && record_value(restarted.project().records(), "notes/project.md") == "Saved locally");
    CHECK(host.add("first", false) && restarted.add("host", true));
    CHECK(settle(host, restarted, unused));
    CHECK(host.project().head() == restarted.project().head());
    CHECK(record_value(host.project().records(), "notes/project.md") == "Saved locally");
  });

  test("Collaboration: reopening preserves a published merge choice when its old draft is still present", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("collab-resolved-journal-" + new_collaboration_id());
    PeerProject host(root / "host"), unused(root / "unused");
    std::string error;
    constexpr char key[] = "notes/project.md";
    CHECK(host.open(error));
    CHECK(host.project().create("1234567890abcdef1234567890abcdef", "Recovery choices", error));
    CHECK(host.submit({{{key, {}, "Common base"}}}, error));
    host.host();
    std::string resolved_head;
    {
      PeerProject first(root / "first");
      CHECK(first.open(error));
      CHECK(host.add("first", false) && first.add("host", true));
      CHECK(settle(host, first, unused));
      CHECK(first.submit({{{key, "Common base", "Guest change"}}}, error));
      CHECK(host.submit({{{key, "Common base", "Host change"}}}, error));
      bool moved = false;
      CHECK(pass_frames(host, "first", first, "host", moved));
      first.remove("host");
      const MergeResult *preview = first.conflict();
      if (!preview || !preview->conflicts.count(key)) {
        CHECK(false);
        return;
      }
      CHECK(preview->conflicts.at(key).base == "Common base");
      // Reproduce loss after publishing the user's choice, before clearing the journal.
      CHECK(first.project().resolve(*preview, {{key, preview->conflicts.at(key).base}}, error));
      resolved_head = first.project().head();
      std::string journal;
      CHECK(first.project().store().read_draft(journal, error) && !journal.empty());
    }
    PeerProject restarted(root / "first");
    CHECK(restarted.open(error));
    CHECK(!restarted.editing() && !restarted.conflict());
    CHECK(restarted.project().head() == resolved_head);
    CHECK(record_value(restarted.project().records(), key) == "Common base");
    std::string journal;
    CHECK(restarted.project().store().read_draft(journal, error) && journal.empty());
  });

  test("Collaboration: fetching a host tip acknowledges an edit when a commit delta was missed", [] {
    const auto root = std::filesystem::u8path(test_dir()) / ("collab-tip-" + new_collaboration_id());
    PeerProject host(root / "host"), first(root / "first"), unused(root / "unused");
    std::string error;
    CHECK(host.open(error) && first.open(error));
    CHECK(host.project().create("1234567890abcdef1234567890abcdef", "Tip test", error));
    host.host();
    CHECK(host.add("first", false) && first.add("host", true));
    CHECK(settle(host, first, unused));
    CHECK(first.submit({{{"notes/project.md", {}, "Confirmed with tip"}}}, error));
    bool moved = false;
    CHECK(pass_frames(first, "host", host, "first", moved));
    CHECK(pass_frames(host, "first", first, "host", moved));
    CHECK(pass_frames(first, "host", host, "first", moved));
    CHECK(first.editing() && record_value(host.project().records(), "notes/project.md") == "Confirmed with tip");
    // Deliver the same host's tip instead of its normal incremental broadcast.
    while (!host.next("first").empty()) host.sent("first");
    MessageChunks announce;
    CHECK(announce.queue({MessageKind::Tip, {host.project().head()}}));
    CHECK(first.receive("host", announce.next()));
    CHECK(settle(host, first, unused));
    CHECK(!first.editing() && first.project().head() == host.project().head());
    std::string journal;
    CHECK(first.project().store().read_draft(journal, error) && journal.empty());
  });
}

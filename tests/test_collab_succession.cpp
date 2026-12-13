// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_succession_channel.h"
#include "../src/core/collab_wire.h"
#include <memory>

namespace {
using namespace bl::collab;

std::filesystem::path scratch(const char *name) {
  return std::filesystem::path(test_dir()) / ("0738-" + std::string(name) + "-" + std::to_string(test_run_stamp()));
}

const std::string genesis = revision_id({}, {{"scene", "initial"}, {"admin", "host"}});
const std::string granted = revision_id({genesis}, {{"scene", "initial"}, {"admin", "host and editor"}});
const std::string draft = revision_id({granted}, {{"scene", "offline edit"}, {"admin", "host and editor"}});
const std::string published = revision_id({granted}, {{"scene", "shared edit"}, {"admin", "successor"}});

struct Device {
  std::string id;
  std::set<std::string> installed{genesis, granted, draft, published};
  Succession node;

  Device(const std::filesystem::path &dir, const SuccessionConfig &cfg, std::string name,
         Succession::Ranking ranking = {})
      : id(name), node(dir / name, cfg, name, [this](const std::string &s) { return installed.count(s) != 0; },
                       std::move(ranking)) {}
};

void open(Device &d, bool bootstrap = true) {
  std::string error;
  CHECK(d.node.open(bootstrap, error));
}

SuccessionReply replicate(Device &leader, Device &follower);

void elect(Device &candidate, Device &follower) {
  SuccessionVote vote;
  CHECK(candidate.node.begin_election({candidate.id, follower.id}, vote));
  const auto reply = follower.node.vote(candidate.id, vote);
  CHECK(reply.accepted);
  CHECK(candidate.node.voted(follower.id, reply));
  CHECK(candidate.node.is_leader());
  CHECK(!candidate.node.has_authority());
  CHECK(!candidate.node.propose(published));
  replicate(candidate, follower);
  CHECK(candidate.node.has_authority());
}

SuccessionReply replicate(Device &leader, Device &follower) {
  SuccessionAppend append;
  CHECK(leader.node.append_for(follower.id, append));
  auto reply = follower.node.append(leader.id, append);
  CHECK(reply.accepted);
  leader.node.acknowledged(follower.id, reply);
  return reply;
}
} // namespace

namespace { void channel_cases(); }

void run_collab_authority_session_tests();
void run_collab_succession_link_tests();

void run_collab_succession_tests() {
  run_collab_authority_session_tests();
  run_collab_succession_link_tests();
  channel_cases();
  test("collab succession: two connected voters transfer a committed administration change", [] {
    auto dir = scratch("transfer");
    SuccessionConfig cfg{"session", genesis, {"A", "B"}};
    Device a(dir, cfg, "A"), b(dir, cfg, "B");
    open(a);
    open(b);
    elect(a, b);
    CHECK(a.node.propose(granted));
    uint64_t term = 0;
    CHECK(!a.node.transfer("B", term));
    replicate(a, b);
    replicate(a, b);
    CHECK(b.node.committed_snapshot() == granted);
    CHECK(a.node.transfer("B", term));
    CHECK(!a.node.is_leader());
    SuccessionVote vote;
    CHECK(!b.node.accept_transfer("guest", term, vote));
    CHECK(b.node.accept_transfer("A", term, vote));
    CHECK(vote.term > term);
    CHECK(!b.node.is_leader());
    CHECK(b.node.voted("A", a.node.vote("B", vote)));
    replicate(b, a);
    CHECK(b.node.propose(published));
    replicate(b, a);
    replicate(b, a);
    CHECK(a.node.committed_snapshot() == published);
    Device restarted(dir, cfg, "B");
    open(restarted, false);
    CHECK(!restarted.node.is_leader());
    CHECK(restarted.node.committed_snapshot() == published);
    CHECK(restarted.node.begin_election({"B"}, vote));
    CHECK(!restarted.node.is_leader());
    CHECK(!restarted.node.propose(draft));
  });

  test("collab succession: a majority continues while the isolated former host keeps its edit unpublished", [] {
    auto dir = scratch("partition");
    SuccessionConfig cfg{"session", genesis, {"A", "B", "C"}};
    Device a(dir, cfg, "A"), b(dir, cfg, "B"), c(dir, cfg, "C");
    open(a);
    open(b);
    open(c);
    elect(a, b);
    CHECK(a.node.propose(granted));
    auto old_ack = replicate(a, b);
    replicate(a, b);
    CHECK(a.node.propose(draft));
    SuccessionAppend delayed;
    CHECK(a.node.append_for("B", delayed));
    CHECK(!a.node.acknowledged("B", old_ack));
    CHECK(a.node.committed_snapshot() == granted);
    SuccessionVote vote;
    CHECK(!c.node.begin_election({"B", "C"}, vote));
    c.node.voted("A", {a.node.term(), false}); // Term notice without the missing log.
    CHECK(c.node.begin_election({"C"}, vote));
    CHECK(vote.term > a.node.term());
    CHECK(!b.node.vote("C", vote).accepted);
    CHECK(!c.node.is_leader());
    elect(b, c);
    CHECK(b.node.committed_snapshot() == granted);
    CHECK(b.node.propose(published));
    replicate(b, c);
    replicate(b, c);
    CHECK(c.node.committed_snapshot() == published);
    auto stale = b.node.append("A", delayed);
    CHECK(!stale.accepted);
    CHECK(!a.node.acknowledged("B", stale));
    CHECK(!a.node.is_leader());
    CHECK(!a.node.propose(draft));
    replicate(b, a);
    CHECK(a.node.committed_snapshot() == published);
  });

  test("collab succession: only distinct configured replicas count toward an even-sized majority", [] {
    auto dir = scratch("identities");
    SuccessionConfig cfg{"session", genesis, {"A", "B", "C", "D"}};
    Device a(dir, cfg, "A"), b(dir, cfg, "B"), c(dir, cfg, "C");
    open(a);
    open(b);
    open(c);
    SuccessionVote vote;
    CHECK(a.node.begin_election({"A","B","C"}, vote));
    auto first = b.node.vote("A", vote);
    CHECK(first.accepted);
    CHECK(!a.node.voted("guest", first));
    CHECK(!a.node.voted("A", first));
    CHECK(!a.node.voted("B", first));
    CHECK(!a.node.voted("B", first));
    CHECK(!a.node.is_leader());
    CHECK(a.node.voted("C", c.node.vote("A", vote)));
    replicate(a, b);
    CHECK(!a.node.has_authority());
    replicate(a, c);
    CHECK(a.node.has_authority());
    CHECK(a.node.propose(granted));
    auto ack = replicate(a, b);
    CHECK(!a.node.acknowledged("B", ack));
    CHECK(!a.node.acknowledged("guest", ack));
    CHECK(!a.node.acknowledged("A", ack));
    SuccessionAppend packet;
    CHECK(!a.node.append_for("guest", packet));
    auto term = a.node.term();
    CHECK(!a.node.vote("guest", {term + 10, 0, 0}).accepted);
    CHECK(a.node.is_leader() && a.node.term() == term);
    CHECK(a.node.committed_snapshot() == genesis);
    replicate(a, c);
    CHECK(a.node.committed_snapshot() == granted);
  });

  test("collab succession: a trusted successor needs the complete snapshot and the committed nomination", [] {
    auto dir = scratch("readiness");
    SuccessionConfig cfg{"session", genesis, {"A", "B", "C"}};
    auto ranks = [&](const std::string &s) {
      return s == granted ? std::vector<std::string>{"C", "A"} : cfg.voters;
    };
    Device a(dir, cfg, "A", ranks), b(dir, cfg, "B", ranks), c(dir, cfg, "C", ranks);
    open(a);
    open(b);
    open(c);
    elect(a, b);
    a.installed.erase(granted);
    CHECK(!a.node.propose(granted));
    a.installed.insert(granted);
    CHECK(a.node.propose(granted));
    c.installed.erase(granted);
    SuccessionAppend packet;
    CHECK(a.node.append_for("C", packet));
    CHECK(!c.node.append("A", packet).accepted);
    CHECK(a.node.committed_snapshot() == genesis);
    c.installed.insert(granted);
    replicate(a, c);
    replicate(a, b);
    replicate(a, b);
    replicate(a, c);
    SuccessionVote vote;
    CHECK(!b.node.begin_election({"B"}, vote));
    uint64_t term = 0;
    CHECK(!a.node.transfer("B", term));
    c.installed.erase(granted);
    CHECK(!c.node.begin_election({"B", "C"}, vote));
    c.installed.insert(granted);
    CHECK(c.node.begin_election({"B", "C"}, vote));
    CHECK(c.node.voted("B", b.node.vote("C", vote)));
    CHECK(c.node.committed_snapshot() == granted);
  });

  test("collab succession: restart fences the previous writer and retains its one vote per term", [] {
    auto dir = scratch("restart");
    SuccessionConfig cfg{"session", genesis, {"A", "B", "C"}};
    Device old(dir, cfg, "C");
    open(old);
    SuccessionVote term1{1, 0, 0}, term2{2, 0, 0};
    CHECK(old.node.vote("A", term1).accepted);
    Device current(dir, cfg, "C");
    open(current, false);
    CHECK(current.node.term() == term1.term);
    CHECK(!current.node.vote("B", term1).accepted);
    CHECK(current.node.vote("A", term1).accepted);
    CHECK(!old.node.vote("A", term2).accepted);
    CHECK(current.node.vote("B", term2).accepted);
    Device after(dir, cfg, "C");
    open(after, false);
    CHECK(after.node.term() == term2.term);
    CHECK(!after.node.vote("A", term2).accepted);
    CHECK(after.node.vote("B", term2).accepted);
    CHECK(!after.node.vote("A", term1).accepted);
    std::string error;
    SuccessionConfig replacement{"session", genesis, {"A", "D", "C"}};
    Device changed(dir, replacement, "C");
    CHECK(!changed.node.open(true, error));
    Device missing(scratch("missing"), cfg, "C");
    CHECK(!missing.node.open(false, error));
    Device single(dir, {"single", genesis, {"A"}}, "A");
    CHECK(!single.node.open(true, error));
    Device duplicate(dir, {"duplicates", genesis, {"A", "A", "C"}}, "A");
    CHECK(!duplicate.node.open(true, error));
    Device outsider(dir, cfg, "guest");
    CHECK(!outsider.node.open(true, error));
  });
}

namespace {
struct Packet {
  std::string from, to, bytes;
};

struct VoterNetwork {
  std::filesystem::path dir;
  const std::string project = std::string(32, 'e');
  Store source;
  Revision root, middle, tip;
  SuccessionConfig cfg;
  std::map<std::string, std::unique_ptr<SuccessionSnapshots>> archives;
  std::map<std::string, std::unique_ptr<SuccessionChannel>> devices;
  std::map<std::string, std::set<std::string>> links;
  std::deque<Packet> messages;
  uint64_t now = 0;
  std::string error;

  VoterNetwork(const char *label, std::vector<std::string> ids, std::vector<std::string> nominees)
      : dir(scratch(label)), source(dir / "source") {
    CHECK(source.open(error));
    RecordMap data{{"project/id", project}, {"scene", "root-only value"}};
    CHECK(source.commit(data, root, error));
    data["scene"] = "history-only value";
    CHECK(source.commit(data, middle, error));
    data["scene"] = "final value";
    CHECK(source.commit(data, tip, error));
    cfg.session = "test-session";
    cfg.voters = ids;
    for (const auto &id : ids) {
      archives[id] = std::make_unique<SuccessionSnapshots>(dir / id / "archive", project, root.id);
      CHECK(archives[id]->open(error));
      std::string digest;
      CHECK(archives[id]->stage(source, {root.id, "initial permissions", nominees}, digest, error));
      if (cfg.genesis.empty()) cfg.genesis = digest;
      CHECK(digest == cfg.genesis);
      start(id, true);
      for (const auto &peer : ids) if (peer != id) links[id].insert(peer);
    }
  }
  void start(const std::string &id, bool bootstrap) {
    devices[id] = std::make_unique<SuccessionChannel>(dir / id / "state", *archives[id], cfg, id,
        [this, id](const std::string &to, const std::string &bytes) { messages.push_back({id, to, bytes}); });
    CHECK(devices[id]->open(bootstrap, error));
  }
  void tick() {
    now += 250;
    for (auto &d : devices) d.second->tick(now, links[d.first]);
  }
  void drain(const std::function<bool(const Packet &)> &deliver = {}) {
    size_t limit = 2048;
    while (!messages.empty() && limit > 0) {
      Packet pkt = std::move(messages.front());
      messages.pop_front();
      --limit;
      if (links[pkt.from].count(pkt.to) && (!deliver || deliver(pkt)))
        devices.at(pkt.to)->receive(pkt.from, pkt.bytes, now);
    }
    CHECK(messages.empty());
  }
  void rounds(int n) {
    for (int i = 0; i < n; ++i) { tick(); drain(); }
  }
  void isolate(const std::string &id) {
    links[id].clear();
    for (auto &entry : links) entry.second.erase(id);
    tick();
    drain();
  }
  std::string stage(const std::string &id, const std::vector<std::string> &nominees) {
    std::string digest;
    CHECK(archives[id]->stage(source, {tip.id, std::string("private\0role", 12), nominees}, digest, error));
    return digest;
  }
};

void four_voter_recovery(bool stall_preferred) {
  const std::vector<std::string> nominees{"A", "B"};
  VoterNetwork n(stall_preferred ? "four-fallback" : "four-synchronized", {"A", "B", "C", "D"}, nominees);
  n.rounds(12);
  auto &a = *n.devices["A"], &b = *n.devices["B"], &c = *n.devices["C"], &d = *n.devices["D"];
  CHECK(a.has_authority());
  auto snapshot = n.stage("A", nominees);
  SuccessionReceipt receipt;
  CHECK(a.submit(granted, snapshot, receipt));
  for (int i = 0; i < 8 && !(c.committed(receipt) && d.committed(receipt)); ++i) {
    n.tick();
    n.drain([](const Packet &p) { return p.from != "B" && p.to != "B"; });
  }
  CHECK(a.committed(receipt) && c.committed(receipt) && d.committed(receipt));
  CHECK(!b.committed(receipt) && b.node().log().size() < receipt.index);
  n.isolate("A");

  bool c_replicated = false, d_replicated = false, served = false, stale_authority = false;
  size_t withheld = 0;
  const auto observe = [&] {
    c_replicated |= c.node().replication_leader();
    d_replicated |= d.node().replication_leader();
    SuccessionReceipt unused;
    for (auto *voter : {&c, &d}) {
      served |= voter->has_authority() || voter->node().is_leader() || voter->node().has_authority() ||
                voter->begin_read(draft, unused) || voter->submit(draft, snapshot, unused);
    }
    stale_authority |= b.has_authority() && !b.committed(receipt);
  };
  for (int i = 0; i < 120 && !b.has_authority(); ++i) {
    // Every device ticks at the same virtual instant before delivery of any packet.
    n.tick();
    observe();
    n.drain([&](const Packet &p) {
      observe();
      // Drop only C's own pre-vote requests. Its status, votes for D and replication still flow.
      if (stall_preferred && p.from == "C" && p.bytes.size() > 68 && p.bytes[68] == 'P') {
        ++withheld;
        return false;
      }
      return true;
    });
    observe();
  }
  CHECK(c_replicated || d_replicated);
  if (stall_preferred) CHECK(withheld > 0 && d_replicated && !c_replicated);
  CHECK(!served && !stale_authority);
  CHECK(b.has_authority() && b.committed(receipt));
  SuccessionReceipt read;
  CHECK(b.begin_read(published, read));
  n.rounds(4);
  TrustedManifest m;
  CHECK(b.finish_read(read, m, n.error) && m.head == n.tip.id && m.nominees == nominees);
}

void channel_cases() {
  test("collab succession: synchronized recovery contenders restore the nominated host in four voters", [] {
    four_voter_recovery(false);
  });
  test("collab succession: a stalled preferred contender yields to a second recovery voter", [] {
    four_voter_recovery(true);
  });
  test("collab succession: the only current voting-only replica restores an eligible host without serving edits", [] {
    const std::vector<std::string> nominees{"A", "B"};
    VoterNetwork n("recover-through-voter", {"A", "B", "C"}, nominees);
    n.rounds(12);
    auto &a = *n.devices["A"], &b = *n.devices["B"], &c = *n.devices["C"];
    CHECK(a.has_authority());
    CHECK(a.node().committed_index() > 0);
    CHECK(b.node().committed_index() == a.node().committed_index());
    CHECK(c.node().committed_index() == a.node().committed_index());

    std::string latest;
    CHECK(n.archives["A"]->stage(n.source, {n.middle.id, "retained grant", nominees}, latest, n.error));
    SuccessionReceipt isolated_commit;
    CHECK(a.submit(granted, latest, isolated_commit));
    for (int i = 0; i < 6 && !c.committed(isolated_commit); ++i) {
      n.tick();
      n.drain([](const Packet &p) { return p.from != "B" && p.to != "B"; });
    }
    CHECK(a.committed(isolated_commit) && c.committed(isolated_commit));
    CHECK(!b.committed(isolated_commit) && b.node().log().size() < isolated_commit.index);
    TrustedManifest m;
    CHECK(!n.archives["B"]->read(latest, m, n.error));
    n.isolate("A");

    bool saw_recovery = false, c_served = false, stale_election = false;
    const auto observe = [&] {
      saw_recovery |= c.node().replication_leader();
      SuccessionReceipt refused;
      c_served |= c.node().is_leader() || c.node().has_authority() || c.has_authority() ||
                  c.submit(genesis, latest, refused) || c.begin_read(genesis, refused);
      if (b.node().is_leader()) {
        const auto &log = b.node().log();
        const auto index = isolated_commit.index;
        stale_election |= !index || index > log.size() || log[size_t(index - 1)].snapshot != latest ||
                          log[size_t(index - 1)].operation != granted;
      }
      stale_election |= b.has_authority() && !b.committed(isolated_commit);
    };
    // Inspect after each delivered frame, including intermediate replication-only leadership.
    const auto run_observed = [&](int rounds) {
      for (int i = 0; i < rounds; ++i) {
        n.tick();
        observe();
        n.drain([&](const Packet &) { observe(); return true; });
        observe();
      }
    };
    run_observed(48);
    CHECK(saw_recovery && !c_served && !stale_election);
    CHECK(b.has_authority() && b.committed(isolated_commit));
    SuccessionReceipt read, edit;
    CHECK(b.begin_read(draft, read));
    CHECK(!b.finish_read(read, m, n.error));
    run_observed(4);
    CHECK(b.finish_read(read, m, n.error));
    CHECK(m.head == n.middle.id && m.administration == "retained grant" && m.nominees == nominees);
    auto next = n.stage("B", nominees);
    CHECK(b.submit(published, next, edit));
    CHECK(!b.committed(edit));
    run_observed(8);
    CHECK(b.committed(edit) && c.committed(edit) && !a.committed(edit));
    CHECK(c.read_committed(m, n.error) && m.head == n.tip.id);
    CHECK(!c_served && !stale_election);
  });

  test("collab succession: an established nominee completes a fresh read and edit with a non-nominated voter", [] {
    VoterNetwork n("established-nominee", {"A", "B", "C"}, {"A", "B"});
    n.rounds(12);
    auto &a = *n.devices["A"], &b = *n.devices["B"], &c = *n.devices["C"];
    const std::vector<std::string> nominees{"A", "B"};
    std::string initial;
    CHECK(n.archives["A"]->stage(n.source, {n.middle.id, "previous grant", nominees}, initial, n.error));
    SuccessionReceipt before;
    CHECK(a.submit(granted, initial, before));
    n.rounds(8);
    CHECK(a.committed(before) && b.committed(before) && c.committed(before));

    n.isolate("A");
    n.rounds(32);
    CHECK(b.has_authority() && !a.has_authority() && !c.has_authority());
    SuccessionReceipt read, edit;
    TrustedManifest m;
    CHECK(b.begin_read(draft, read));
    CHECK(!b.finish_read(read, m, n.error));
    n.rounds(4);
    CHECK(b.finish_read(read, m, n.error));
    CHECK(m.head == n.middle.id && m.administration == "previous grant" && m.nominees == nominees);
    auto next = n.stage("B", nominees);
    CHECK(b.submit(published, next, edit));
    CHECK(!b.committed(edit));
    n.rounds(8);
    CHECK(b.committed(edit) && c.committed(edit));
    CHECK(!a.committed(edit));
    CHECK(c.read_committed(m, n.error) && m.head == n.tip.id && m.nominees == nominees);
  });

  test("collab succession: A and B cannot publish a sole successor while C is missing its snapshot", [] {
    VoterNetwork n("prepare-only-successor", {"A", "B", "C"}, {"A", "B"});
    n.rounds(12);
    auto &a = *n.devices["A"], &b = *n.devices["B"], &c = *n.devices["C"];
    auto next = n.stage("A", {"C"});
    SuccessionReceipt receipt;
    CHECK(a.submit(granted, next, receipt));
    for (int i = 0; i < 10; ++i) {
      n.tick();
      n.drain([](const Packet &p) { return p.from != "C" && p.to != "C"; });
    }
    CHECK(!a.committed(receipt));
    CHECK(b.node().log().size() < receipt.index && c.node().log().size() < receipt.index);
    TrustedManifest m;
    CHECK(b.read_committed(m, n.error) && m.nominees == std::vector<std::string>({"A", "B"}));
    n.rounds(12);
    CHECK(a.committed(receipt) && c.committed(receipt));
    n.isolate("A");
    n.rounds(32);
    CHECK(c.has_authority() && c.read_committed(m, n.error) && m.head == n.tip.id);
    // Restore A from disk and rejoin the existing majority under the committed C-only nomination.
    n.start("A", false);
    n.links["A"] = {"B", "C"};
    n.links["B"].insert("A");
    n.links["C"].insert("A");
    n.rounds(24);
    auto &restarted = *n.devices["A"];
    CHECK(!restarted.has_authority() && restarted.committed(receipt));
    CHECK(restarted.read_committed(m, n.error) && m.nominees == std::vector<std::string>{"C"});
    CHECK(c.has_authority());
  });

  test("collab succession: a failed host disk cannot suppress the two healthy voters", [] {
    VoterNetwork n("failed-store", {"A", "B", "C"}, {"A", "B", "C"});
    n.rounds(12);
    auto &a = *n.devices["A"], &b = *n.devices["B"], &c = *n.devices["C"];
    CHECK(a.has_authority());
    // Reopen the same private durable store to fence subsequent writes by the original writer.
    SuccessionSnapshots reopened_archive(n.dir / "A" / "archive", n.project, n.root.id);
    SuccessionChannel reopened(n.dir / "A" / "state", reopened_archive, n.cfg, "A",
                               [](const std::string &, const std::string &) {});
    CHECK(reopened.open(false, n.error));
    SuccessionReceipt r;
    CHECK(!a.submit(draft, n.cfg.genesis, r));
    CHECK(!a.node().healthy());
    n.rounds(40);
    CHECK(b.has_authority() != c.has_authority());
    auto &leader = b.has_authority() ? b : c;
    CHECK(leader.submit(granted, n.cfg.genesis, r));
    n.rounds(4);
    CHECK(leader.committed(r));
  });

  test("collab succession: an old host with only one link yields to three connected voters out of five", [] {
    VoterNetwork n("five-partial", {"A", "B", "C", "D", "E"}, {"A", "B", "C", "D", "E"});
    n.rounds(12);
    auto &a = *n.devices["A"], &b = *n.devices["B"];
    CHECK(a.has_authority());
    n.links = {{"A", {"B"}}, {"B", {"A", "C", "D"}}, {"C", {"B", "D"}}, {"D", {"B", "C"}}, {"E", {}}};
    n.rounds(48);
    CHECK(!a.has_authority());
    auto *leader = b.has_authority() ? &b :
                   n.devices["C"]->has_authority() ? n.devices["C"].get() : n.devices["D"].get();
    CHECK(leader->has_authority());
    SuccessionReceipt r;
    CHECK(!a.begin_read(granted, r));
    CHECK(leader->submit(granted, n.cfg.genesis, r));
    n.rounds(4);
    CHECK(leader->committed(r));
  });
  test("collab succession: election alone cannot authorize reads or writes before a barrier is replicated", [] {
    VoterNetwork n("wire-barrier", {"A", "B"}, {"A", "B"});
    auto &a = *n.devices["A"];
    auto stop_after_ballots = [&](const Packet &) { return !a.node().is_leader(); };
    for (int i = 0; i < 12 && !a.node().is_leader(); ++i) { n.tick(); n.drain(stop_after_ballots); }
    CHECK(a.node().is_leader());
    CHECK(!a.has_authority());
    SuccessionReceipt write, read;
    CHECK(!a.submit(granted, n.cfg.genesis, write));
    CHECK(!a.begin_read(published, read));
    n.rounds(2);
    CHECK(a.has_authority());
    CHECK(a.submit(granted, n.cfg.genesis, write));
    CHECK(!a.committed(write));
    n.rounds(2);
    CHECK(a.committed(write));
  });
  test("collab succession: encoded election recovers a new nominee before it hears the commit index", [] {
    VoterNetwork n("new-nominee", {"A", "B", "X"}, {"A", "B"});
    n.rounds(10);
    auto &a = *n.devices["A"], &x = *n.devices["X"];
    CHECK(a.has_authority());
    auto change = n.stage("A", {"X"});
    SuccessionReceipt proposal;
    CHECK(a.submit(granted, change, proposal));
    // B misses the entry, X stores it, and A disappears as soon as its receipt commits.
    auto cut = [&](const Packet &p) {
      return p.to != "B" && p.from != "B" && !a.committed(proposal);
    };
    for (int i = 0; i < 4 && !a.committed(proposal); ++i) { n.tick(); n.drain(cut); }
    CHECK(a.committed(proposal));
    CHECK(!x.committed(proposal));
    CHECK(!n.devices["B"]->committed(proposal));
    n.isolate("A");
    n.rounds(18);
    CHECK(x.has_authority());
    CHECK(x.committed(proposal));
    TrustedManifest m;
    CHECK(x.read_committed(m, n.error) && m.head == n.tip.id && m.nominees == std::vector<std::string>{"X"});
    CHECK(!a.has_authority());
    CHECK(!a.submit(draft, change, proposal));
    CHECK(!a.begin_read(published, proposal));
  });

  test("collab succession: a connected stale higher-ranked voter yields to a fresh lower-ranked voter", [] {
    VoterNetwork n("stale-rank", {"A", "B", "C"}, {"A", "B", "C"});
    n.rounds(10);
    auto &a = *n.devices["A"], &b = *n.devices["B"], &c = *n.devices["C"];
    auto change = n.stage("A", n.cfg.voters);
    SuccessionReceipt proposal;
    CHECK(a.submit(granted, change, proposal));
    for (int i = 0; i < 4; ++i) {
      n.tick();
      n.drain([](const Packet &p) { return p.from != "B" && p.to != "B"; });
    }
    CHECK(c.committed(proposal));
    CHECK(!b.committed(proposal));
    n.isolate("A");
    n.rounds(18);
    CHECK(c.has_authority());
    CHECK(!b.has_authority());
    CHECK(b.committed(proposal));
    TrustedManifest m;
    Store recovered(n.dir / "restored");
    CHECK(recovered.open(n.error));
    CHECK(n.archives["B"]->restore(change, recovered, m, n.error));
    CHECK(m.head == n.tip.id && m.administration == std::string("private\0role", 12));
    CHECK(recovered.head().empty());
    for (const Revision *expected : {&n.root, &n.middle, &n.tip}) {
      Revision r;
      CHECK(recovered.read_revision(expected->id, r, n.error));
      CHECK(r.parents == expected->parents && r.records == expected->records);
    }
  });

  test("collab succession: planned wire transfer preserves unique receipts across a restart", [] {
    VoterNetwork n("wire-transfer", {"A", "B"}, {"A", "B"});
    n.rounds(10);
    auto &a = *n.devices["A"];
    auto change = n.stage("A", n.cfg.voters);
    SuccessionReceipt r, retry;
    CHECK(a.submit(granted, change, r));
    CHECK(!a.committed(r));
    CHECK(a.submit(granted, change, retry) && r.index == retry.index && r.term == retry.term);
    CHECK(!a.submit(granted, n.cfg.genesis, retry));
    n.rounds(4);
    CHECK(a.committed(r));
    CHECK(a.transfer("B"));
    CHECK(!a.has_authority());
    n.drain();
    n.rounds(2);
    CHECK(n.devices["B"]->has_authority());
    CHECK(n.devices["B"]->submit(granted, change, retry));
    CHECK(retry.term == r.term && retry.index == r.index && n.devices["B"]->committed(retry));
    auto forged = r;
    forged.operation = published;
    CHECK(!n.devices["B"]->committed(forged));
    n.start("B", false);
    CHECK(n.devices["B"]->committed(r));
    CHECK(!n.devices["B"]->has_authority());
    n.rounds(20);
    auto &leader = a.has_authority() ? a : *n.devices["B"];
    CHECK(leader.submit(granted, change, retry) && leader.committed(retry));
    CHECK(retry.term == r.term && retry.index == r.index);
    CHECK(!leader.submit(granted, n.cfg.genesis, retry));
    TrustedManifest m;
    SuccessionReceipt read;
    CHECK(leader.begin_read(draft, read));
    CHECK(!leader.finish_read(read, m, n.error));
    n.rounds(2);
    CHECK(leader.finish_read(read, m, n.error) && m.head == n.tip.id);
    CHECK(!leader.begin_read(draft, retry));
    // Keep the link apparently connected while dropping all ACKs, then report the disconnect.
    CHECK(leader.begin_read(published, read));
    for (int i = 0; i < 4; ++i) { n.tick(); n.drain([](const Packet &) { return false; }); }
    CHECK(!leader.finish_read(read, m, n.error));
    CHECK(!leader.committed(read));
    n.isolate("A");
    CHECK(!leader.begin_read(genesis, retry));
    CHECK(!leader.submit(genesis, change, retry));
  });

  test("collab succession: private voter frames reject outsiders and foreign configurations", [] {
    VoterNetwork n("wire-identity", {"A", "B"}, {"A", "B"});
    n.links["A"].insert("guest");
    n.tick();
    CHECK(!n.messages.empty());
    if (n.messages.empty()) return;
    const Packet p = n.messages.front();
    auto &recipient = *n.devices[p.to];
    CHECK(p.to != "guest");
    CHECK(!recipient.receive("guest", p.bytes, n.now));
    auto foreign = p.bytes;
    auto binding = foreign.find(recipient.binding());
    CHECK(binding != std::string::npos);
    if (binding == std::string::npos) return;
    foreign[binding] = foreign[binding] == 'a' ? 'b' : 'a';
    CHECK(!recipient.receive(p.from, foreign, n.now));
    CHECK(!recipient.receive(p.from, p.bytes.substr(0, p.bytes.size() - 1), n.now));
    CHECK(!recipient.receive(p.from, p.bytes + std::string(17u << 20, 'x'), n.now));
    CHECK(recipient.receive(p.from, p.bytes, n.now));
    n.drain();
    n.rounds(10);
    CHECK(n.devices["A"]->has_authority());
  });

  test("collab succession: restoring trusted snapshots rejects foreign, corrupt and missing history", [] {
    VoterNetwork n("archive-validation", {"A","B"}, {"A","B"});
    auto change = n.stage("A", n.cfg.voters);
    std::string bytes;
    CHECK(n.archives["A"]->bundle(change, bytes, n.error));
    TrustedManifest m;
    CHECK(!n.archives["B"]->read(change, m, n.error));
    CHECK(!n.archives["B"]->install(genesis, bytes, n.error));
    CHECK(!n.archives["B"]->install(change, bytes.substr(0, bytes.size() / 2), n.error));
    SuccessionSnapshots alien(n.dir / "foreign", std::string(32, 'b'), n.root.id);
    CHECK(alien.open(n.error));
    CHECK(!alien.install(change, bytes, n.error));
    SuccessionSnapshots wrong_root(n.dir / "wrong-root", n.project, n.middle.id);
    CHECK(wrong_root.open(n.error));
    CHECK(!wrong_root.install(change, bytes, n.error));
    std::string middle;
    CHECK(encode_revision(n.middle, middle));
    auto at = bytes.find(middle);
    CHECK(at != std::string::npos && at >= 4);
    if (at == std::string::npos || at < 4) return;
    bytes.erase(at - 4, middle.size() + 4);
    const auto missing_parent = revision_id({}, {{"bundle", bytes}});
    CHECK(!n.archives["B"]->install(missing_parent, bytes, n.error));
    CHECK(!n.archives["B"]->read(missing_parent, m, n.error));
    CHECK(n.archives["B"]->read(n.cfg.genesis, m, n.error) && m.head == n.root.id);
  });
}
} // namespace

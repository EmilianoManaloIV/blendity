// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_identity.h"
#include "../src/editor/collab_authority_session.h"
#include "../src/editor/collab_voter_queue.h"
#include <deque>

namespace {
using namespace bl::collab;
using Path = std::filesystem::path;

// Only the kind byte matters to the outbound queue. Vary payload sizes to
// distinguish each replacement and check accounting independently of the wire codec.
std::string queued_frame(char kind, size_t payload) {
  return std::string(68, '\0') + kind + std::string(payload, 'x');
}

AuthorityDevice device(const std::string &name) {
  const auto seed = std::string(32, name.front());
  return {name, identity_public_key(seed), [seed](const std::string &bytes) { return identity_sign(seed, bytes); }};
}

struct AuthorityFixture {
  Path dir;
  AuthorityRoster roster;
  Revision root;
  std::map<std::string, std::unique_ptr<Store>> projects;
  std::map<std::string, std::unique_ptr<AuthoritySession>> actors;
  std::string error, digest, bundle;
  const std::string initial_admin = std::string("viewer\0editor", 13);
  uint64_t now = 0;

  bool setup_result(bool ok, const char *step, const std::string &id) const {
    if (!ok) std::printf("    authority %s on %s in %s: %s\n", step, id.c_str(), dir.u8string().c_str(),
                         error.empty() ? "(no error text)" : error.c_str());
    return ok;
  }

  AuthorityFixture(const char *label, std::vector<std::string> ids)
      : dir(Path(test_dir()) / ("0738-authority-" + std::string(label) + "-" + std::to_string(test_run_stamp()))) {
    roster.session = "private-project-session";
    roster.project = std::string(32, 'd');
    roster.voters = std::move(ids);
    for (const auto &name : roster.voters) {
      auto d = device(name);
      roster.pins[name] = net::sha256(d.public_key);
      projects[name] = std::make_unique<Store>(dir / name / "project");
      CHECK(setup_result(projects[name]->open(error), "open project store", name));
      actors[name] = std::make_unique<AuthoritySession>(dir / name / "authority", std::move(d));
    }
    CHECK(setup_result(projects["A"]->commit({{"project/id", roster.project}, {"scene", "initial"}}, root, error),
                       "commit project root", "A"));
    roster.root = root.id;
  }
  bool provision() {
    error.clear();
    return setup_result(actors["A"]->provision_host(roster, *projects["A"], {root.id, initial_admin, {"A","B"}},
                                                  digest, bundle, error), "provision host", "A");
  }
  bool backup(const std::string &id) {
    error.clear();
    return setup_result(actors[id]->provision_backup(roster, digest, bundle, error), "provision backup", id);
  }
  Revision edit(const std::string &parent, const std::string &scene) const {
    Revision r{"", {parent}, {{"project/id", roster.project}, {"scene", scene}}};
    r.id = revision_id(r.parents, r.records);
    return r;
  }
  bool apply(const std::string &name, const AuthorityEvent &e) {
    auto &store = *projects[name];
    auto &actor = *actors[name];
    auto prior = store.head();
    if (!actor.restore(e, store, error)) return false;
    CHECK(store.head() == prior);
    Revision exact;
    if (!store.read_revision(e.manifest.head, exact, error) || exact.id != e.manifest.head) return false;
    if (prior != exact.id) {
      MergeResult plan;
      Revision installed;
      if (!store.merge(exact.id, plan, error) || !plan.conflicts.empty() ||
          !store.resolve(plan, {}, installed, error) || installed.id != exact.id) return false;
    }
    // The serialized test worker has installed both the exact revision and these administration bytes.
    applied_admin[name] = e.manifest.administration;
    return actor.applied(e);
  }
  std::map<std::string, std::string> applied_admin;

  template<class Predicate> bool until(Predicate done) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(15);
    do {
      now += 8;
      for (auto &a : actors) a.second->tick(now);
      if (done()) return true;
      std::this_thread::sleep_for(std::chrono::milliseconds(3));
    } while (std::chrono::steady_clock::now() < deadline);
    return false;
  }
  bool connect(const std::string &left, const std::string &right) {
    auto &a = *actors[left], &b = *actors[right];
    TransportOptions options;
    options.bind_address = "127.0.0.1";
    std::string offer, answer;
    if (!a.offer(right, options, error) || !until([&] { offer = a.local_invite(right); return !offer.empty(); })) return false;
    CHECK(!b.join(left, offer, net::sha256("foreign offer"), options, error));
    if (!b.join(left, offer, PeerTransport::invite_digest(offer), options, error) ||
        !until([&] { answer = b.local_invite(left); return !answer.empty(); })) return false;
    CHECK(!a.approve_answer(right, answer, net::sha256("foreign answer")));
    if (!a.approve_answer(right, answer, PeerTransport::invite_digest(answer))) return false;
    return until([&] { return a.ready_peers().count(right) && b.ready_peers().count(left); });
  }
  bool event(const std::string &id, AuthorityEventKind kind, AuthorityEvent &out) {
    return until([&] { out = actors[id]->poll(); return out.kind == kind; });
  }
};
} // namespace

void run_collab_authority_session_tests() {
  test("collab authority: one send per heartbeat still delivers fresh append and status frames", [] {
    using namespace bl::collab::voter_queue;
    std::deque<std::string> queue;
    size_t bytes = 0;
    for (size_t tick = 0; tick < 8; ++tick) {
      const auto status = queued_frame(tick % 2 ? 'Q' : 'S', tick);
      const auto append = queued_frame('A', 20 - tick);
      CHECK(enqueue(queue, bytes, status));
      CHECK(enqueue(queue, bytes, append));
      CHECK(queue.size() == 2);
      if (queue.size() != 2) return;
      // Moving every replacement to the back would always send status first.
      CHECK(queue.front() == (tick % 2 ? append : status));
      CHECK(queue.back() == (tick % 2 ? status : append));
      CHECK(bytes == status.size() + append.size());
      bytes -= queue.front().size();
      queue.pop_front();
    }
  });
  test("collab authority: queued replacements retain their slots and obey the shared byte budget", [] {
    using namespace bl::collab::voter_queue;
    std::deque<std::string> queue;
    const auto status = queued_frame('S', 3), recovery = queued_frame('Q', 5);
    const auto append = queued_frame('A', 4), reply = queued_frame('a', 2);
    const auto vote = queued_frame('V', 1);
    const size_t other_peers = queue_budget - recovery.size() - append.size() - reply.size()
                               - (max_queued_per_peer - 3) * vote.size();
    size_t bytes = other_peers;
    CHECK(enqueue(queue, bytes, status));
    CHECK(enqueue(queue, bytes, append));
    CHECK(enqueue(queue, bytes, reply));
    for (size_t i = 3; i < max_queued_per_peer; ++i) CHECK(enqueue(queue, bytes, vote));
    CHECK(bytes == queue_budget - 2);
    CHECK(enqueue(queue, bytes, recovery));
    CHECK(bytes == queue_budget);
    CHECK(enqueue(queue, bytes, queued_frame('a', 1)));
    CHECK(bytes == queue_budget - 1);
    CHECK(enqueue(queue, bytes, queued_frame('A', 5)));
    CHECK(bytes == queue_budget);
    CHECK(queue.size() == max_queued_per_peer);
    if (queue.size() != max_queued_per_peer) return;
    CHECK(queue[0] == recovery && queue[1] == queued_frame('A', 5) && queue[2] == queued_frame('a', 1));
    CHECK(!enqueue(queue, bytes, vote));
    // No room for a larger append. Drop the obsolete append as well.
    CHECK(enqueue(queue, bytes, queued_frame('A', 6)));
    CHECK(bytes == queue_budget - queued_frame('A', 5).size());
    std::deque<std::string> expected{recovery, queued_frame('a', 1)};
    expected.insert(expected.end(), max_queued_per_peer - 3, vote);
    CHECK(queue == expected);
  });
  test("collab authority: pinned enrollment can retry malformed bootstrap and export identical genesis after reopen", [] {
    AuthorityFixture f("enrollment", {"A", "B"});
    auto &a = *f.actors["A"], &b = *f.actors["B"];
    auto path_a = f.dir / "A" / "authority", path_b = f.dir / "B" / "authority";
    CHECK(!AuthoritySession::configured(path_a));
    CHECK(!a.provision_host(f.roster, *f.projects["A"], {net::sha256("missing"), f.initial_admin, {"A"}},
                            f.digest, f.bundle, f.error));
    CHECK(!AuthoritySession::configured(path_a));
    CHECK(f.provision());
    CHECK(AuthoritySession::configured(path_a) && !f.bundle.empty() && !f.digest.empty());
    CHECK(!b.provision_backup(f.roster, f.digest, f.bundle + "bad", f.error));
    CHECK(!AuthoritySession::configured(path_b));
    CHECK(f.backup("B"));
    a.close();
    AuthoritySession wrong(path_a, device("B"));
    CHECK(!wrong.reopen(f.error) && wrong.state() == AuthorityState::closed);
    CHECK(AuthoritySession::configured(path_a));
    CHECK(a.reopen(f.error));
    std::string digest, bundle;
    CHECK(a.export_genesis(digest, bundle, f.error) && digest == f.digest && bundle == f.bundle);
    CHECK(a.roster().pins == f.roster.pins && a.roster().voters == f.roster.voters &&
          a.roster().session == f.roster.session && a.roster().project == f.roster.project && a.roster().root == f.roster.root);
    // Only deepen the authority directory. Every source revision is read from the original short project path.
    Path deep = std::filesystem::absolute(f.dir / "deep-enrollment");
    while (deep.native().size() < 210) deep /= "private-authority-subdirectory";
    AuthoritySession long_host(deep, device("A"));
    std::string long_digest, long_bundle;
    CHECK(!AuthoritySession::configured(deep));
    CHECK(f.setup_result(long_host.provision_host(f.roster, *f.projects["A"],
                         {f.root.id, f.initial_admin, {"A", "B"}}, long_digest, long_bundle, f.error),
                         "provision long authority path", "A"));
    CHECK(long_digest == f.digest && long_bundle == f.bundle);
    CHECK((deep / "archive" / "revisions" / long_digest).native().size() > 260);
    CHECK(AuthoritySession::configured(deep));
    long_host.close();
    AuthoritySession restored_long(deep, device("A"));
    CHECK(f.setup_result(restored_long.reopen(f.error), "reopen long authority path", "A"));
    std::string exported_digest, exported_bundle;
    CHECK(f.setup_result(restored_long.export_genesis(exported_digest, exported_bundle, f.error),
                         "export from long authority path", "A"));
    CHECK(exported_digest == f.digest && exported_bundle == f.bundle);
    AuthoritySession guest(f.dir / "guest", device("viewer"));
    CHECK(!guest.provision_backup(f.roster, f.digest, f.bundle, f.error));
    CHECK(!guest.provision_host(f.roster, *f.projects["A"], {f.root.id, "", {"A"}}, digest, bundle, f.error));
    auto broken = f.dir / "incomplete";
    CHECK(std::filesystem::create_directory(broken));
    AuthoritySession incomplete(broken, device("A"));
    CHECK(AuthoritySession::configured(broken) && !incomplete.reopen(f.error));
    CHECK(incomplete.state() == AuthorityState::closed);
    AuthorityEvent initial = b.poll();
    CHECK(initial.kind == AuthorityEventKind::replica);
    CHECK(!b.applied(initial));
    CHECK(f.apply("B", initial));
    std::string ticket;
    CHECK(b.state() == AuthorityState::follower && !b.begin_admission(ticket, f.error));
    CHECK(!b.stage_administration("new", {"A","B"}, f.error));
    CHECK(!b.stage_revision(f.edit(f.root.id, "no quorum"), f.error));
  });

  if (!PeerTransport::available()) return;
  test("collab authority: two signed devices transfer applied authority and consume fresh admission tickets once", [] {
    AuthorityFixture f("transfer", {"A", "B"});
    auto &a = *f.actors["A"], &b = *f.actors["B"];
    CHECK(f.provision() && f.backup("B"));
    auto initial_b = b.poll();
    CHECK(initial_b.kind == AuthorityEventKind::replica && f.apply("B", initial_b));
    CHECK(f.connect("A", "B"));
    AuthorityEvent start;
    bool elected = f.event("A", AuthorityEventKind::activate, start);
    CHECK(elected);
    if (!elected) return;
    std::string ticket;
    CHECK(a.state() == AuthorityState::applying && !a.begin_admission(ticket, f.error) && !a.applied(start));
    auto forged = start;
    forged.manifest.administration += "different";
    CHECK(!a.restore(forged, *f.projects["A"], f.error));
    forged = start;
    ++forged.term;
    CHECK(!a.restore(forged, *f.projects["A"], f.error));
    forged = start;
    forged.kind = AuthorityEventKind::replica;
    CHECK(!a.restore(forged, *f.projects["A"], f.error));
    CHECK(f.apply("A", start));
    CHECK(!a.applied(start) && a.state() == AuthorityState::host);
    CHECK(a.begin_admission(ticket, f.error));
    CHECK(a.finish_admission(ticket) == AuthorityAdmission::pending);
    AuthorityAdmission result = AuthorityAdmission::pending;
    CHECK(f.until([&] { result = a.finish_admission(ticket); return result != AuthorityAdmission::pending; }));
    CHECK(result == AuthorityAdmission::approved && a.finish_admission(ticket) == AuthorityAdmission::refused);

    auto next = f.edit(f.root.id, "new scene");
    auto invalid = next;
    invalid.records["scene"] = "wrong content";
    CHECK(!a.stage_revision(invalid, f.error));
    CHECK(!a.stage_revision(f.edit(net::sha256("wrong parent"), "scene"), f.error));
    CHECK(a.stage_revision(next, f.error));
    CHECK(f.projects["A"]->head() == f.root.id && f.projects["B"]->head() == f.root.id);
    CHECK(!a.stage_administration("blocked by staged revision", {"B"}, f.error));
    CHECK(!a.begin_admission(ticket, f.error));
    AuthorityEvent commit, replica;
    CHECK(f.event("A", AuthorityEventKind::activate, commit));
    CHECK(commit.manifest.head == next.id && commit.manifest.administration == f.initial_admin);
    CHECK(f.projects["A"]->head() == f.root.id && f.apply("A", commit));
    CHECK(f.event("B", AuthorityEventKind::replica, replica));
    CHECK(replica.snapshot == commit.snapshot && f.apply("B", replica));
    CHECK(b.state() == AuthorityState::follower && !b.stage_revision(f.edit(next.id, "refused"), f.error));
    const std::string grant("new\0grant", 9);
    CHECK(a.stage_administration(grant, {"A","B"}, f.error));
    CHECK(f.event("A", AuthorityEventKind::activate, commit));
    CHECK(commit.manifest.head == next.id && commit.manifest.administration == grant);
    CHECK(f.apply("A", commit));
    CHECK(f.event("B", AuthorityEventKind::replica, replica) && f.apply("B", replica));
    CHECK(f.projects["B"]->head() == next.id && f.applied_admin["B"] == grant);
    CHECK(a.begin_admission(ticket, f.error));
    CHECK(a.finish_admission(ticket) == AuthorityAdmission::pending);
    CHECK(f.until([&] { return a.transfer("B"); }));
    CHECK(a.finish_admission(ticket) == AuthorityAdmission::refused);
    CHECK(!a.applied(commit));
    CHECK(!a.stage_administration("stale", {"A"}, f.error) && !a.begin_admission(ticket, f.error));
    CHECK(f.event("B", AuthorityEventKind::activate, start));
    CHECK(start.manifest.head == next.id && start.manifest.administration == grant && f.apply("B", start));
    CHECK(b.state() == AuthorityState::host);
    b.disconnect("A");
    CHECK(b.state() != AuthorityState::host && b.ready_peers().empty());
    CHECK(!b.stage_revision(f.edit(next.id, "minority edit"), f.error));
    CHECK(!b.begin_admission(ticket, f.error));
  });

  test("collab authority: a stale durable writer immediately loses its live voter link and reopens as a follower", [] {
    AuthorityFixture f("writer-fence", {"A", "B"});
    auto &a = *f.actors["A"], &b = *f.actors["B"];
    CHECK(f.provision() && f.backup("B"));
    auto replica = b.poll();
    CHECK(replica.kind == AuthorityEventKind::replica && f.apply("B", replica));
    CHECK(f.connect("A", "B"));
    AuthorityEvent authority;
    bool elected = f.event("A", AuthorityEventKind::activate, authority);
    CHECK(elected);
    if (!elected) return;
    CHECK(f.apply("A", authority));
    CHECK(a.state() == AuthorityState::host && a.ready_peers().count("B") && b.ready_peers().count("A"));
    // A second actor instance reopens the same valid enrollment and claims the durable writer generation.
    AuthoritySession successor(f.dir / "A" / "authority", device("A"));
    CHECK(f.setup_result(successor.reopen(f.error), "open competing authority writer", "A"));
    CHECK(successor.state() == AuthorityState::follower);
    const auto stale = f.edit(f.root.id, "stale writer edit");
    CHECK(!a.stage_revision(stale, f.error));
    // The caller can observe the fence immediately, before any worker tick or disconnect.
    CHECK(a.state() == AuthorityState::closed && a.ready_peers().empty());
    CHECK(a.poll().kind == AuthorityEventKind::lost);
    CHECK(a.poll().kind == AuthorityEventKind::none);
    CHECK(!a.restore(authority, *f.projects["A"], f.error) && !a.applied(authority));
    CHECK(f.until([&] { return b.ready_peers().empty(); }));
    a.tick(f.now + 1000);
    CHECK(a.state() == AuthorityState::closed && a.ready_peers().empty());
    CHECK(a.poll().kind == AuthorityEventKind::none);
    CHECK(f.projects["A"]->head() == f.root.id && f.projects["B"]->head() == f.root.id);
    std::string ticket;
    CHECK(!a.begin_admission(ticket, f.error));
    CHECK(f.setup_result(a.reopen(f.error), "directly reopen fenced authority", "A"));
    CHECK(a.state() == AuthorityState::follower && a.ready_peers().empty());
    auto restored = a.poll();
    CHECK(restored.kind == AuthorityEventKind::replica && restored.manifest.head == f.root.id);
    CHECK(!a.stage_revision(stale, f.error));
  });

  test("collab authority: three devices recover without publishing the disconnected host's pending edit", [] {
    AuthorityFixture f("failover", {"A","B","C"});
    auto &a = *f.actors["A"], &b = *f.actors["B"];
    CHECK(f.provision() && f.backup("B") && f.backup("C"));
    CHECK(f.connect("A","B") && f.connect("A","C") && f.connect("B","C"));
    AuthorityEvent authority;
    bool elected = f.event("A", AuthorityEventKind::activate, authority);
    CHECK(elected);
    if (!elected) return;
    CHECK(f.apply("A", authority));
    auto lost = f.edit(f.root.id, "pending only");
    CHECK(a.stage_revision(lost, f.error));
    a.disconnect("B");
    a.disconnect("C");
    CHECK(a.state() != AuthorityState::host && f.projects["A"]->head() == f.root.id);
    CHECK(a.poll().kind == AuthorityEventKind::lost);
    CHECK(!a.applied(authority) && !a.stage_revision(lost, f.error));
    std::string ticket;
    CHECK(!a.begin_admission(ticket, f.error));
    CHECK(f.event("B", AuthorityEventKind::activate, authority));
    CHECK(authority.manifest.head == f.root.id && authority.manifest.administration == f.initial_admin);
    CHECK(f.apply("B", authority));
    auto next = f.edit(f.root.id, "new majority");
    CHECK(b.stage_revision(next, f.error));
    CHECK(f.event("B", AuthorityEventKind::activate, authority) && authority.manifest.head == next.id);
    CHECK(f.apply("B", authority));
    AuthorityEvent replica;
    // C may still have its initial replica event queued while it catches up.
    CHECK(f.until([&] {
      auto e = f.actors["C"]->poll();
      if (e.kind != AuthorityEventKind::replica) return false;
      if (e.manifest.head == next.id) { replica = e; return true; }
      return false;
    }));
    CHECK(f.apply("C", replica));
    CHECK(f.projects["B"]->head() == next.id && f.projects["C"]->head() == next.id && f.projects["A"]->head() == f.root.id);
  });
}

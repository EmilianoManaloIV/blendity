// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_store.h"

namespace {
using namespace bl::collab;
using Path = std::filesystem::path;

Path scratch(const char *name) {
  return Path(test_dir()) / ("0733-" + std::string(name) + "-" + std::to_string(test_run_stamp()));
}

bool advance(Store &replica, const Revision &revision, std::string &error) {
  MergeResult preview;
  Revision result;
  return replica.import_revision(revision, error) && replica.merge(revision.id, preview, error) &&
         preview.conflicts.empty() && replica.resolve(preview, {}, result, error) && result.id == revision.id;
}
} // namespace

void tests_collab_store() {
  test("collab store: a deeply nested replica publishes and reopens exact bytes", [] {
    Path root = scratch("nested");
    for (const char segment : {'a', 'b', 'c', 'd', 'e'}) root /= std::string(60, segment);
    CHECK(root.native().size() > 260);
    const RecordMap records{{"scene/notes", std::string("review\0note", 11)}};
    Store first(root);
    std::string error;
    Revision written, reopened;
    CHECK(first.open(error) && first.commit(records, written, error));
    Store second(root);
    CHECK(second.open(error) && second.head() == written.id);
    CHECK(second.read_revision(written.id, reopened, error) && reopened.records == records);
  });
  test("collab store: exchange exact binary snapshots and fast-forward across two offline restarts", [] {
    auto dir = scratch("exchange");
    Store a(dir / "a"), b(dir / "b");
    std::string error;
    CHECK(a.open(error) && b.open(error));
    Revision root, next, got;
    CHECK(a.commit({}, root, error));
    // SHA-256 of the BCR1 magic, zero parents and zero records, independently computed with hashlib.
    CHECK(root.id == "d568a984d25386daa02b479ea260e936f35af68ac1358579a7dab41092acf816");
    const std::string binary("xyz\0", 4);
    RecordMap snapshot{{"../escape", binary}, {"other", binary}, {"empty", ""}};
    CHECK(a.commit(snapshot, next, error));
    CHECK(next.id == revision_id({root.id}, snapshot));
    CHECK(!std::filesystem::exists(dir / "escape"));
    CHECK(!b.import_revision(next, error));
    CHECK(b.head().empty());
    CHECK(b.import_revision(root, error));
    CHECK(b.import_revision(next, error));
    CHECK(b.import_revision(next, error));
    CHECK(b.head().empty());
    CHECK(advance(b, next, error));
    CHECK(!std::filesystem::exists(dir / "escape"));
    Store reopened(dir / "b");
    CHECK(reopened.open(error) && reopened.head() == next.id);
    CHECK(reopened.read_revision(next.id, got, error) && got.records == snapshot);
    CHECK(got.parents == std::vector<std::string>{root.id});
    MergeResult plan;
    CHECK(reopened.merge(root.id, plan, error));
    CHECK(reopened.resolve(plan, {}, got, error) && got.id == next.id);
    CHECK(advance(reopened, next, error));
    // The duplicate binary values should share exactly one object; empty bytes use another.
    size_t count = 0;
    for (auto &entry : std::filesystem::directory_iterator(dir / "b" / "blobs"))
      if (entry.is_regular_file()) ++count;
    CHECK(count == 2);
    CHECK(std::filesystem::exists(dir / "b" / "blobs" /
          "15dab3cc1c78958bc8c6d959cf708c2062e8327d3db873c2629b243c7e1a1759"));
  });

  test("collab store: independently edited keys and Markdown lines retain CRLF and final line", [] {
    auto dir = scratch("clean");
    Store a(dir / "a"), b(dir / "b");
    std::string error;
    CHECK(a.open(error) && b.open(error));
    Revision root, left, right, result;
    const std::string note = "notes/meeting.Md", doc = "docs/help.md";
    RecordMap initial{{note,"one\r\ntwo\r\nthree\r\nfour"}, {doc,"a\nb\nc\n"}, {"remove","old"}};
    CHECK(a.commit(initial, root, error));
    CHECK(advance(b, root, error));
    auto local = initial, remote = initial;
    local[note] = "zero\r\none\r\ntwo\r\nthree\r\nfour";
    remote[note] = "one\r\ntwo\r\nthree\r\nFOUR";
    local[doc] = "b\nc\n";
    remote[doc] = "a\nb\n";
    local.erase("remove");
    local["only-left"] = "a";
    remote["only-right"] = "b";
    CHECK(a.commit(local, left, error) && b.commit(remote, right, error));
    CHECK(a.import_revision(right, error));
    MergeResult plan;
    CHECK(a.merge(right.id, plan, error) && plan.base == root.id && plan.conflicts.empty());
    CHECK(a.head() == left.id);
    CHECK(a.resolve(plan, {}, result, error));
    RecordMap expected{{note,"zero\r\none\r\ntwo\r\nthree\r\nFOUR"}, {doc,"b\n"}, {"only-left","a"}, {"only-right","b"}};
    CHECK(result.records == expected);
    CHECK((result.parents == std::vector<std::string>{left.id,right.id}));
    CHECK(b.import_revision(left, error) && advance(b, result, error));
    CHECK(b.head() == a.head());
  });

  test("collab store: resolve overlapping notes, opaque assets, and delete-versus-edit with originals", [] {
    auto dir = scratch("conflict");
    Store a(dir / "a"), b(dir / "b");
    std::string error;
    Revision root, left, right, got;
    CHECK(a.open(error) && b.open(error));
    RecordMap base{{"notes/n.md","one\ntwo\n"}, {"asset/x.md","a\nb\n"}, {"deleted","old"}};
    auto l = base, r = base;
    l["notes/n.md"] = "ONE\ntwo\n";
    r["notes/n.md"] = "different\ntwo\n";
    l["asset/x.md"] = "A\nb\n";
    r["asset/x.md"] = "a\nB\n";
    l.erase("deleted");
    r["deleted"] = "";
    l["added"] = "left";
    r["added"] = "right";
    CHECK(a.commit(base, root, error) && advance(b, root, error));
    CHECK(a.commit(l, left, error) && b.commit(r, right, error));
    CHECK(a.import_revision(right, error));
    Store reopen(dir / "a");
    MergeResult p;
    CHECK(reopen.open(error) && reopen.merge(right.id, p, error));
    CHECK(p.conflicts.size() == 4);
    for (auto &entry : p.conflicts) {
      const auto &k = entry.first;
      CHECK(entry.second.base == (base.count(k) ? Value(base[k]) : Value{}));
      CHECK(entry.second.local == (l.count(k) ? Value(l[k]) : Value{}));
      CHECK(entry.second.remote == (r.count(k) ? Value(r[k]) : Value{}));
    }
    CHECK(!reopen.resolve(p, {}, got, error));
    std::map<std::string, Value> picks{{"added","manual"},{"asset/x.md",r["asset/x.md"]},
                                      {"deleted",std::nullopt},{"notes/n.md",l["notes/n.md"]}};
    auto invalid = picks;
    invalid.erase("added");
    invalid["unknown"] = "junk";
    CHECK(!reopen.resolve(p, invalid, got, error));
    CHECK(reopen.head() == left.id);
    CHECK(reopen.resolve(p, picks, got, error));
    RecordMap expected{{"added","manual"}, {"asset/x.md","a\nB\n"}, {"notes/n.md","ONE\ntwo\n"}};
    CHECK(got.records == expected);
    CHECK((got.parents == std::vector<std::string>{left.id,right.id}));
    CHECK(reopen.read_revision(root.id, got, error) && got.records == base);
    CHECK(reopen.read_revision(left.id, got, error) && got.records == l);
    CHECK(reopen.read_revision(right.id, got, error) && got.records == r);
    CHECK(!reopen.resolve(p, picks, got, error));
  });

  test("collab store: a criss-cross history preserves both originals when the common base is ambiguous", [] {
    auto dir = scratch("criss-cross");
    Store a(dir / "a"), b(dir / "b");
    std::string error;
    Revision root, left, right, ab, ba, got;
    CHECK(a.open(error) && b.open(error));
    CHECK(a.commit({}, root, error) && advance(b, root, error));
    CHECK(a.commit({{"l","1"}}, left, error) && b.commit({{"r","2"}}, right, error));
    CHECK(a.import_revision(right, error) && b.import_revision(left, error));
    MergeResult p;
    CHECK(a.merge(right.id, p, error) && a.resolve(p, {}, ab, error));
    CHECK(b.merge(left.id, p, error) && b.resolve(p, {}, ba, error));
    CHECK(ab.records == ba.records && ab.id != ba.id);
    CHECK(a.import_revision(ba, error));
    CHECK(a.merge(ba.id, p, error));
    const std::set<std::string> bases{left.id, right.id};
    CHECK(std::set<std::string>(p.bases.begin(), p.bases.end()) == bases);
    CHECK(p.conflicts.empty() && p.records == ab.records);
    // Publish the clean merge on a third replica so a and b can still edit their independent tips.
    Store c(dir / "c");
    CHECK(c.open(error) && c.import_revision(root, error) && c.import_revision(left, error) &&
          c.import_revision(right, error) && advance(c, ab, error) && c.import_revision(ba, error));
    CHECK(c.merge(ba.id, p, error) && c.resolve(p, {}, got, error));
    CHECK(got.records == ab.records && (got.parents == std::vector<std::string>{ab.id, ba.id}));
    // For key l the left base contains "1" and the right base has a deletion. Each tip
    // matches a different base. Picking either base alone would silently discard one decision.
    Revision edited;
    CHECK(b.commit({{"r","2"}}, edited, error) && a.import_revision(edited, error));
    CHECK(a.merge(edited.id, p, error));
    CHECK(std::set<std::string>(p.bases.begin(), p.bases.end()) == bases);
    CHECK(p.conflicts.size() == 1 && p.conflicts.count("l"));
    if (p.conflicts.count("l")) {
      CHECK(p.conflicts.at("l").local == Value("1") && !p.conflicts.at("l").remote);
    }
    CHECK(!a.resolve(p, {}, got, error) && a.head() == ab.id);
    CHECK(a.resolve(p, {{"l",std::nullopt}}, got, error));
    CHECK(got.records == edited.records && (got.parents == std::vector<std::string>{ab.id, edited.id}));
    CHECK(a.read_revision(left.id, got, error) && got.records == left.records);
    CHECK(a.read_revision(right.id, got, error) && got.records == right.records);
    CHECK(a.read_revision(ab.id, got, error) && got.records == ab.records);
    CHECK(a.read_revision(edited.id, got, error) && got.records == edited.records);
  });

  test("collab store: scene reconciliation publishes exact chosen records against two verified tips", [] {
    auto dir = scratch("reconcile");
    Store local(dir / "a"), remote(dir / "b"), stale(dir / "a");
    std::string error;
    Revision root, left, right, got;
    CHECK(local.open(error) && remote.open(error));
    CHECK(local.commit({}, root, error) && advance(remote, root, error) && stale.open(error));
    CHECK(local.commit({{"scene/a",std::string("xyz\0",4)}}, left, error));
    CHECK(remote.commit({{"scene/b","abc"}}, right, error));
    const RecordMap chosen{{"scene/custom",std::string("a\0b",3)}, {"empty",""}};
    CHECK(!local.reconcile(left.id, right.id, chosen, got, error)); // remote tip is missing locally
    CHECK(local.import_revision(right, error));
    CHECK(!local.reconcile(left.id, "../HEAD", chosen, got, error));
    CHECK(!local.reconcile(left.id, left.id, chosen, got, error));
    CHECK(!local.reconcile(root.id, right.id, chosen, got, error));
    CHECK(!stale.reconcile(root.id, right.id, chosen, got, error));
    CHECK(!local.reconcile(left.id, right.id, {{std::string(4097,'x'),"v"}}, got, error));
    CHECK(local.head() == left.id);

    auto blobs = dir / "a" / "blobs";
    auto remote_blob = blobs / "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    auto local_blob = blobs / "15dab3cc1c78958bc8c6d959cf708c2062e8327d3db873c2629b243c7e1a1759";
    std::ofstream(remote_blob, std::ios::binary) << "bad";
    CHECK(!local.reconcile(left.id, right.id, chosen, got, error));
    std::ofstream(remote_blob, std::ios::binary) << "abc";
    std::ofstream(local_blob, std::ios::binary) << "junk";
    CHECK(!local.reconcile(left.id, right.id, chosen, got, error));
    std::ofstream(local_blob, std::ios::binary).write("xyz\0",4);
    Store reopened(dir / "a");
    CHECK(reopened.open(error) && reopened.head() == left.id);
    CHECK(reopened.reconcile(left.id, right.id, chosen, got, error));
    const std::vector<std::string> parents{left.id,right.id};
    CHECK(got.parents == parents && got.records == chosen && got.id == revision_id(parents, chosen));
    const std::string published = got.id;
    CHECK(local.open(error) && local.head() == published);
    CHECK(local.read_revision(published, got, error) && got.records == chosen && got.parents == parents);
    CHECK(local.read_revision(left.id, got, error) && got.records == left.records);
    CHECK(local.read_revision(right.id, got, error) && got.records == right.records);
  });

  test("collab store: interrupted publication and a stale writer preserve the last complete head", [] {
    auto dir = scratch("publish");
    Store a(dir), stale(dir);
    std::string error;
    Revision root, next, got;
    CHECK(a.open(error) && a.commit({{"k","first"}}, root, error) && stale.open(error));
    CHECK(a.commit({{"k","second"}}, next, error));
    CHECK(!stale.commit({{"k","stale"}}, got, error));
    CHECK(stale.open(error) && stale.head() == next.id);
    // Make the temporary HEAD destination unwritable after immutable objects can be published.
    CHECK(std::filesystem::create_directory(dir / "pending"));
    CHECK(!a.commit({{"k","third"}}, got, error));
    CHECK(a.head() == next.id);
    Store reopened(dir);
    CHECK(reopened.open(error) && reopened.head() == next.id);
    CHECK(reopened.read_revision(next.id, got, error) && got.records == next.records);
    CHECK(std::filesystem::remove(dir / "pending"));
    std::ofstream(dir / "pending", std::ios::binary) << "partial";
    CHECK(reopened.commit({{"k","third"}}, got, error));
    CHECK((got.parents == std::vector<std::string>{next.id}));
  });

  test("collab store: reject invalid identifiers, forged imports, oversized keys and corrupted objects", [] {
    auto dir = scratch("integrity");
    Store a(dir);
    std::string error;
    Revision root, got;
    CHECK(a.open(error) && a.commit({{"key",std::string("xyz\0",4)}}, root, error));
    CHECK(!a.read_revision("../HEAD", got, error));
    CHECK(!a.read_revision(std::string(64,'G'), got, error));
    auto forged = root;
    forged.records["key"] = "new";
    CHECK(!a.import_revision(forged, error));
    RecordMap huge_key{{std::string(4097,'k'), "v"}};
    CHECK(revision_id({}, huge_key).empty());
    CHECK(!a.commit(huge_key, got, error));
    CHECK(a.head() == root.id);
    auto blob = dir / "blobs" / "15dab3cc1c78958bc8c6d959cf708c2062e8327d3db873c2629b243c7e1a1759";
    std::ofstream(blob, std::ios::binary) << "1234";
    CHECK(!a.read_revision(root.id, got, error));
    CHECK(!a.import_revision(root, error));
    Store damaged(dir);
    CHECK(!damaged.open(error));
    std::ofstream(blob, std::ios::binary).write("xyz\0",4);
    CHECK(damaged.open(error));
    std::ofstream(dir / "revisions" / root.id, std::ios::binary) << "bad";
    CHECK(!damaged.read_revision(root.id, got, error));
    CHECK(!damaged.open(error));
  });
}

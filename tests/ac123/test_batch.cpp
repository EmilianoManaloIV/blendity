// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ac123/batch.h"

namespace {
namespace batch = bl::ac123;

struct BatchFixture {
  batch::BatchPreview preview;
  std::map<uint64_t, batch::RequestToken> live;

  bool add(uint64_t owner, uint64_t cost, bool valid = true) {
    auto in = std::make_shared<batch::FitInput>();
    in->token = {1, owner, 1, 1, 1, 1, 1, 0};
    in->positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    in->face_offsets = {0, 3, 6, 9, 12};
    in->corner_verts = {0, 2, 1, 0, 1, 3, 0, 3, 2, 1, 2, 3};
    in->face_ids = {1, 2, 3, 4};
    in->work_limit = in->byte_limit = 1000000;
    in->token.source = batch::geometry_source(*in);
    live[owner] = in->token;

    batch::FitResult result;
    result.token = in->token;
    result.status = valid ? batch::Status::Ready : batch::Status::BudgetExceeded;
    result.cost = cost;
    result.observation = batch::Observation::Pass;
    if (valid) {
      batch::Part box;
      box.id = 1;
      box.size = {1, 1, 1};
      box.center = {0.5f, 0.5f, 0.5f};
      result.compound.parts.push_back(box);
      result.compound.high_water = 1;
      result.compound.owner = owner;
      result.compound.source = in->token.source;
    }
    else {
      result.diagnostics.emplace_back().code = "over-budget";
    }
    return preview.add(in, result);
  }
};
}  // namespace

void run_ac123_batch_tests() {
  test("0957: mixed previews isolate failures and show only ready and selected costs", [] {
    BatchFixture f;
    auto &p = f.preview;
    CHECK(!p.auto_refit);
    for (uint64_t i = 1; i <= 100; ++i) CHECK(f.add(i, i, i != 100));
    CHECK(!f.add(1, 900));
    CHECK(p.rows().size() == 100);
    const auto failed = p.rows(true);
    CHECK(failed.size() == 1);
    if (failed.size() != 1) return;
    const auto &r = failed.front()->result;
    CHECK(r.token.owner == 100 && r.diagnostics.size() == 1 && r.diagnostics.front().code == "over-budget");
    CHECK(!p.choose(100, true) && !p.choose(101, true));
    CHECK(p.choose(2, true) && p.choose(7, true) && p.choose(5, true) && p.choose(5, false));
    CHECK(p.summary() == "99 ready (cost 4950), 1 failed, 2 selected (cost 9)");
  });
  test("0957: oversized cost does not wrap to a cheap preview", [] {
    BatchFixture f;
    CHECK(f.add(1, UINT64_MAX) && f.add(2, 1));
    CHECK(f.preview.choose(2, true));
    CHECK(f.preview.summary() == "2 ready (cost overflow), 0 failed, 1 selected (cost 1)");
  });
  test("0957: empty, stale and cancelled selections never publish even the first fit", [] {
    for (bool cancel : {false, true}) {
      BatchFixture f;
      auto &p = f.preview;
      CHECK(f.add(1, 2) && f.add(2, 3));
      int writes = 0;
      auto publish = [&](const batch::BatchPreview::Rows &) { ++writes; return true; };
      const auto signal = p.cancellation();
      auto current = [&](uint64_t owner) {
        if (cancel && owner == 2) p.cancel();
        return f.live.at(owner);
      };
      CHECK(p.apply(current, publish) == batch::Status::Invalid);
      CHECK(p.choose(1, true) && p.choose(2, true));
      if (!cancel) ++f.live.at(2).incarnation;
      CHECK(p.apply(current, publish) == (cancel ? batch::Status::Cancelled : batch::Status::Stale));
      CHECK(signal.cancelled() == cancel);
      CHECK(!p.choose(2, true));
      if (cancel) {
        CHECK(!f.add(3, 3) && p.rows().empty());
        CHECK(p.apply(current, publish) == batch::Status::Cancelled);
      }
      else {
        CHECK(p.rows(true).size() == 1);
        CHECK(p.apply(current, publish) == batch::Status::Invalid);
      }
      CHECK(writes == 0);
    }
  });
  test("0957: one editor Undo removes both chosen colliders and preserves the skipped object", [] {
    Editor ed;
    ed.init_headless(900, 600);
    const auto a = ed.scene().create("First")->id;
    const auto b = ed.scene().create("Skipped")->id;
    const auto c = ed.scene().create("Last")->id;
    ed.commit_change("Batch fixtures");
    ed.step_frame_headless();
    BatchFixture f;
    auto &p = f.preview;
    CHECK(f.add(a, 1) && f.add(b, 2) && f.add(c, 3));
    CHECK(p.choose(a, true) && p.choose(c, true));
    ++f.live.at(b).request;
    auto current = [&](uint64_t owner) { return f.live.at(owner); };
    CHECK(p.apply(current, [](const batch::BatchPreview::Rows &) { return false; }) == batch::Status::Invalid);
    int calls = 0;
    auto publish = [&](const batch::BatchPreview::Rows &rows) {
      ++calls;
      if (rows.size() != 2) return false;
      // Exercise real editor history with component presence. 0959 owns payload installation.
      for (const auto *row : rows) {
        auto *object = ed.scene().find(row->result.compound.owner);
        if (!object) return false;
        object->add<CompoundColliderComponent>();
      }
      ed.commit_change("Batch colliders");
      return true;
    };
    auto verify = [&](bool installed) {
      for (auto id : {a, b, c}) {
        auto *object = ed.scene().find(id);
        CHECK(object && (object->get<CompoundColliderComponent>() != nullptr) == (installed && id != b));
      }
    };
    verify(false);
    CHECK(p.apply(current, publish) == batch::Status::Ready);
    CHECK(p.apply(current, publish) == batch::Status::Stale && calls == 1);
    ed.step_frame_headless();
    verify(true);
    ed.command("undo");
    verify(false);
    ed.command("redo");
    verify(true);
  });
}

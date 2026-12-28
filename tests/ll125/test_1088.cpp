// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/ll125/ll125_review_ui.h"

namespace {
using namespace bl::ll125;

constexpr char rest[] = "[0,0,0,0,0,0,1,1,1,1]";
constexpr char moved[] = "[1,0,0,0,0,0,1,1,1,1]";

struct ReviewFixture {
  ReviewProject panel{"house"};
  EditContext context{true, "house", "unity1", 7, 0, {}};
  EditProposal proposal{1, "house", "unity1", 9,
                        {{"v1/house/room/i1/wall", "transform", 7, moved},
                         {"v1/house/room/i1/floor", "material", 7, "red"},
                         {"v1/house/room/i1/lamp", "transform", 7, moved}}};
  std::vector<std::size_t> batches;
  bool editable = true;

  EditField &field(std::size_t i) {
    const auto &row = proposal.changes.at(i);
    return context.fields[{row.target, row.field}];
  }

  // Model a peer supporting both property types. Real editor transforms are tested by 1082.
  void connect() {
    panel.connect("unity1", [this] {
      IncomingAdapter adapter;
      adapter.can_edit = editable;
      adapter.validate = [](const EditChange &row) {
        return row.field == "transform" || row.field == "material";
      };
      adapter.commit = [this](const EditAck &, const std::vector<EditWrite> &writes) {
        if (!writes.empty()) batches.push_back(writes.size());
        return true;
      };
      return ReviewBinding{&context, adapter};
    });
  }

  ReviewFixture() {
    field(0) = field(2) = {7, rest, EditAuthority::Trusted};
    field(1) = {7, "blue", EditAuthority::Trusted};
    connect();
  }
};
}  // namespace

void run_ll125_1088_tests() {
  using namespace bl::ll125;
  test("Incoming changes (1088): select two transforms, keep the material and undo once", [] {
    ReviewFixture f;
    ui::Context u;
    u.record_buttons = true;
    Image image;
    image.resize(600, 800);
    double now = 0;
    auto frame = [&](ui::Input input, bool playing = false) {
      u.in = input;
      u.begin_frame(&image, now += 0.02);
      ui::Layout layout{{0, 0, 600, 800}};
      f.panel.draw(u, layout, playing);
      u.end_frame();
    };
    auto click = [&](const std::string &label, int index = 0) {
      frame({});
      ui::Input input{};
      bool found = false;
      for (const auto &control : u.controls) {
        if (control.label != label || index-- != 0) continue;
        input.mx = control.r.x + control.r.w / 2;
        input.my = control.r.y + control.r.h / 2;
        found = true;
        break;
      }
      CHECK(found);
      if (!found) return;
      input.pressed[0] = input.down[0] = true;
      frame(input);
      input.pressed[0] = input.down[0] = false;
      input.released[0] = true;
      frame(input);
    };
    auto shown = [&](const std::string &text) {
      for (const auto &item : u.tooltip_texts)
        if (item.second.find(text) != std::string::npos) return true;
      return false;
    };
    click("Review every change");
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Review);
    CHECK(f.field(0).authority == EditAuthority::Trusted);
    frame({}, true);
    CHECK(!u.button_rects.count("Select change"));
    CHECK(u.button_rects.count("Stop reverse sync"));
    frame({});
    CHECK(shown("Local  blue") && shown("Incoming  red"));
    CHECK(shown(f.proposal.changes[2].target));
    click("Select change", 2);
    click("Select change", 0);
    CHECK(f.batches.empty());
    click("Accept selected (2)");
    CHECK(f.batches.size() == 1 && f.batches.front() == 2);
    CHECK(f.field(0).value == moved && f.field(2).value == moved);
    CHECK(f.field(1).value == "blue" && f.field(1).revision == 7);
    CHECK(f.context.revision == 8 && f.context.last_sequence == 9);
    frame({});
    CHECK(shown("applied") && shown("2 writes"));
    click("Undo incoming batch");
    CHECK(f.field(0).value == rest && f.field(2).value == rest);
    CHECK(f.context.revision == 9 && f.context.last_sequence == 9);
    CHECK(f.batches.size() == 2 && f.batches.back() == 2);
    click("Redo incoming batch");
    CHECK(f.field(0).value == moved && f.field(2).value == moved);
    CHECK(f.field(1).value == "blue");
    click("Stop reverse sync");
    CHECK(f.panel.policy() == ReviewPolicy::Stopped);
  });

  test("Incoming changes (1088): a changed local value blocks the whole selection and can be kept", [] {
    ReviewFixture f;
    f.panel.set_policy(ReviewPolicy::Review);
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Review);
    CHECK(!f.panel.select("unity1", 3, true));
    CHECK(f.panel.accept("unity1").status != EditStatus::Applied);
    CHECK(f.panel.select("unity1", 0, true));
    CHECK(f.panel.select("unity1", 1, true));
    f.field(1).value = "green";  // Local edit before the next revision is published.
    CHECK(f.panel.accept("unity1").status == EditStatus::Conflict);
    CHECK(!f.panel.history().empty() && f.panel.history().front().find("conflict") != std::string::npos);
    CHECK(f.panel.reject("unity1").status == EditStatus::Rejected);
    CHECK(f.field(1).value == "green" && f.field(0).value == rest);
    CHECK(f.batches.empty() && f.context.last_sequence == 9);
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Replay);
  });

  test("Incoming changes (1088): only trusted transforms can bypass review", [] {
    ReviewFixture f;
    f.panel.set_policy(ReviewPolicy::TrustedTransforms);
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Review);
    CHECK(f.batches.empty());
    CHECK(f.panel.reject("unity1").status == EditStatus::Rejected);
    f.proposal.changes.resize(1);
    ++f.proposal.sequence;
    f.field(0).local_override = true;
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Forbidden);
    f.field(0).local_override = false;
    f.proposal.changes.front().base = 6;
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Conflict);
    f.proposal.changes.front().base = 7;
    for (const char *name : {"delete", "mesh"}) {
      auto unsafe = f.proposal;
      unsafe.changes.front().field = name;
      f.context.fields[{unsafe.changes.front().target, name}] = {7, "local", EditAuthority::Trusted};
      CHECK(f.panel.stage(unsafe).status == EditStatus::Forbidden);
    }
    CHECK(f.batches.empty());
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Applied);
    CHECK(f.field(0).value == moved && f.batches.size() == 1);
  });

  test("Incoming changes (1088): stop, project switch and reconnect protect pending work", [] {
    ReviewFixture f;
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Disabled);
    f.panel.set_policy(ReviewPolicy::Review);
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Review);
    CHECK(f.panel.select("unity1", 0, true));
    f.panel.set_policy(ReviewPolicy::Stopped);
    CHECK(f.panel.accept("unity1").status == EditStatus::Disabled);
    f.panel.set_policy(ReviewPolicy::Review);
    CHECK(f.panel.accept("unity1").status != EditStatus::Applied);
    f.connect();
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Review);
    CHECK(f.panel.select("unity1", 0, true));
    f.context.project = "other";
    CHECK(f.panel.accept("unity1").status == EditStatus::Disabled);
    f.context.project = "house";
    CHECK(f.panel.accept("unity1").status != EditStatus::Applied);
    CHECK(f.panel.select("unity1", 0, true));
    f.connect();
    CHECK(f.panel.accept("unity1").status != EditStatus::Applied);
    f.editable = false;
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Disabled);
    CHECK(f.batches.empty());
  });

  test("Incoming changes (1088): stale intake names the property and a later conflict can be rejected", [] {
    ReviewFixture f;
    f.panel.set_policy(ReviewPolicy::Review);
    f.proposal.changes[1].base = 6;
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Conflict);
    CHECK(!f.panel.history().empty());
    if (!f.panel.history().empty()) {
      const auto &line = f.panel.history().front();
      CHECK(line.find("material") != std::string::npos);
      CHECK(line.find(f.proposal.changes[1].target) != std::string::npos);
      CHECK(line.find("base 6") != std::string::npos && line.find("local 7") != std::string::npos);
    }
    CHECK(!f.panel.select("unity1", 1, true));
    f.proposal.changes[1].base = 7;
    ++f.proposal.sequence;
    CHECK(f.panel.stage(f.proposal).status == EditStatus::Review);
    CHECK(f.panel.select("unity1", 1, true));
    f.field(1).revision = ++f.context.revision;  // Same value, newer local revision.
    CHECK(f.panel.accept("unity1").status == EditStatus::Conflict);
    CHECK(f.panel.reject("unity1").status == EditStatus::Rejected);
    CHECK(f.context.last_sequence == f.proposal.sequence);
    CHECK(f.batches.empty() && f.field(1).value == "blue" && f.field(1).revision == 8);
  });

  test("Incoming changes (1088): full peer list permits reconnect and reuses a released slot", [] {
    ReviewProject panel("house");
    auto resolve = [] { return ReviewBinding{}; };
    for (std::size_t i = 0; i < ReviewProject::max_peers; ++i)
      CHECK(panel.connect("peer" + std::to_string(i), resolve));
    CHECK(!panel.connect("extra", resolve));
    CHECK(panel.connect("peer0", resolve));
    CHECK(!panel.connect("extra", resolve));
    panel.disconnect("peer0");
    CHECK(panel.connect("extra", resolve));
  });

  test("Incoming changes (1088): oversized proposals cannot fill session history", [] {
    ReviewFixture f;
    f.panel.set_policy(ReviewPolicy::Review);
    f.proposal.changes.resize(257);
    for (int i = 0; i < 40; ++i)
      CHECK(f.panel.stage(f.proposal).status == EditStatus::Invalid);
    CHECK(!f.panel.history().empty() && f.panel.history().size() <= 16);
    CHECK(f.batches.empty());
  });
}

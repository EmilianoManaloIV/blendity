// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_board.h"
#include "../src/core/collab_peers.h"
#include "../src/editor/collaboration_board.h"

namespace {
using namespace bl::collab;

const std::string first_card(32, '1');
const std::string removed_card(32, '2');
const std::string third_card(32, '3');
const std::string fourth_card(32, '4');
const std::string scene_id(32, 'a');
const std::string project_id(32, 'b');

std::filesystem::path board_scratch() {
  return std::filesystem::u8path(test_dir()) / ("0739-board-" + new_collaboration_id());
}

std::string card_key(const std::string &id, const char *field) {
  return "board/" + id + "/" + field;
}

bool apply_board(Project &project, const char *op, const std::string &id, const char *field,
                 const char *value, std::string &error) {
  Edit edit;
  return board_edit(project.records(), {op, id, field, value, project.head()}, edit, error) &&
         project.apply(edit, error);
}

bool copy_revision(Project &source, Project &target, const std::string &id, std::string &error) {
  Revision revision;
  return source.store().read_revision(id, revision, error) && target.store().import_revision(revision, error);
}

bool share_tip(Project &source, Project &target, MergeResult &preview, std::string &error) {
  return copy_revision(source, target, source.head(), error) && target.integrate(source.head(), preview, error);
}

bool exchange_board_frames(PeerProject &host, PeerProject &guest) {
  for (int i = 0; i < 64; ++i) {
    bool delivered = false;
    const auto send = [&](PeerProject &from, const char *to_id, PeerProject &to, const char *from_id) {
      for (std::string frame = from.next(to_id); !frame.empty(); frame = from.next(to_id)) {
        if (!to.receive(from_id, frame)) return false;
        from.sent(to_id);
        delivered = true;
      }
      return true;
    };
    if (!send(host, "guest", guest, "host") || !send(guest, "host", host, "guest")) return false;
    if (!delivered) return true;
  }
  return false;
}

// Draw the same popup body as the dialog and interact at recorded widget rectangles.
struct BoardUi {
  ui::Context context;
  Image image;
  BoardDraft draft;
  BoardCards cards;
  std::map<std::string, std::string> scenes{{scene_id, "Town scene"}};
  std::string head;
  bool can_edit = true;
  std::vector<std::vector<std::string>> submitted;
  std::vector<std::string> opened;
  double now = 0;

  BoardUi() {
    image.resize(900, 800);
    context.record_buttons = true;
    frame();
    frame();
  }

  void frame() {
    const auto popup = context.id("board_test");
    context.begin_frame(&image, now += 0.1);
    if (!context.popup_open(popup)) context.open_popup(popup, {16, 12, 24, 20});
    context.popup(popup, 760, [&] {
      draw_board(context, draft, cards, scenes, head, can_edit,
                 [&](std::vector<std::string> args) { submitted.push_back(std::move(args)); },
                 [&](const std::string &scene) { opened.push_back(scene); });
    });
    context.end_frame();
    context.in = {};
  }

  void settle() {
    frame();
    frame();
  }

  Recti control(const char *label, const char *kind = "button") const {
    for (const auto &c : context.controls) {
      const int x = c.r.x + c.r.w / 2, y = c.r.y + c.r.h / 2;
      if (c.label == label && std::string(c.kind) == kind && c.clip.contains(x, y)) return c.r;
    }
    return {};
  }

  bool click(const char *label, const char *kind = "button") {
    const Recti r = control(label, kind);
    if (r.w <= 0 || r.h <= 0) return false;
    const int x = r.x + r.w / 2, y = r.y + r.h / 2;
    context.in.mx = x;
    context.in.my = y;
    context.in.down[0] = context.in.pressed[0] = true;
    frame();
    context.in.mx = x;
    context.in.my = y;
    context.in.released[0] = true;
    frame();
    settle();
    return true;
  }

  bool type(const char *label, const std::string &value, bool replace = true) {
    if (!click(label, "text")) return false;
    if (replace) {
      context.in.key_pressed[platform::KEY_A] = true;
      context.in.key_mods[platform::KEY_A] = platform::MOD_CTRL;
    } else context.in.key_pressed[platform::KEY_END] = true;
    frame();
    context.in.text = value;
    if (value.empty()) context.in.key_pressed[platform::KEY_BACKSPACE] = true;
    frame();
    context.in.key_pressed[platform::KEY_ENTER] = true;
    frame();
    return true;
  }

  std::optional<std::string> copy_text(const char *label) {
    if (!click(label, "text")) return {};
    std::optional<std::string> copied;
    context.clipboard_set = [&](const std::string &value) { copied = value; };
    context.in.key_pressed[platform::KEY_A] = true;
    context.in.key_mods[platform::KEY_A] = platform::MOD_CTRL;
    frame();
    context.in.key_pressed[platform::KEY_C] = true;
    context.in.key_mods[platform::KEY_C] = platform::MOD_CTRL;
    frame();
    context.clipboard_set = {};
    context.in.key_pressed[platform::KEY_ENTER] = true;
    frame();
    return copied;
  }

  bool accept(Project &project, const std::vector<std::string> &expected, std::string &error) {
    if (submitted.size() != 1 || submitted[0] != expected) return false;
    Revision base;
    Edit edit;
    if (!project.store().read_revision(expected[4], base, error) ||
        !board_edit(base.records, submitted[0], edit, error) || !project.apply(edit, error)) return false;
    submitted.clear();
    head = project.head();
    cards = read_board(project.records());
    settle();
    return true;
  }
};
} // namespace

void tests_collab_board() {
  test("Collaboration board: editors add, assign, move and link a card using the popup controls", [] {
    Project project(board_scratch());
    std::string error;
    CHECK(project.open(error) && project.create(project_id, "Art team", error));
    CHECK(project.apply({{{"scenes/" + scene_id + "/name", {}, "Town scene"}}}, error));
    BoardUi board;
    board.head = project.head();
    board.settle();
    CHECK(board.click("Add Card") && board.submitted.empty());
    CHECK(board.type("New card title", "Build the fountain") && board.click("Add Card"));
    if (board.submitted.size() != 1 || board.submitted[0].size() != 5) {
      CHECK(false);
      return;
    }
    const auto card_id = board.submitted[0][1];
    CHECK(collaboration_id(card_id));
    const bool created = board.accept(project, {"create", card_id, "title", "Build the fountain", project.head()}, error);
    CHECK(created);
    if (!created || board.cards.size() != 1) {
      CHECK(false);
      return;
    }
    CHECK(board.cards[0].column == "backlog");
    CHECK(!record_value(project.records(), card_key(card_id, "column")));
    const int backlog_x = board.control("Build the fountain").x;
    CHECK(board.click("Build the fountain") && board.click("Assignee"));
    const std::string assignment_base = project.head();
    CHECK(board.type("Field value", "Morgan"));
    // An unrelated commit while the field is open must not change its original base.
    CHECK(project.apply({{{"notes/team", {}, "New note"}}}, error));
    board.head = project.head();
    board.can_edit = false;
    board.settle();
    CHECK(board.control("Save Field").w == 0 && board.submitted.empty());
    board.can_edit = true;
    board.settle();
    CHECK(board.click("Save Field"));
    CHECK(board.accept(project, {"set", card_id, "assignee", "Morgan", assignment_base}, error));
    CHECK(record_value(project.records(), card_key(card_id, "assignee")) == "Morgan");
    CHECK(record_value(project.records(), "notes/team") == "New note");

    int x = backlog_x;
    const std::pair<const char *, const char *> moves[] = {
      {"To Do", "todo"}, {"In Progress", "in-progress"}, {"Done", "done"}, {"Backlog", "backlog"}
    };
    for (const auto &move : moves) {
      const auto base = project.head();
      CHECK(board.click("Column") && board.click(move.first) && board.click("Save Field"));
      const bool saved = board.accept(project, {"set", card_id, "column", move.second, base}, error);
      CHECK(saved);
      if (!saved) return;
      const Recti shown = board.control("Build the fountain");
      CHECK(shown.w > 0 && (std::string(move.second) == "backlog" ? shown.x == backlog_x : shown.x > x));
      x = shown.x;
    }
    CHECK(board.click("Scene") && board.click("Town scene") && board.click("Save Field"));
    CHECK(board.accept(project, {"set", card_id, "scene", scene_id, project.head()}, error));
    CHECK(board.click("Open Linked Scene") && board.opened == std::vector<std::string>{scene_id});
  });

  test("Collaboration board: viewers combine sprint and assignee filters and open an available scene", [] {
    BoardUi board;
    board.can_edit = false;
    board.head = std::string(64, 'd');
    board.cards = read_board({
      {card_key(first_card, "title"), "First fountain"},
      {card_key(first_card, "assignee"), "Morgan"},
      {card_key(first_card, "sprint"), "Sprint 12"},
      {card_key(first_card, "scene"), scene_id},
      {card_key(third_card, "title"), "Second fountain"},
      {card_key(third_card, "assignee"), "Morgan"},
      {card_key(third_card, "sprint"), "Sprint 13"},
      {card_key(fourth_card, "title"), "Third fountain"},
      {card_key(fourth_card, "assignee"), "Alex"},
      {card_key(fourth_card, "sprint"), "Sprint 12"},
      {card_key(fourth_card, "scene"), std::string(32, 'f')}
    });
    board.settle();
    CHECK(board.control("First fountain").w > 0 && board.control("Second fountain").w > 0 &&
          board.control("Third fountain").w > 0);
    CHECK(board.type("Filter by sprint", "Sprint 12"));
    CHECK(board.control("First fountain").w > 0 && board.control("Second fountain").w == 0 &&
          board.control("Third fountain").w > 0);
    CHECK(board.type("Filter by assignee", "Morgan"));
    CHECK(board.control("First fountain").w > 0 && board.control("Second fountain").w == 0 &&
          board.control("Third fountain").w == 0);
    CHECK(board.click("First fountain") && board.click("Open Linked Scene"));
    CHECK(board.opened == std::vector<std::string>{scene_id});
    CHECK(board.control("New card title", "text").w == 0 && board.control("Add Card").w == 0);
    CHECK(board.control("Save Field").w == 0 && board.control("Delete Card").w == 0);
    CHECK(board.type("Filter by assignee", "") && board.click("Third fountain"));
    CHECK(board.control("Open Linked Scene").w == 0 && board.submitted.empty());
  });

  test("Collaboration board: an unfinished field survives visiting another field and another card", [] {
    BoardUi board;
    board.head = std::string(64, 'a');
    board.cards = read_board({
      {card_key(first_card, "title"), "First fountain"},
      {card_key(first_card, "assignee"), "Morgan"},
      {card_key(third_card, "title"), "Second fountain"},
      {card_key(third_card, "assignee"), "Alex"}
    });
    board.settle();
    CHECK(board.click("First fountain") && board.click("Assignee"));
    const auto original_head = board.head;
    CHECK(board.type("Field value", "Taylor"));
    CHECK(board.click("Priority") && board.click("Second fountain"));
    CHECK(board.click("Assignee") && board.type("Field value", "Sam"));
    board.head = std::string(64, 'b');
    board.settle();
    CHECK(board.click("First fountain") && board.click("Assignee") && board.click("Save Field"));
    const std::vector<std::vector<std::string>> first_edit{{"set", first_card, "assignee", "Taylor", original_head}};
    CHECK(board.submitted == first_edit);
    board.submitted.clear();
    CHECK(board.click("Second fountain") && board.click("Assignee") && board.click("Save Field"));
    const std::vector<std::vector<std::string>> second_edit{{"set", third_card, "assignee", "Sam", original_head}};
    CHECK(board.submitted == second_edit);
  });

  test("Collaboration board: reloading a stale field discards its draft and uses the current head", [] {
    BoardUi board;
    board.head = std::string(64, 'a');
    board.cards = read_board({
      {card_key(first_card, "title"), "First fountain"},
      {card_key(first_card, "assignee"), "Morgan"}
    });
    CHECK(board.cards.size() == 1);
    if (board.cards.size() != 1) return;
    board.settle();
    CHECK(board.click("First fountain") && board.click("Assignee") && board.type("Field value", "Taylor"));
    board.head = std::string(64, 'b');
    board.cards.front().assignee = "Alex";
    board.settle();
    CHECK(board.click("Reload Field"));
    CHECK(board.submitted.empty());
    CHECK(board.type("Field value", " Lee", false) && board.click("Save Field"));
    const std::vector<std::vector<std::string>> edit{{"set", first_card, "assignee", "Alex Lee", board.head}};
    CHECK(board.submitted == edit);
  });

  test("Collaboration board: overlapping card additions keep separate identities until the matching card appears", [] {
    BoardUi board;
    board.head = std::string(64, 'a');
    board.settle();
    CHECK(board.type("New card title", "Fountain") && board.click("Add Card"));
    CHECK(board.submitted.size() == 1 && board.submitted.front().size() == 5);
    if (board.submitted.size() != 1 || board.submitted.front().size() != 5) return;
    const auto first = board.submitted.front();
    CHECK(collaboration_id(first[1]) && first[0] == "create" && first[2] == "title" && first[3] == "Fountain");
    const auto retry = [&](const std::vector<std::string> &original) {
      board.submitted.clear();
      CHECK(board.click("Add Card"));
      const std::vector<std::vector<std::string>> unchanged{original};
      CHECK(board.submitted.empty() || board.submitted == unchanged);
      board.submitted.clear();
    };
    retry(first);
    CHECK(board.type("New card title", "Bridge") && board.click("Add Card"));
    CHECK(board.submitted.size() == 1 && board.submitted.front().size() == 5);
    if (board.submitted.size() != 1 || board.submitted.front().size() != 5) return;
    const auto second = board.submitted.front();
    CHECK(collaboration_id(second[1]) && second[1] != first[1] && second[0] == "create" &&
          second[2] == "title" && second[3] == "Bridge");
    retry(second);

    // The first addition appears alongside another user's card with the second title.
    board.head = std::string(64, 'b');
    RecordMap records{{card_key(first[1], "title"), "Fountain"}, {card_key(fourth_card, "title"), "Bridge"}};
    board.cards = read_board(records);
    board.settle();
    CHECK(board.copy_text("New card title") == "Bridge");
    retry(second);
    // A projection containing the second ID with different text is also insufficient.
    board.head = std::string(64, 'c');
    records[card_key(second[1], "title")] = "Other title";
    board.cards = read_board(records);
    board.settle();
    CHECK(board.copy_text("New card title") == "Bridge");
    retry(second);
    board.head = std::string(64, 'd');
    records[card_key(second[1], "title")] = "Bridge";
    board.cards = read_board(records);
    board.settle();
    CHECK(board.copy_text("New card title") == "");
    CHECK(board.click("Add Card") && board.submitted.empty());
    // Once acknowledged, a later card may intentionally reuse the first title.
    CHECK(board.type("New card title", "Fountain") && board.click("Add Card"));
    CHECK(board.submitted.size() == 1 && board.submitted.front().size() == 5 &&
          board.submitted.front()[1] != first[1] && board.submitted.front()[1] != second[1]);
  });

  test("Collaboration board: deleted cards expose all edited fields while another card stays selected", [] {
    BoardUi board;
    board.head = std::string(64, 'a');
    RecordMap records{{card_key(first_card, "title"), "Fountain"}, {card_key(third_card, "title"), "Bridge"}};
    board.cards = read_board(records);
    board.settle();
    CHECK(board.click("Fountain") && board.click("Assignee") && board.type("Field value", "Taylor"));
    CHECK(board.click("Priority") && board.type("Field value", "High") && board.click("Bridge"));
    board.head = std::string(64, 'b');
    records.erase(card_key(first_card, "title"));
    board.cards = read_board(records);
    board.settle();
    CHECK(board.control("Fountain").w == 0 && board.copy_text("Field value") == "Bridge");
    CHECK(board.copy_text("Recovered Assignee") == "Taylor");
    CHECK(board.copy_text("Recovered Priority") == "High");
    CHECK(board.control("Recovered Title", "text").w == 0);
    CHECK(board.click("Discard Assignee Draft"));
    CHECK(board.control("Recovered Assignee", "text").w == 0 && board.copy_text("Recovered Priority") == "High");
    CHECK(board.click("Discard Priority Draft"));
    CHECK(board.control("Recovered Priority", "text").w == 0 && board.submitted.empty());
    CHECK(board.copy_text("Field value") == "Bridge");
  });

  test("Collaboration board: clean fields follow the latest revision and a pending change can be reverted", [] {
    BoardUi board;
    board.head = std::string(64, 'a');
    RecordMap records{{card_key(first_card, "title"), "Fountain"}, {card_key(first_card, "assignee"), "Morgan"}};
    board.cards = read_board(records);
    board.settle();
    CHECK(board.click("Fountain") && board.click("Assignee"));
    CHECK(board.click("Save Field") && board.submitted.empty());

    const auto first_base = std::string(64, 'b');
    board.head = first_base;
    records[card_key(first_card, "assignee")] = "Alex";
    board.cards = read_board(records);
    board.settle();
    CHECK(board.type("Field value", " Lee", false) && board.click("Save Field"));
    const std::vector<std::vector<std::string>> first{{"set", first_card, "assignee", "Alex Lee", first_base}};
    CHECK(board.submitted == first);
    board.submitted.clear();

    CHECK(board.type("Field value", "Alex"));
    CHECK(board.click("Save Field") && board.submitted.empty());
    board.head = std::string(64, 'c');
    records[card_key(first_card, "assignee")] = "Alex Lee";
    board.cards = read_board(records);
    board.settle();
    CHECK(board.copy_text("Field value") == "Alex");
    CHECK(board.click("Save Field"));
    const std::vector<std::vector<std::string>> revert{{"set", first_card, "assignee", "Alex", board.head}};
    CHECK(board.submitted == revert);
  });

  test("Collaboration board: an unacknowledged dirty field can be submitted again", [] {
    BoardUi board;
    board.head = std::string(64, 'a');
    board.cards = read_board({{card_key(first_card, "title"), "Fountain"}});
    board.settle();
    CHECK(board.click("Fountain") && board.click("Assignee") && board.type("Field value", "Taylor"));
    CHECK(board.click("Save Field"));
    const std::vector<std::vector<std::string>> edit{{"set", first_card, "assignee", "Taylor", board.head}};
    CHECK(board.submitted == edit);
    // There is no acknowledgement if the worker refuses the request.
    board.submitted.clear();
    board.head = std::string(64, 'b');
    board.settle();
    CHECK(board.click("Save Field") && board.submitted == edit);
  });

  test("Collaboration board: offline fields, a deletion and same-title creations merge and reopen in order", [] {
    const auto root = board_scratch();
    Project local(root / "local"), remote(root / "remote");
    std::string error;
    MergeResult preview;
    Revision project_revision, initial, last;
    CHECK(local.open(error) && remote.open(error) && local.create(project_id, "Art team", error));
    CHECK(local.store().read_revision(local.head(), project_revision, error));
    CHECK(local.apply({{
        {card_key(first_card, "title"), {}, "Courtyard"},
        {card_key(removed_card, "title"), {}, "Obsolete idea"},
        {card_key(removed_card, "priority"), {}, "Low"}
    }}, error));
    CHECK(local.store().read_revision(local.head(), initial, error));
    CHECK(remote.store().import_revision(project_revision, error) && share_tip(local, remote, preview, error));
    CHECK(local.head() == remote.head());

    CHECK(apply_board(local, "set", first_card, "assignee", "Morgan", error));
    const auto local_assigned = local.head();
    CHECK(apply_board(local, "delete", removed_card, "", "", error));
    const auto local_deleted = local.head();
    CHECK(apply_board(local, "create", fourth_card, "title", "Another fountain", error));
    const auto local_created = local.head();
    CHECK(apply_board(remote, "set", first_card, "description", "Smooth the basin", error));
    const auto remote_described = remote.head();
    CHECK(apply_board(remote, "create", third_card, "title", "Another fountain", error));

    CHECK(copy_revision(remote, local, remote_described, error));
    CHECK(share_tip(remote, local, preview, error) && preview.conflicts.empty());
    CHECK(copy_revision(local, remote, local_assigned, error));
    CHECK(copy_revision(local, remote, local_deleted, error));
    CHECK(copy_revision(local, remote, local_created, error));
    CHECK(share_tip(local, remote, preview, error) && preview.conflicts.empty());
    CHECK(local.records() == remote.records() && local.head() == remote.head());
    CHECK(!record_value(local.records(), card_key(removed_card, "title")) &&
          !record_value(local.records(), card_key(removed_card, "priority")));

    Project reopened(root / "local");
    CHECK(reopened.open(error) && reopened.head() == local.head() && reopened.records() == local.records());
    const auto cards = read_board(reopened.records());
    CHECK(cards.size() == 3);
    if (cards.size() != 3) return;
    CHECK(cards[0].id == first_card && cards[0].assignee == "Morgan" && cards[0].description == "Smooth the basin");
    CHECK(cards[1].id == third_card && cards[2].id == fourth_card);
    CHECK(cards[1].title == "Another fountain" && cards[2].title == cards[1].title);
    CHECK(reopened.store().read_revision(initial.id, last, error) && last.records == initial.records);
  });

  test("Collaboration board: changing the same field offline asks for a choice only for that field", [] {
    const auto root = board_scratch();
    Project local(root / "local"), remote(root / "remote");
    std::string error;
    MergeResult preview;
    CHECK(local.open(error) && remote.open(error) && local.create(project_id, "Art team", error));
    Revision parent;
    CHECK(local.store().read_revision(local.head(), parent, error) && remote.store().import_revision(parent, error));
    CHECK(apply_board(local, "create", first_card, "title", "Courtyard", error));
    CHECK(share_tip(local, remote, preview, error));
    CHECK(apply_board(local, "set", first_card, "assignee", "Morgan", error));
    CHECK(apply_board(remote, "set", first_card, "assignee", "Alex", error));
    const auto left = local.head(), right = remote.head();
    CHECK(apply_board(local, "set", first_card, "sprint", "Sprint 12", error));

    const auto before_resolution = local.head();
    const auto key = card_key(first_card, "assignee");
    CHECK(share_tip(remote, local, preview, error) && local.head() == before_resolution);
    CHECK(preview.conflicts.size() == 1 && preview.conflicts.count(key) == 1);
    if (!preview.conflicts.count(key)) return;
    const auto conflict = preview.conflicts.at(key);
    CHECK(!conflict.base && conflict.local == "Morgan" && conflict.remote == "Alex");
    CHECK(!local.resolve(preview, {}, error) && local.head() == before_resolution);
    CHECK(local.resolve(preview, {{key, conflict.remote}}, error));
    const auto cards = read_board(local.records());
    CHECK(cards.size() == 1);
    if (cards.size() != 1) return;
    CHECK(cards[0].assignee == "Alex" && cards[0].sprint == "Sprint 12");
    CHECK(local.contains(local.head(), left, error) && local.contains(local.head(), right, error));
  });

  test("Collaboration board: an existing project opens as-is and recovers a queued board edit after restart", [] {
    const auto root = board_scratch();
    std::string error;
    Revision legacy;
    {
      Project existing(root / "host");
      CHECK(existing.open(error) && existing.create(project_id, "Older project", error));
      CHECK(existing.apply({{{"scenes/" + scene_id + "/name", {}, "Town scene"},
                             {"notes/project.md", {}, "Keep this note"}}}, error));
      CHECK(existing.store().read_revision(existing.head(), legacy, error));
    }
    PeerProject host(root / "host");
    CHECK(host.open(error) && host.project().head() == legacy.id && host.project().records() == legacy.records);
    CHECK(read_board(host.project().records()).empty());
    CHECK(apply_board(host.project(), "create", first_card, "title", "Courtyard", error));
    host.host();
    std::string queued_base;
    {
      PeerProject guest(root / "guest");
      CHECK(guest.open(error) && host.add("guest", false) && guest.add("host", true));
      CHECK(exchange_board_frames(host, guest));
      queued_base = guest.project().head();
      CHECK(!queued_base.empty() && queued_base == host.project().head());
      Edit edit;
      const bool queued = board_edit(guest.project().records(), {"set", first_card, "sprint", "Sprint 13", queued_base},
                                     edit, error) && guest.submit(std::move(edit), error);
      CHECK(queued && guest.editing());
      CHECK(guest.project().head() == queued_base && !record_value(guest.project().records(), card_key(first_card, "sprint")));
      std::string journal;
      CHECK(guest.project().store().read_draft(journal, error) && !journal.empty());
      // Destroy before delivering the guest request or any host acknowledgment.
    }
    PeerProject recovered(root / "guest");
    CHECK(recovered.open(error) && !recovered.editing() && !recovered.conflict());
    const auto cards = read_board(recovered.project().records());
    CHECK(cards.size() == 1 && cards[0].id == first_card && cards[0].sprint == "Sprint 13");
    CHECK(record_value(recovered.project().records(), "notes/project.md") == "Keep this note");
    CHECK(!record_value(host.project().records(), card_key(first_card, "sprint")));
    Revision read;
    CHECK(recovered.project().store().read_revision(recovered.project().head(), read, error) &&
          read.parents == std::vector<std::string>{queued_base});
    CHECK(recovered.project().store().read_revision(legacy.id, read, error) && read.records == legacy.records);
    std::string journal;
    CHECK(recovered.project().store().read_draft(journal, error) && journal.empty());
  });
}

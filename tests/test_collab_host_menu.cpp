// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_project.h"

#include <chrono>
#include <memory>
#include <thread>

namespace {

template<class Predicate> bool wait_for_editor(Editor &ed, Predicate ready) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  do {
    ed.step_frame_headless();
    if (ready()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } while (std::chrono::steady_clock::now() < deadline);
  return false;
}

bool click_collaboration_row(Editor &ed, const std::string &key) {
  Recti rect;
  if (!ed.button_rect_for_test(key, rect)) return false;
  r34_click(ed, rect.x + rect.w / 2, rect.y + rect.h / 2);
  return true;
}

bool hover_collaboration_submenu(Editor &ed, const std::string &label) {
  Recti rect;
  if (!ed.button_rect_for_test("submenu:" + label, rect)) return false;
  ed.step_frame_headless({r34_mouse(R34ET::MouseMove, rect.x + rect.w / 2, rect.y + rect.h / 2)});
  ed.step_frame_headless();
  return true;
}

bool focus_collaboration_note(Editor &ed) {
  for (const auto &control : ed.ui_for_test().controls) {
    if (control.label != "Note, label or pinned comment") continue;
    const Recti rect = control.r.intersect(control.clip);
    if (rect.w <= 0 || rect.h <= 0) return false;
    r34_click(ed, rect.x + rect.w / 2, rect.y + rect.h / 2);
    return ed.ui_for_test().edit_rect_for_test().w > 0;
  }
  return false;
}

struct CollaborationMenuSandbox {
  const std::string old_asset_root = asset_root();
  ~CollaborationMenuSandbox() { set_asset_root(old_asset_root); }
};

}  // namespace

void run_collab_host_menu_tests() {
  test("Collaboration: trusted enrollment controls open from the collaboration menu", [] {
    const std::string project = fs::join(test_dir(), "trusted-menu-" + bl::collab::new_collaboration_id());
    const char *existing = std::getenv("BLENDITY_PROJECT");
    const std::string previous = existing ? existing : "";
    CollaborationMenuSandbox sandbox;
    set_env("BLENDITY_PROJECT", project);
    Editor ed;
    ed.init_headless(1440, 900);
    if (previous.empty()) clear_env("BLENDITY_PROJECT");
    else set_env("BLENDITY_PROJECT", previous);
    ed.record_buttons_for_test(true);
    ed.command("collaboration open");
    ed.command("collaboration panel");
    Recti rect;
    // Opening the local copy can insert a status row while the popup is settling.
    // Use the current row position until the real hover reveals the submenu.
    CHECK(wait_for_editor(ed, [&] {
      return hover_collaboration_submenu(ed, "Host Succession") &&
             ed.button_rect_for_test("menu:Show Device Fingerprint", rect);
    }));
    CHECK(ed.button_rect_for_test("menu:Show Device Fingerprint", rect));
    CHECK(ed.button_rect_for_test("menu:Load Approved Setup", rect));
    CHECK(ed.button_rect_for_test("menu:Create Trusted Roster", rect));
  });
  test("Collaboration: Shared Scenes and Shared Notes and Labels work through real menu events", [] {
    const std::string project = fs::join(test_dir(), "collab-menu-" + bl::collab::new_collaboration_id());
    const char *env = std::getenv("BLENDITY_PROJECT");
    const std::string old_project = env ? env : "";
    CollaborationMenuSandbox sandbox;
    set_env("BLENDITY_PROJECT", project);
    auto editor = std::make_unique<Editor>();
    Editor &ed = *editor;
    ed.init_headless(1440, 900);
    if (old_project.empty()) clear_env("BLENDITY_PROJECT");
    else set_env("BLENDITY_PROJECT", old_project);
    ed.record_buttons_for_test(true);

    ed.scene().name = "First menu scene";
    const auto *initial = &ed.scene();
    ed.command("collaboration create Menu regression");
    const bool initially_published = wait_for_editor(ed, [&] { return &ed.scene() != initial; });
    CHECK(initially_published);
    if (!initially_published) return;

    ed.scene().name = "Second menu scene";
    const auto *first_copy = &ed.scene();
    ed.command("collaboration addscene");
    const bool second_published = wait_for_editor(ed, [&] { return &ed.scene() != first_copy; });
    CHECK(second_published);
    if (!second_published) return;

    ed.command("collaboration panel");
    ed.step_frame_headless();
    const bool switched = hover_collaboration_submenu(ed, "Shared Scenes") &&
                          click_collaboration_row(ed, "menu:First menu scene");
    CHECK(switched);
    if (!switched) return;
    CHECK(wait_for_editor(ed, [&] { return ed.scene().name == "First menu scene"; }));

    ed.command("collaboration panel");
    ed.step_frame_headless();
    const bool focused = hover_collaboration_submenu(ed, "Shared Notes and Labels") && focus_collaboration_note(ed);
    CHECK(focused);
    if (!focused) return;
    const std::string message = "A note saved through the submenu";
    std::vector<platform::Event> typing;
    for (unsigned char c : message) {
      platform::Event event;
      event.type = platform::EventType::Text;
      event.codepoint = c;
      typing.push_back(event);
    }
    ed.step_frame_headless(typing);
    CHECK(click_collaboration_row(ed, "menu:Save Project Note"));
    ed.step_frame_headless();
    Recti save_row;
    CHECK(!ed.button_rect_for_test("menu:Save Project Note", save_row));
    // Destruction drains the collaboration worker queue. Store::open takes the same exclusive
    // lock as a commit, so observing while the worker saves can make the save fail.
    editor.reset();
    const auto replica = std::filesystem::u8path(fs::join(project, ".blendity-collaboration"));
    bl::collab::Store store(replica);
    bl::collab::Revision head;
    std::string error;
    const bool read = store.open(error) && !store.head().empty() && store.read_revision(store.head(), head, error);
    CHECK(read);
    CHECK(read && bl::collab::record_value(head.records, "notes/project.md") == message);
  });
}

// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_project.h"
#include "../src/core/collab_transport.h"

#include <chrono>
#include <memory>
#include <string_view>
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

void init_network_editor(Editor &ed, const std::string &root) {
  const char *project = std::getenv("BLENDITY_PROJECT");
  const char *prefs = std::getenv("BLENDITY_PREFS_DIR");
  const std::string old_project = project ? project : "";
  const std::string old_prefs = prefs ? prefs : "";
  set_env("BLENDITY_PROJECT", fs::join(root, "project"));
  set_env("BLENDITY_PREFS_DIR", fs::join(root, "prefs"));
  ed.init_headless(1440, 900);
  set_env("BLENDITY_PROJECT", old_project);
  set_env("BLENDITY_PREFS_DIR", old_prefs);
  ed.record_buttons_for_test(true);
  ed.step_frame_headless();
}

bool open_network_from_window_menu(Editor &ed) {
  if (!click_collaboration_row(ed, "menubar:Window")) return false;
  const auto &controls = ed.ui_for_test().controls;
  const bool direct = std::any_of(controls.begin(), controls.end(), [](const auto &control) {
    return control.label == "Network" && std::string_view(control.kind) == "menu" && control.layer == 1;
  });
  if (!direct || !click_collaboration_row(ed, "menu:Network")) return false;
  ed.step_frame_headless();
  return ed.in_main_dock_for_test(WindowKind::Network) && ed.tab_rect_for_test(WindowKind::Network).w > 0;
}

Recti network_control(Editor &ed, const std::string &label) {
  const Recti leaf = ed.dock_leaf_rect_for_test(WindowKind::Network);
  for (const auto &control : ed.ui_for_test().controls) {
    if (control.label == label && control.layer == 0)
      return control.r.intersect(control.clip).intersect(leaf);
  }
  return {};
}

bool click_network_control(Editor &ed, const std::string &label) {
  ed.step_frame_headless();  // Worker updates can move rows since this editor last drew.
  const Recti target = network_control(ed, label);
  if (target.w <= 0 || target.h <= 0) return false;
  r34_click(ed, target.x + target.w / 2, target.y + target.h / 2);
  return true;
}

bool type_network_field(Editor &ed, const std::string &label, const std::string &value) {
  if (!click_network_control(ed, label) || ed.ui_for_test().edit_rect_for_test().w <= 0) return false;
  std::vector<platform::Event> events;
  for (unsigned char c : value) {
    platform::Event event;
    event.type = R34ET::Text;
    event.codepoint = c;
    events.push_back(event);
  }
  ed.step_frame_headless(events);
  platform::Event enter;
  enter.type = R34ET::KeyDown;
  enter.key = platform::KEY_ENTER;
  ed.step_frame_headless({enter});
  return true;
}

bool close_network_tab(Editor &ed) {
  const Recti tab = ed.tab_rect_for_test(WindowKind::Network);
  if (tab.w <= 0 || tab.h <= 0) return false;
  const int x = tab.x + tab.w / 2;
  const int y = tab.y + tab.h / 2;
  ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
  auto press = r34_mouse(R34ET::MouseDown, x, y);
  press.button = 2;
  ed.step_frame_headless({press});
  press.type = R34ET::MouseUp;
  ed.step_frame_headless({press});
  return !ed.in_main_dock_for_test(WindowKind::Network);
}

bool collaboration_reports(Editor &ed, const std::string &role, const std::string &detail) {
  std::vector<LogEntry> entries;
  const size_t cursor = Log::fetch(0, entries);
  ed.command("collaboration status");
  entries.clear();
  Log::fetch(cursor, entries);
  return std::any_of(entries.begin(), entries.end(), [&](const LogEntry &entry) {
    return entry.text.find("Collaboration: " + role + ", ") == 0 && entry.text.find(detail) != std::string::npos;
  });
}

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

  test("Dock sizing (0844): clicking the minimum-width divider preserves the saved split", [] {
    CollaborationMenuSandbox sandbox;
    Editor ed;
    init_network_editor(ed, fs::join(test_dir(), "network-width"));
    ed.command("layout H(0.92,L(0:0),L(27:0))");
    r34_steps(ed,3);
    Recti tab = ed.dock_leaf_rect_for_test(WindowKind::Network);
    auto &ui = const_cast<ui::Context &>(ed.ui_for_test());
    const int required = ui.font.text_width("Open Local Shared Copy") + ui.px(8) + 2*ui.px(6) + ui.px(12);
    std::printf("    Network width %d, text and gutters require %d\n",tab.w,required);
    CHECK(tab.w > 1440*0.08f && tab.w >= required);
    const auto saved = ed.dock_serialize_for_test();
    r34_click(ed,tab.x-2,tab.y+tab.h/2);
    CHECK(ed.dock_serialize_for_test() == saved);
  });

  test("Network window (0834): Window opens the dock directly, the splitter resizes it, and the tab reopens", [] {
    CollaborationMenuSandbox sandbox;
    Editor ed;
    init_network_editor(ed, fs::join(test_dir(), "network-dock"));
    ed.command("layout H(0.70,L(0:0),L(2:0))");
    ed.step_frame_headless();
    CHECK(!ed.in_main_dock_for_test(WindowKind::Network));
    const bool opened = open_network_from_window_menu(ed);
    CHECK(opened);
    if (!opened) return;

    const Recti initial = ed.dock_leaf_rect_for_test(WindowKind::Network);
    const int x = initial.right() + 1;
    const int y = initial.y + initial.h / 2;
    const int narrowed = x - initial.w / 3;
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseDown, x, y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseMove, narrowed, y)});
    ed.step_frame_headless({r34_mouse(R34ET::MouseUp, narrowed, y)});
    ed.step_frame_headless();
    const Recti pane = ed.dock_leaf_rect_for_test(WindowKind::Network);
    CHECK(pane.w > 0 && pane.w < initial.w);

    const Recti refresh = network_control(ed, "Refresh Nearby Sessions");
    if (bl::collab::PeerTransport::available()) {
      CHECK(refresh.w > 0 && refresh.w <= pane.w && refresh.h >= ed.ui_for_test().row_h());
    } else {
      CHECK(refresh.w == 0);
      CHECK(network_control(ed, "Create Shared Project").w == 0);
      CHECK(network_control(ed, "Connect").w == 0);
    }

    const std::string layout = ed.dock_serialize_for_test();
    CHECK(open_network_from_window_menu(ed));
    CHECK(ed.dock_serialize_for_test() == layout);
    CHECK(close_network_tab(ed));
    CHECK(open_network_from_window_menu(ed));
  });

  test("Network window (0834): LAN discovery and passcode connect two editors, and closing the tab keeps the session", [] {
    if (!bl::collab::PeerTransport::available()) return;
    CollaborationMenuSandbox sandbox;
    const std::string room = "Network Window Test " + bl::collab::new_collaboration_id().substr(0, 8);
    const std::string root = fs::join(test_dir(), room);
    std::string copied;
    auto host = std::make_unique<Editor>();
    auto guest = std::make_unique<Editor>();
    init_network_editor(*host, fs::join(root, "host"));
    init_network_editor(*guest, fs::join(root, "guest"));
    const_cast<ui::Context &>(host->ui_for_test()).clipboard_set = [&](const std::string &value) { copied = value; };

    const bool opened = open_network_from_window_menu(*host) && open_network_from_window_menu(*guest);
    CHECK(opened);
    if (!opened) return;
    host->scene().name = "Network window shared scene";
    const bool created = type_network_field(*host, "Shared project name", room) &&
                         click_network_control(*host, "Create Shared Project");
    CHECK(created);
    if (!created) return;
    const bool hosting = wait_for_editor(*host, [&] { return network_control(*host, "Host on LAN").w > 0; }) &&
                         click_network_control(*host, "Host on LAN") &&
                         wait_for_editor(*host, [&] { return network_control(*host, "Copy Host Passcode").w > 0; });
    CHECK(hosting);
    if (!hosting) return;

    CHECK(click_network_control(*host, "Copy Host Passcode"));
    const std::string passcode = copied;
    CHECK(!passcode.empty());

    // The advanced Collaboration panel can issue a link with edit access. Network's
    // generic copy action must never mistake that link for the passcode guest link.
    host->command("collaboration panel");
    host->step_frame_headless();
    const bool private_link_issued = click_collaboration_row(*host, "menu:Create Private Editor Link") &&
        wait_for_editor(*host, [&] { return collaboration_reports(*host, "Host", ", Private join link created, "); });
    CHECK(private_link_issued);
    if (!private_link_issued) return;
    CHECK(network_control(*host, "Copy Session Link").w == 0);

    CHECK(click_network_control(*host, "Create Session Link"));
    const bool has_link = wait_for_editor(*host, [&] { return network_control(*host, "Copy Session Link").w > 0; });
    CHECK(has_link);
    if (!has_link || passcode.empty()) return;
    copied.clear();
    CHECK(click_network_control(*host, "Copy Session Link"));
    const std::string link = copied;
    CHECK(!link.empty() && link.find(passcode) == std::string::npos);

    const bool found = type_network_field(*guest, "Host IPv4 address (optional)", "127.0.0.1") &&
                       click_network_control(*guest, "Refresh Nearby Sessions") &&
                       wait_for_editor(*guest, [&] { return network_control(*guest, room).w > 0; });
    CHECK(found);
    if (!found) return;
    const bool connecting = click_network_control(*guest, room) &&
                            type_network_field(*guest, "Host passcode", passcode) &&
                            click_network_control(*guest, "Connect");
    CHECK(connecting);
    if (!connecting) return;
    const bool joined = wait_for_editor(*guest, [&] { return guest->scene().name == "Network window shared scene"; });
    CHECK(joined);
    if (!joined) return;

    Recti scope;
    CHECK(wait_for_editor(*guest, [&] {
      return guest->button_rect_for_test("network:project:" + room, scope) &&
             guest->button_rect_for_test("network:access:Filtered view. Only granted transforms can be edited.", scope);
    }));
    for (const auto &help : guest->ui_for_test().tooltip_texts) {
      CHECK(help.second.find(passcode) == std::string::npos);
      CHECK(help.second.find(link) == std::string::npos);
    }
    guest->command("collaboration panel");
    guest->step_frame_headless();
    CHECK(hover_collaboration_submenu(*guest, "Shared Notes and Labels"));
    CHECK(click_collaboration_row(*guest, "menu:Save Project Note"));
    CHECK(guest->button_rect_for_test("menu:Save Project Note", scope));  // A disabled row does not dispatch or close.
    guest->ui_mut_for_test().close_popups();
    guest->step_frame_headless();
    CHECK(close_network_tab(*host));
    guest->step_frame_headless();
    Recti disconnect_button;
    CHECK(guest->button_rect_for_test("Disconnect", disconnect_button) && disconnect_button.w > 0);
    CHECK(network_control(*guest, "Disconnect").w > 0);
    const bool reopened = open_network_from_window_menu(*host);
    CHECK(reopened);
    if (!reopened) return;
    copied.clear();
    CHECK(click_network_control(*host, "Copy Session Link"));
    CHECK(!link.empty() && copied == link);
    CHECK(collaboration_reports(*host, "Host", ", 1 peers, scene "));
    CHECK(collaboration_reports(*guest, "Guest", ", 1 peers, scene "));

    const Recti host_disconnect = network_control(*host, "Disconnect");
    CHECK(host_disconnect.w > 0);
    const int x = host_disconnect.x + host_disconnect.w / 2;
    const int y = host_disconnect.y + host_disconnect.h / 2;
    host->step_frame_headless({r34_mouse(R34ET::MouseMove, x, y)});
    host->step_frame_headless({r34_mouse(R34ET::MouseDown, x, y)});
    CHECK(click_network_control(*guest, "Disconnect"));
    CHECK(wait_for_editor(*guest, [&] { return network_control(*guest, "Refresh Nearby Sessions").w > 0; }));
    CHECK(network_control(*guest, "Host on LAN").w == 0);
    CHECK(guest->button_rect_for_test("network:access:Filtered copy. Reconnect to request edits.", scope));
    CHECK(!guest->button_rect_for_test("network:access:Filtered view. Only granted transforms can be edited.", scope));
    CHECK(wait_for_editor(*host, [&] { return collaboration_reports(*host, "Host", ", 0 peers, scene "); }));
    host->step_frame_headless();
    CHECK(network_control(*host, "Disconnect").y == host_disconnect.y);
    host->step_frame_headless({r34_mouse(R34ET::MouseUp, x, y)});
    CHECK(wait_for_editor(*host, [&] { return network_control(*host, "Host on LAN").w > 0; }));
  });
}

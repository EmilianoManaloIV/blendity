// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_project.h"
#include "../src/core/collab_admission.h"
#include "../src/core/collab_transport.h"
#include "../src/editor/editor_collaboration.h"

namespace {

bool collab_wait(const std::function<bool()> &condition) {
  const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(10);
  do {
    if (condition()) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } while (std::chrono::steady_clock::now() < end);
  return false;
}

}  // namespace

void run_collab_worker_tests() {
  using namespace bl::collab;
  test("Collaboration: the editor panel offers actions for a new local copy", [] {
    Editor editor;
    editor.init_headless(1200, 800);
    editor.record_buttons_for_test(true);
    editor.command("collaboration panel");
    editor.step_frame_headless();
    const auto &controls = editor.ui_for_test().controls;
    const auto has = [&](const std::string &label) {
      return std::any_of(controls.begin(), controls.end(), [&](const auto &control) { return control.label == label; });
    };
    CHECK(has("Create Shared Project"));
    CHECK(has("Open Local Shared Copy"));
    CHECK(has("Join Shared Project"));
    CHECK(has("Join Session"));
  });
  test("Collaboration: private codes expire, can be revoked and bind to one connection", [] {
    HostAdmission host;
    const auto now = HostAdmission::Clock::now();
    CHECK(!host.start(AccessMode::InviteOnly, 9));
    CHECK(host.start(AccessMode::InviteOnly, 8));
    CHECK(host.has_room(6) && !host.has_room(7));
    CHECK(host.set_limit(2) && !host.has_room(1));
    const std::string offer(64, 'a'), answer(64, 'b'), other(64, 'c');
    const auto code = host.issue_invite(now);
    const auto proof = admission_proof(code, host.session(), offer, answer, false);
    std::string response;
    AdmissionRole role = AdmissionRole::Viewer;
    CHECK(valid_join_code(code));
    CHECK(!host.authenticate(proof, offer, other, now, response, role));
    CHECK(host.authenticate(proof, offer, answer, now, response, role));
    CHECK(role == AdmissionRole::Editor);
    CHECK(proof_matches(admission_proof(code, host.session(), offer, answer, true), response));
    CHECK(!host.authenticate(proof, offer, answer, now, response, role));
    const auto expiring = host.issue_invite(now);
    const auto late = now + std::chrono::hours(24);
    CHECK(!host.authenticate(admission_proof(expiring, host.session(), offer, answer, false),
                             offer, answer, late, response, role));
    const auto revoked = host.issue_invite(late);
    host.revoke_invites();
    CHECK(!host.authenticate(admission_proof(revoked, host.session(), offer, answer, false),
                             offer, answer, late, response, role));
  });
  test("Collaboration: a pasted private LAN link connects two workers without manual offers", [] {
    if (!PeerTransport::available()) return;
    unsigned short port = 0;
    {
      LanSignaling probe;
      if (probe.open(false)) port = probe.port();
    }
    CHECK(port != 0);
    if (!port) return;
    const auto root = std::filesystem::u8path(test_dir()) / ("lan-" + new_collaboration_id());
    EditorCollaboration host(root / "host"), guest(root / "guest"), rejected(root / "rejected");
    auto scene = std::make_unique<Scene>();
    scene->name = "Private scene";
    scene->create("Private object");
    CHECK(host.enqueue({Action::Create, {"Private room"}, std::move(scene)}));
    CHECK(host.enqueue({Action::StartHosting, {"2", std::to_string(port)}, {}}));
    CHECK(host.enqueue({Action::IssueSessionInvite, {}, {}}));
    const bool ready = collab_wait([&] { return !host.view().session_link.empty(); });
    CHECK(ready);
    if (!ready) return;
    const std::string link = host.view().session_link;
    auto bad = link;
    const size_t code = std::string("blendity:join:").size() + 65;
    bad[code] = bad[code] == '0' ? '1' : '0';
    CHECK(rejected.enqueue({Action::JoinHosted, {bad, "127.0.0.1"}, {}}));
    CHECK(collab_wait([&] {
      const auto view = rejected.view();
      return view.status == "Session join could not be verified" && host.view().pending_joins == 0;
    }));
    CHECK(rejected.view().head.empty() && rejected.view().project.empty());
    CHECK(guest.enqueue({Action::JoinHosted, {link, "127.0.0.1"}, {}}));
    const bool joined = collab_wait([&] {
      const auto view = guest.view();
      return view.peers == 1 && view.scenes.size() == 1 && view.project == "Private room";
    });
    CHECK(joined);
    if (!joined) return;
    CHECK(host.view().seats == 2 && host.view().peers == 1);
    auto landing = guest.take_scene();
    CHECK(landing.scene && landing.scene->object_count() == 1);
  });
  test("Collaboration: closing a shared scene keeps a draft in the replica directory", [] {
    const std::string root = fs::join(test_dir(), "collab-close-" + new_collaboration_id());
    const char *project_env = std::getenv("BLENDITY_PROJECT");
    const std::string previous_project = project_env ? project_env : "";
    const std::string previous_asset_root = asset_root();
    set_env("BLENDITY_PROJECT", root);
    Editor editor;
    editor.init_headless(640, 400);
    if (previous_project.empty()) clear_env("BLENDITY_PROJECT");
    else set_env("BLENDITY_PROJECT", previous_project);
    editor.scene().name = "../../sentinel";
    const std::string sentinel = fs::join(root, "sentinel.scene");
    CHECK(fs::write_file(sentinel, "untouched"));
    const Scene *initial = &editor.scene();
    editor.command("collaboration create Recovery board");
    const bool landed = collab_wait([&] {
      editor.step_frame_headless();
      return &editor.scene() != initial;
    });
    CHECK(landed);
    if (landed) {
      editor.scene().create("Keep this draft");
      editor.mark_changed_for_test("Add draft object");
      editor.request_close_for_test();
      CHECK(fs::find_files(fs::join(root, ".blendity-collaboration/recovery"), ".scene", 0).size() == 1);
      std::string bytes;
      CHECK(fs::read_file(sentinel, bytes) && bytes == "untouched");
    }
    set_asset_root(previous_asset_root);
  });
  test("Collaboration: editor workers open and update the same scene through a configured peer transport", [] {
    if (!PeerTransport::available()) return;
    const auto root = std::filesystem::u8path(test_dir()) / ("work-" + new_collaboration_id());
    EditorCollaboration host(root / "host"), guest(root / "guest");
    auto scene = std::make_unique<Scene>();
    scene->name = "Whiteboard";
    const uint64_t left = scene->create("Left")->id;
    const uint64_t right = scene->create("Right")->id;
    CHECK(host.enqueue({Action::Create, {"Shared Room"}, std::move(scene)}));
    if (!collab_wait([&] { return host.view().scenes.size() == 1; })) {
      CHECK(false);
      return;
    }
    CHECK(host.enqueue({Action::Offer, {}, {}}));
    if (!collab_wait([&] { return !host.view().invite.empty(); })) {
      CHECK(false);
      return;
    }
    auto invite = host.view();
    CHECK(guest.enqueue({Action::Join, {invite.invite, invite.digest}, {}}));
    if (!collab_wait([&] { return !guest.view().invite.empty(); })) {
      CHECK(false);
      return;
    }
    auto answer = guest.view();
    CHECK(host.enqueue({Action::Approve, {answer.invite, answer.digest}, {}}));
    CHECK(collab_wait([&] { return guest.view().scenes.size() == 1 && guest.view().project == "Shared Room"; }));
    auto received = guest.take_scene();
    CHECK(received.scene && received.base && received.scene->name == "Whiteboard");
    auto original = host.take_scene();
    CHECK(original.scene && original.base);
    if (!original.scene || !original.base || !received.scene || !received.base) return;
    auto *left_object = original.scene->find(left);
    auto *right_object = received.scene->find(right);
    CHECK(left_object && right_object);
    if (!left_object || !right_object) return;
    auto later_local = original.scene->clone();
    later_local->find(left)->set_local_position({8, 0, 0});
    left_object->set_local_position({4, 0, 0});
    CHECK(host.enqueue({Action::Capture, {original.base->scene}, std::move(original.scene), original.base, 1}));
    CHECK(collab_wait([&] { return host.view().capture_serial == 1 && host.view().capture_ok; }));
    const auto acknowledged = host.view().capture_base;
    CHECK(acknowledged != nullptr);
    if (!acknowledged) return;
    CHECK(host.enqueue({Action::Capture, {acknowledged->scene}, std::move(later_local), acknowledged, 3}));
    CHECK(collab_wait([&] { return host.view().capture_serial == 3 && host.view().capture_ok; }));
    CHECK(collab_wait([&] { return host.view().head == guest.view().head; }));
    right_object->set_local_position({0, 7, 0});
    CHECK(guest.enqueue({Action::Capture, {received.base->scene}, std::move(received.scene), received.base, 2}));
    CHECK(collab_wait([&] { return guest.view().capture_serial == 2 && guest.view().capture_ok; }));
    auto final = guest.take_scene();
    CHECK(final.scene && final.scene->find(left) && final.scene->find(right));
    if (!final.scene || !final.scene->find(left) || !final.scene->find(right)) return;
    CHECK(final.scene->find(left)->local().position.x == 8);
    CHECK(final.scene->find(right)->local().position.y == 7);
    const std::string old_note_base = guest.view().head;
    CHECK(guest.enqueue({Action::Note, {"", "Guest notes", guest.view().head}, {}}));
    CHECK(collab_wait([&] { return host.view().project_note == "Guest notes"; }));
    CHECK(collab_wait([&] { return guest.view().project_note == "Guest notes" && host.view().head == guest.view().head; }));
    CHECK(host.enqueue({Action::Note, {"", "Stale notes", old_note_base}, {}}));
    CHECK(collab_wait([&] { return host.view().status.find("Note changed elsewhere") != std::string::npos; }));
    CHECK(host.view().project_note == "Guest notes");
    const std::string payload(2 * 1024 * 1024, '\0');
    const auto source = (root / "shared.bin").u8string();
    const auto copy = (root / "download.bin").u8string();
    CHECK(fs::write_file(source, payload));
    CHECK(host.enqueue({Action::Attachment, {source}, {}}));
    CHECK(collab_wait([&] { return guest.view().attachments.size() == 1; }));
    const auto attachments = guest.view().attachments;
    if (!attachments.empty()) {
      CHECK(guest.enqueue({Action::SaveAttachment, {attachments.begin()->first, copy}, {}}));
      CHECK(collab_wait([&] { return guest.view().status == "Attachment saved"; }));
      std::string bytes;
      CHECK(fs::read_file(copy, bytes) && bytes == payload);
    }
    CHECK(guest.enqueue({Action::Offline, {}, {}}));
    CHECK(collab_wait([&] { return guest.view().role == "Offline"; }));
    CHECK(guest.view().project_note == "Guest notes");
  });
}

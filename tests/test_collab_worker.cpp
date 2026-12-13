// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_project.h"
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
  test("Collaboration: editor workers open and update the same scene through a configured peer transport", [] {
    if (!PeerTransport::available()) return;
    const auto root = std::filesystem::u8path(test_dir()) / ("work-" + new_collaboration_id());
    EditorCollaboration host(root / "host"), guest(root / "guest");
    auto scene = std::make_unique<Scene>();
    scene->name = "Whiteboard";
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
    CHECK(received && received->name == "Whiteboard");
    CHECK(guest.enqueue({Action::Note, {"", "Guest notes"}, {}}));
    CHECK(collab_wait([&] { return host.view().project_note == "Guest notes"; }));
    CHECK(collab_wait([&] { return guest.view().project_note == "Guest notes" && host.view().head == guest.view().head; }));
    CHECK(guest.enqueue({Action::Offline, {}, {}}));
    CHECK(collab_wait([&] { return guest.view().role == "Offline"; }));
    CHECK(guest.view().project_note == "Guest notes");
  });
}

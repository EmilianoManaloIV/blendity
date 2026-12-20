// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/core/collab_project.h"
#include "../src/core/collab_admission.h"
#include "../src/core/net.h"
#include "../src/core/collab_wire.h"
#include "../src/core/collab_transport.h"
#include "../src/editor/editor_collaboration.h"

namespace {

bool collab_wait(const std::function<bool()> &condition,
                 std::chrono::seconds timeout = std::chrono::seconds(10)) {
  const auto end = std::chrono::steady_clock::now() + timeout;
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
  test("Collaboration: a public mailbox association defaults to View", [] {
    HostAdmission room;
    const auto now = HostAdmission::Clock::now();
    CHECK(room.start(AccessMode::Public, 4));
    const std::string offer(64, 'c'), answer(64, 'd');
    AdmissionRole role = AdmissionRole::Editor;
    std::string response;
    CHECK(!room.authenticate(std::string(64, 'x'), offer, answer, now, response, role));
    CHECK(room.authenticate("", offer, answer, now, response, role));
    CHECK(role == AdmissionRole::Viewer);
    CHECK(proof_matches(response, admission_proof(room.session(), room.session(), offer, answer, true)));
    CHECK(!proof_matches(response, admission_proof(room.session(), room.session(), answer, offer, true)));
  });
  test("Collaboration: a passcode room can issue a private editor invitation", [] {
    HostAdmission room;
    const auto now = HostAdmission::Clock::now();
    CHECK(room.start(AccessMode::Passcode, 4));
    const auto invite = room.issue_invite(now);
    const std::string offer(64, '1'), answer(64, '2');
    AdmissionRole role = AdmissionRole::Viewer;
    std::string response;
    CHECK(valid_join_code(invite) && invite != room.passcode());
    const auto editor_proof = admission_proof(invite, room.session(), offer, answer, false);
    CHECK(room.authenticate(editor_proof, offer, answer, now, response, role));
    CHECK(role == AdmissionRole::Editor);
    CHECK(!room.authenticate(editor_proof, offer, answer, now, response, role));
    const auto viewer_proof = admission_proof(room.passcode(), room.session(), offer, answer, false);
    CHECK(room.authenticate(viewer_proof, offer, answer, now, response, role));
    CHECK(role == AdmissionRole::Viewer);
  });
  test("Collaboration: editors use a public HTTPS room to establish a filtered peer link", [] {
    const char *origin = std::getenv("BLENDITY_TEST_RENDEZVOUS_ORIGIN");
    if (!origin) return;
    const bool rtc = PeerTransport::available();
    CHECK(rtc);
    if (!rtc) return;
    unsigned short port = 0;
    {
      LanSignaling probe;
      if (probe.open(false)) port = probe.port();
    }
    CHECK(port != 0);
    if (!port) return;
    const auto root = std::filesystem::u8path(test_dir()) / ("public-" + new_collaboration_id());
    EditorCollaboration host(root / "host"), guest(root / "guest");
    auto scene = std::make_unique<Scene>();
    scene->create("Public display object");
    CHECK(host.enqueue({Action::Create, {"Public review"}, std::move(scene)}));
    CHECK(host.enqueue({Action::StartHosting, {"2", std::to_string(port), "", "", origin, "public"}, {}}));
    const bool hosted = collab_wait([&] { return host.view().status == "Internet join links are ready"; });
    CHECK(hosted);
    if (!hosted) return;
    CHECK(host.enqueue({Action::IssueSessionInvite, {}, {}}));
    CHECK(collab_wait([&] { return !host.view().session_link.empty(); }));
    const auto view = host.view();
    CHECK(view.session_link.find(":public:") != std::string::npos && view.session_passcode.empty());
    CHECK(guest.enqueue({Action::JoinHosted, {view.session_link, "", ""}, {}}));
    const bool landed = collab_wait([&] {
      const auto remote = guest.view();
      return remote.project == "Public review" && remote.restricted_copy && remote.object_ids.size() == 1;
    });
    CHECK(landed);
    if (!landed) return;
    CHECK(host.view().peers == 1 && guest.view().head != host.view().head);
  });
  test("Collaboration: passcode guests receive only the permitted view", [] {
    if (!PeerTransport::available()) return;
    unsigned short port = 0;
    {
      LanSignaling probe;
      if (probe.open(false)) port = probe.port();
    }
    CHECK(port != 0);
    if (!port) return;
    const auto root = std::filesystem::u8path(test_dir()) / ("passcode-" + new_collaboration_id());
    EditorCollaboration host(root / "host");
    auto scene = std::make_unique<Scene>();
    scene->name = "Review scene";
    const auto visible_id = scene->create("Visible prop")->id;
    const auto hidden_id = scene->create("Internal prop")->id;
    CHECK(host.enqueue({Action::Create, {"Review room"}, std::move(scene)}));
    CHECK(host.enqueue({Action::StartHosting, {"2", std::to_string(port), "", "", "", "passcode"}, {}}));
    std::string hidden_key, visible_key;
    const bool host_ready = collab_wait([&] {
      const auto view = host.view();
      for (const auto &[key, id] : view.object_ids) {
        if (id == hidden_id) hidden_key = key;
        if (id == visible_id) visible_key = key;
      }
      return view.hosting && !hidden_key.empty() && !visible_key.empty() && !view.session_passcode.empty();
    });
    CHECK(host_ready);
    if (!host_ready) return;

    CHECK(host.enqueue({Action::Permission, {"role", "viewer", "object", hidden_key, "0"}, {}}));
    CHECK(host.enqueue({Action::Permission, {"role", "viewer", "object", visible_key, "3"}, {}}));
    CHECK(host.enqueue({Action::IssueSessionInvite, {}, {}}));
    CHECK(collab_wait([&] { return !host.view().session_link.empty(); }));
    const auto hosted = host.view();
    CHECK(hosted.session_link.find(":passcode:") != std::string::npos);
    CHECK(hosted.session_link.find(hosted.session_passcode) == std::string::npos);
    CHECK(hosted.permissions.size() == 2);

    auto wrong = hosted.session_passcode;
    wrong.front() = wrong.front() == '0' ? '1' : '0';
    EditorCollaboration rejected(root / "reject");
    CHECK(rejected.enqueue({Action::JoinHosted, {hosted.session_link, "127.0.0.1", "", wrong}, {}}));
    CHECK(collab_wait([&] {
      return rejected.view().status == "Session join could not be verified" && host.view().pending_joins == 0;
    }));
    CHECK(rejected.view().head.empty() && host.view().peers == 0);

    {
      EditorCollaboration guest(root / "guest");
      auto original_scene = std::make_unique<Scene>();
      original_scene->create("Keep this local scene");
      CHECK(guest.enqueue({Action::Create, {"Original copy"}, std::move(original_scene)}));
      CHECK(collab_wait([&] { return guest.view().project == "Original copy"; }));
      const auto original = guest.take_scene();
      CHECK(original.base != nullptr);
      if (!original.base) return;
      CHECK(guest.enqueue({Action::JoinHosted, {hosted.session_link, "127.0.0.1", "", hosted.session_passcode}, {}}));
      const bool ready = collab_wait([&] {
        const auto view = guest.view();
        return view.peers == 1 && view.object_ids.size() == 1 && view.restricted_copy;
      });
      CHECK(ready);
      if (!ready) return;
      const auto copy = guest.view();
      CHECK(copy.project == "Review room" && !copy.board_can_edit && copy.head != host.view().head);
      auto landing = guest.take_scene();
      CHECK(landing.scene && landing.base && landing.scene->object_count() == 1);
      if (!landing.scene || !landing.base || !copy.object_ids.count(visible_key)) return;
      auto *prop = landing.scene->find(copy.object_ids.at(visible_key));
      CHECK(prop != nullptr);
      if (!prop) return;
      auto stale_base = std::make_shared<SceneBase>(*landing.base);
      stale_base->project = original.base->project;
      auto stale_scene = landing.scene->clone();
      stale_scene->find(prop->id)->set_local_position({97, 0, 0});
      CHECK(guest.enqueue({Action::Capture, {stale_base->scene}, std::move(stale_scene), stale_base, 6}));
      CHECK(collab_wait([&] { return guest.view().capture_serial == 6 && !guest.view().capture_ok; }));
      prop->set_local_position({3, 0, 0});
      CHECK(guest.enqueue({Action::Capture, {landing.base->scene}, std::move(landing.scene), landing.base, 7}));
      const bool captured = collab_wait([&] { return guest.view().capture_serial == 7 && guest.view().capture_ok; });
      if (!captured) {
        const auto guest_state = guest.view();
        std::printf("Scoped capture serial %llu, busy %d, guest status %s, host status %s\n",
                    static_cast<unsigned long long>(guest_state.capture_serial), guest_state.busy,
                    guest_state.status.c_str(), host.view().status.c_str());
      }
      CHECK(captured);
      auto changed = host.take_scene();
      CHECK(changed.scene && changed.scene->find(visible_id) &&
            changed.scene->find(visible_id)->local().position.x == 3 && changed.scene->find(hidden_id));
      CHECK(guest.enqueue({Action::Note, {"", "Guest must not write", copy.head}, {}}));
      CHECK(collab_wait([&] { return guest.view().status == "This shared copy has View access"; }));
      CHECK(host.view().project_note.empty());
    }
    CHECK(collab_wait([&] { return host.view().peers == 0; }));
    CHECK(host.enqueue({Action::Permission, {"role", "viewer", "object", visible_key, "2"}, {}}));
    CHECK(collab_wait([&] {
      const auto rules = host.view().permissions;
      return std::any_of(rules.begin(), rules.end(), [](const auto &rule) { return rule.second == "2"; });
    }));
    EditorCollaboration reopened(root / "guest");
    CHECK(reopened.enqueue({Action::Open, {}, {}}));
    CHECK(collab_wait([&] { return reopened.view().project == "Review room" && reopened.view().restricted_copy; }));
    const auto earlier_head = reopened.view().head;
    CHECK(!earlier_head.empty());
    CHECK(reopened.enqueue({Action::JoinHosted, {hosted.session_link, "127.0.0.1", "", hosted.session_passcode}, {}}));
    // This crosses native ICE negotiation and a durable import into a new
    // filtered store. The editor gives the join itself one minute.
    const bool reconnected = collab_wait([&] {
      const auto view = reopened.view();
      return view.peers == 1 && view.object_ids.size() == 1 && !view.head.empty() && view.head != earlier_head;
    }, std::chrono::seconds(65));
    if (!reconnected) {
      const auto guest_state = reopened.view();
      const auto host_state = host.view();
      std::printf("Permission reconnect guest status %s, peers %zu, objects %zu, fresh head %d; "
                  "host status %s, peers %zu, pending joins %zu\n",
                  guest_state.status.c_str(), guest_state.peers, guest_state.object_ids.size(),
                  !guest_state.head.empty() && guest_state.head != earlier_head,
                  host_state.status.c_str(), host_state.peers, host_state.pending_joins);
    }
    CHECK(reconnected);
    if (!reconnected) return;
    auto filtered = reopened.take_scene();
    const auto displayed = reopened.view().object_ids;
    if (filtered.scene && filtered.base && displayed.count(visible_key)) {
      auto *prop = filtered.scene->find(displayed.at(visible_key));
      CHECK(prop && prop->local().position.x == 3);
      if (prop) {
        prop->set_local_position({99, 0, 0});
        CHECK(reopened.enqueue({Action::Capture, {filtered.base->scene}, std::move(filtered.scene), filtered.base, 8}));
        CHECK(collab_wait([&] { return reopened.view().capture_serial == 8 && !reopened.view().capture_ok; }));
      }
    }
    else CHECK(false);
    CHECK(reopened.enqueue({Action::Offline, {}, {}}));
    CHECK(collab_wait([&] { return reopened.view().role == "Offline"; }));
    CHECK(reopened.enqueue({Action::Open, {"original"}, {}}));
    CHECK(collab_wait([&] { return reopened.view().project == "Original copy" && !reopened.view().restricted_copy; }));
  });
  test("Collaboration: a surviving voter takes over with the committed host settings", [] {
    if (!PeerTransport::available()) return;
    const auto root = std::filesystem::u8path(test_dir()) / ("voters-" + new_collaboration_id());
    std::unique_ptr<EditorCollaboration> devices[] = {
        std::make_unique<EditorCollaboration>(root / "first"),
        std::make_unique<EditorCollaboration>(root / "backup"),
        std::make_unique<EditorCollaboration>(root / "witness")};
    auto &first = devices[0];
    auto &backup = *devices[1];
    auto &witness = *devices[2];
    const auto command = [](EditorCollaboration &device, std::vector<std::string> args) {
      return device.enqueue({Action::Authority, std::move(args), {}});
    };
    const auto report = [&](const char *stage) {
      for (int i = 0; i < 3; ++i) {
        if (!devices[i]) continue;
        const auto view = devices[i]->view();
        std::printf("Trusted voter %c at %s: enrolled=%d host=%d head=%s status=%s\n", 'A' + i,
                    stage, int(view.authority_enrolled), int(view.authority_host), view.head.c_str(), view.status.c_str());
      }
    };
    const auto fingerprint = [&](EditorCollaboration &device) {
      constexpr char prefix[] = "Device fingerprint ";
      if (!command(device, {"authority-id"}) || !collab_wait([&] {
            return device.view().status.compare(0, sizeof(prefix) - 1, prefix) == 0;
          })) return std::string();
      return device.view().status.substr(sizeof(prefix) - 1);
    };
    const auto a_id = fingerprint(*first), b_id = fingerprint(backup), c_id = fingerprint(witness);
    CHECK(valid_digest(a_id) && valid_digest(b_id) && valid_digest(c_id));
    if (!valid_digest(a_id) || !valid_digest(b_id) || !valid_digest(c_id)) { report("device identity"); return; }
    auto scene = std::make_unique<Scene>();
    scene->create("Shared rig stand-in");
    CHECK(first->enqueue({Action::Create, {"Majority room"}, std::move(scene)}));
    CHECK(collab_wait([&] { return first->view().scenes.size() == 1; }));
    CHECK(command(*first, {"authority-create", b_id, c_id}));
    const bool enrolled = collab_wait([&] { return first->view().authority_enrolled; });
    CHECK(enrolled);
    if (!enrolled) {
      report("roster enrollment");
      return;
    }
    const auto setup = (root / "trusted.blendity").u8string();
    CHECK(command(*first, {"authority-export", setup}));
    std::string bytes;
    const bool exported = collab_wait([&] { return first->view().authority_export_file == setup; });
    CHECK(exported && fs::read_file(setup, bytes));
    if (!exported || bytes.empty()) { report("roster export"); return; }
    const auto digest = first->view().authority_export_digest;
    CHECK(digest == net::sha256(bytes));
    CHECK(command(backup, {"authority-load", setup, digest}));
    auto unrelated = std::make_unique<Scene>();
    unrelated->create("No new root");
    CHECK(backup.enqueue({Action::Create, {"Must not create"}, std::move(unrelated)}));
    CHECK(collab_wait([&] { return backup.view().authority_enrolled && backup.view().project == "Majority room"; }));
    CHECK(backup.view().project != "Must not create");
    CHECK(command(witness, {"authority-load", setup, digest}));
    const bool witness_loaded = collab_wait([&] {
      return witness.view().authority_enrolled && witness.view().project == "Majority room";
    });
    CHECK(witness_loaded);
    if (!witness_loaded) {
      report("backup enrollment");
      return;
    }

    const auto link = [&](EditorCollaboration &left, const std::string &left_id,
                          EditorCollaboration &right, const std::string &right_id, const std::string &name) {
      const auto path = root / name;
      const auto offer = (path.u8string() + "-offer"), answer = (path.u8string() + "-answer");
      if (!command(left, {"voter-offer", right_id})) return false;
      const auto export_invite = [&](EditorCollaboration &device, const std::string &who, const std::string &file,
                                     std::string &description) {
        for (int step = 0; step < 100; ++step) {
          if (device.view().authority_export_file == file)
            return fs::read_file(file, description) && !description.empty();
          command(device, {"voter-export", who, file});
          std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
        return false;
      };
      std::string offer_bytes, answer_bytes;
      return export_invite(left, right_id, offer, offer_bytes) &&
             command(right, {"voter-join", left_id, offer, PeerTransport::invite_digest(offer_bytes)}) &&
             export_invite(right, left_id, answer, answer_bytes) &&
             command(left, {"voter-approve", right_id, answer, PeerTransport::invite_digest(answer_bytes)});
    };
    const auto elected = [&] {
      int winner = -1;
      bool unique = collab_wait([&] {
        winner = -1;
        for (int i = 0; i < 3; ++i) {
          if (!devices[i] || !devices[i]->view().authority_host) continue;
          if (winner >= 0) return false;
          winner = i;
        }
        return winner >= 0;
      });
      return unique ? winner : -1;
    };
    const bool backup_link = link(backup, b_id, witness, c_id, "backup-witness");
    CHECK(backup_link);
    if (!backup_link) { report("backup voter signaling"); return; }
    // Signaling finishes before the authenticated channel opens. Observe both
    // ends before starting the election deadline, just as for the full mesh.
    auto next_pair_status = std::chrono::steady_clock::now();
    const bool pair_ready = collab_wait([&] {
      if (backup.view().status.find("1 connected backup devices.") == 0 &&
          witness.view().status.find("1 connected backup devices.") == 0) return true;
      auto now = std::chrono::steady_clock::now();
      if (now >= next_pair_status) {
        command(backup, {"voter-status"});
        command(witness, {"voter-status"});
        next_pair_status = now + std::chrono::milliseconds(250);
      }
      return false;
    });
    CHECK(pair_ready);
    if (!pair_ready) { report("authenticated backup pair"); return; }
    const int pair_host = elected();
    CHECK(pair_host == 1 || pair_host == 2);
    if (pair_host != 1 && pair_host != 2) { report("backup quorum election"); return; }

    const bool links = link(*first, a_id, backup, b_id, "first-backup") &&
                       link(*first, a_id, witness, c_id, "first-witness");
    CHECK(links);
    if (!links) {
      report("voter signaling");
      return;
    }

    // The approve command is asynchronous. Require the full authenticated mesh,
    // including the edge that must carry quorum after the elected worker exits.
    auto next_status = std::chrono::steady_clock::now();
    const bool mesh_ready = collab_wait([&] {
      bool ready = true;
      for (auto &device : devices)
        if (device->view().status.find("2 connected backup devices.") != 0) ready = false;
      auto now = std::chrono::steady_clock::now();
      if (!ready && now >= next_status) {
        for (auto &device : devices) command(*device, {"voter-status"});
        next_status = now + std::chrono::milliseconds(250);
      }
      return ready;
    });
    CHECK(mesh_ready);
    if (!mesh_ready) { report("authenticated mesh"); return; }

    const auto bind = [&] {
      LanSignaling lan;
      return lan.open(false) ? lan.port() : 0;
    };
    const int first_host = elected();
    CHECK(first_host >= 0);
    if (first_host < 0) { report("initial election"); return; }
    auto &publisher = *devices[first_host];
    const auto port = bind();
    CHECK(port != 0);
    if (!port) return;
    CHECK(publisher.enqueue({Action::StartHosting, {"4", std::to_string(port)}, {}}));
    CHECK(collab_wait([&] { return publisher.view().hosting; }));
    CHECK(publisher.enqueue({Action::SessionLimit, {"6"}, {}}));
    CHECK(collab_wait([&] { return publisher.view().seats == 6; }));
    const auto message = std::string("Vote accepted project note");
    CHECK(publisher.enqueue({Action::Note, {"", message, publisher.view().head}, {}}));
    const bool replicated = collab_wait([&] {
      const auto head = publisher.view().head;
      for (auto &device : devices) {
        const auto view = device->view();
        if (view.project_note != message || view.head != head) return false;
      }
      return true;
    });
    CHECK(replicated);
    if (!replicated) { report("majority note replication"); return; }
    const auto head = publisher.view().head;
    devices[first_host].reset();
    const int backup_host = elected();
    CHECK(backup_host >= 0);
    if (backup_host < 0) { report("successor election"); return; }
    auto &successor = *devices[backup_host];
    const auto new_port = bind();
    CHECK(new_port != 0);
    if (!new_port) return;
    CHECK(successor.enqueue({Action::StartHosting, {"4", std::to_string(new_port)}, {}}));
    CHECK(collab_wait([&] { return successor.view().hosting && successor.view().seats == 6; }));
    CHECK(successor.view().head == head && successor.view().project_note == message);
    EditorCollaboration guest(root / "ordinary-guest");
    CHECK(successor.enqueue({Action::IssueSessionInvite, {}, {}}));
    CHECK(collab_wait([&] { return !successor.view().session_link.empty(); }));
    CHECK(guest.enqueue({Action::JoinHosted, {successor.view().session_link, "127.0.0.1"}, {}}));
    CHECK(collab_wait([&] {
      const auto view = guest.view();
      return view.project == "Majority room" && view.peers == 1 && view.restricted_copy && view.head != head;
    }));
    CHECK(successor.enqueue({Action::Note, {"", "Successor host published", head}, {}}));
    CHECK(collab_wait([&] {
      for (auto &device : devices)
        if (device && device->view().project_note != "Successor host published") return false;
      return true;
    }));
    CHECK(guest.view().project_note.empty());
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
    const auto card = new_collaboration_id();
    CHECK(host.enqueue({Action::Board, {"create", card, "title", "Review lighting", host.view().head}, {}}));
    const bool card_received = collab_wait([&] {
      const auto view = guest.view();
      return view.board.size() == 1 && view.board.front().id == card && view.board.front().title == "Review lighting";
    });
    CHECK(card_received);
    if (card_received) {
      CHECK(guest.enqueue({Action::Board, {"set", card, "column", "in-progress", guest.view().head}, {}}));
      CHECK(collab_wait([&] {
        const auto canonical = host.view();
        const auto remote = guest.view();
        return canonical.head == remote.head && canonical.board.size() == 1 && remote.board.size() == 1 &&
               canonical.board.front().column == "in-progress" && remote.board.front().column == "in-progress";
      }));
    }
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

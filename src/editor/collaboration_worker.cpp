// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor_collaboration.h"
#include "collab_authority_session.h"
#include "../core/collab_admission.h"
#include "../core/collab_access.h"
#include "../core/collab_identity.h"

#include "../core/collab_peers.h"
#include "../core/collab_rendezvous.h"
#include "../core/collab_projection.h"
#include "../core/collab_transport.h"
#include "../core/core.h"
#include "../core/net.h"
#include "../scene/collab_scene.h"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <set>

namespace bl::collab {
namespace {

constexpr size_t attachment_limit = 8 * 1024 * 1024;
constexpr size_t note_limit = 256 * 1024;
constexpr unsigned frame_window = 8;
constexpr std::string_view join_prefix = "blendity:join:";
constexpr std::string_view lan_session_prefix = "BL0736";
constexpr auto join_timeout = std::chrono::seconds(60);

std::string identity_seed(std::string_view code) {
  if (!valid_join_code(code)) return {};
  std::string bytes(32, '\0');
  for (size_t i = 0; i < bytes.size(); ++i) {
    const auto nibble = [](char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    bytes[i] = static_cast<char>((nibble(code[i * 2]) << 4) | nibble(code[i * 2 + 1]));
  }
  return bytes;
}

std::string identity_transcript(const std::string &session, const std::string &offer, const std::string &answer) {
  return "Blendity collaboration guest identity v1:" + session + offer + answer;
}

std::string pack_authority_records(RecordMap records) {
  Revision packet;
  packet.records = std::move(records);
  packet.id = revision_id({}, packet.records);
  std::string wire;
  if (!packet.id.empty()) encode_revision(packet, wire);
  return wire;
}

std::string root_revision(const Store &store, std::string head) {
  std::string error;
  for (size_t i = 0; i < 16384 && !head.empty(); ++i) {
    std::vector<std::string> parents;
    if (!store.read_parents(head, parents, error)) break;
    if (parents.empty()) return head;
    head = std::move(parents.front());
  }
  return {};
}

std::string encode_setup(const AuthorityRoster &roster, const std::string &genesis, const std::string &bundle) {
  RecordMap records{{"format", "blendity-voters-v1"}, {"session", roster.session}, {"project", roster.project},
                    {"root", roster.root}, {"genesis", genesis}, {"bundle", bundle}};
  for (size_t i = 0; i < roster.voters.size(); ++i)
    records["voters/" + std::to_string(i)] = roster.voters[i];
  return pack_authority_records(std::move(records));
}

bool decode_setup(const std::string &bytes, AuthorityRoster &roster, std::string &genesis, std::string &bundle) {
  Revision packet;
  if (!decode_revision(bytes, packet) || !packet.parents.empty() ||
      record_value(packet.records, "format") != std::string("blendity-voters-v1")) return false;
  roster.session = record_value(packet.records, "session").value_or("");
  roster.project = record_value(packet.records, "project").value_or("");
  roster.root = record_value(packet.records, "root").value_or("");
  genesis = record_value(packet.records, "genesis").value_or("");
  bundle = record_value(packet.records, "bundle").value_or("");
  if (!collaboration_id(roster.session) || !collaboration_id(roster.project) || !valid_digest(roster.root) ||
      !valid_digest(genesis) || bundle.empty()) return false;
  for (size_t i = 0; i < 8; ++i) {
    auto voter = record_value(packet.records, "voters/" + std::to_string(i));
    if (!voter) break;
    if (!valid_digest(*voter) || !roster.pins.emplace(*voter, *voter).second) return false;
    roster.voters.push_back(std::move(*voter));
  }
  return roster.voters.size() >= 2 && packet.records.size() == 6 + roster.voters.size();
}



bool parse_number(std::string_view input, unsigned &result) {
  if (input.empty()) return false;
  const auto end = input.data() + input.size();
  const auto parsed = std::from_chars(input.data(), end, result);
  return parsed.ec == std::errc{} && parsed.ptr == end;
}

bool same_endpoint(const LanAddress &a, const LanAddress &b) {
  return a.port == b.port && a.ipv4 == b.ipv4;
}
constexpr const char *asset_prefix = "assets/files/";

bool portable_asset_name(const std::string &name) {
  if (!valid_record_key(name) || name.size() > 240) return false;
  const auto path = std::filesystem::u8path(name);
  static const std::set<std::string> extensions{
      ".png", ".jpg", ".jpeg", ".webp", ".bmp", ".exr", ".hdr", ".tga", ".tif", ".tiff", ".dds",
      ".glb", ".gltf", ".bin", ".obj", ".mtl", ".ply", ".splat", ".spz", ".mat", ".smat", ".tex"};
  const auto lower = [](std::string value) {
    for (char &c : value) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c + ('a' - 'A'));
    return value;
  };
  if (!extensions.count(lower(path.extension().u8string()))) return false;
  for (const auto &part : path) {
    const std::string word = lower(part.u8string());
    const std::string base = word.substr(0, word.find('.'));
    if (word.empty() || word.front() == '.' || word.back() == '.' ||
        base == "aux" || base == "prn" || base == "con" || base == "nul" ||
        (base.size() == 4 && (base.compare(0, 3, "com") == 0 || base.compare(0, 3, "lpt") == 0) &&
         base[3] >= '1' && base[3] <= '9')) return false;
  }
  return true;
}

std::optional<std::string> read_local_file(const std::filesystem::path &path, size_t limit) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec)) return {};
  const auto size = std::filesystem::file_size(path, ec);
  if (ec || size > limit) return {};
  std::ifstream in(path, std::ios::binary);
  std::string bytes(static_cast<size_t>(size), '\0');
  if (!in.read(bytes.data(), static_cast<std::streamsize>(bytes.size())) || in.peek() != std::char_traits<char>::eof()) return {};
  return bytes;
}

bool copy_new_file(const std::filesystem::path &target, const std::string &bytes) {
  std::error_code ec;
  const auto directory = target.parent_path() / (".blendity-export-" + new_collaboration_id());
  if (!std::filesystem::create_directory(directory, ec)) return false;
  const auto temporary = directory / "data";
  bool written = false;
  {
    std::ofstream file(temporary, std::ios::binary);
    file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    file.close();
    written = static_cast<bool>(file);
  }
  const bool copied = written && std::filesystem::copy_file(temporary, target, std::filesystem::copy_options::none, ec);
  std::filesystem::remove(temporary, ec);
  std::filesystem::remove(directory, ec);
  return copied;
}

std::string scene_prefix(const std::string &scene) { return "scenes/" + scene + "/"; }
std::string transform_access_key(const std::string &key, std::string_view component) {
  constexpr size_t scene_at = 7;
  constexpr size_t scene_size = 32;
  if (key.compare(0, scene_at, "scenes/") != 0) return {};
  const size_t object_at = scene_at + scene_size + component.size();
  if (key.size() != object_at + 36 || key.compare(scene_at + scene_size, component.size(), component) != 0)
    return {};
  const auto scene = key.substr(scene_at, scene_size);
  const auto object = key.substr(object_at);
  if (scene_access_path(scene, {object}).empty()) return {};
  return "access/transform/" + scene + "/" + object;
}

std::string note_key(const std::string &scene) {
  return scene.empty() ? "notes/project.md" : "notes/scene/" + scene + ".md";
}

std::map<std::string, std::string> under(const RecordMap &records, const std::string &prefix) {
  RecordMap result;
  for (auto it = records.lower_bound(prefix); it != records.end() && it->first.compare(0, prefix.size(), prefix) == 0; ++it)
    result.emplace(it->first.substr(prefix.size()), it->second);
  return result;
}

RecordMap scene_records(const RecordMap &records, const std::string &scene) {
  RecordMap result = under(records, scene_prefix(scene));
  result.erase("name");
  return result;
}

struct Connection {
  std::unique_ptr<PeerTransport> transport;
  bool incoming = false;
  std::string peer;
  PeerState state = PeerState::idle;
  unsigned unacknowledged = 0, acknowledgements = 0;
  bool protected_join = false, proof_sent = false;
  LanAddress signaling;
  HostAdmission::Clock::time_point expires{}, last_signal{};
  std::string offer_digest, answer_digest, reply;
  std::string principal, authority_ticket;
  bool transport_verified = false;
  bool proof_confirmed = false, viewer = false, projected_incoming = false, public_admission = false;
};

class Worker {
public:
  Worker(const std::filesystem::path &replica, const std::filesystem::path &identity)
      : session_(replica), access_store_(replica / "access"),
        identity_store_(identity.empty() ? replica / "identity" : identity),
        asset_root_(replica.parent_path() / "Assets"), authority_root_(replica / "authority") {}

  void process(EditorJob job);
  bool network();
  EditorView view();
  SceneLanding refresh();
  void close();

private:
  bool open(bool create);
  bool publish_scene(const std::string &scene, std::unique_ptr<Scene> snapshot, const SceneBase *base,
                     std::shared_ptr<const SceneBase> *captured_base = nullptr);
  void submit(Edit edit);
  void set(const std::string &key, std::optional<std::string> value);
  void attach(const std::string &file);
  void save_attachment(const std::string &id, const std::string &destination);
  void share_asset(const std::string &name);
  void install_assets();
  std::optional<std::filesystem::path> asset_path(const std::string &name, bool make_dirs) const;
  bool admit_asset(const std::string &relative);
  void choose_conflict(const std::vector<std::string> &args);
  TransportOptions transport_options(const std::string &servers);
  void start_lan_session(const std::string &limit, const std::string &port, const std::string &ice,
                         const std::string &advertised, const std::string &origin, const std::string &mode);
  void join_lan_session(const std::string &link, const std::string &address, const std::string &ice,
                        const std::string &passcode);
  bool handle_session_signal(const LanAddress &sender, std::string_view message);
  bool poll_rendezvous();
  void send_session_signal(Connection &connection, HostAdmission::Clock::time_point now);
  bool authenticate(Connection &connection, HostAdmission::Clock::time_point now, bool &ready);
  void set_permission(const std::vector<std::string> &args);
  bool apply_policy_record(const std::string &key, const Value &value);
  static bool read_policy(AccessPolicy &policy, const std::string &key, const Value &value);
  std::shared_ptr<const GuestFeed> scoped_feed(const std::string &principal, bool viewer, bool can_write);
  bool ensure_identity();
  std::unique_ptr<AuthoritySession> make_authority();
  bool bind_authority(std::unique_ptr<AuthoritySession> actor);
  bool authority_ready() const;
  void apply_session_limit(size_t limit);
  bool authority_step(HostAdmission::Clock::time_point now);
  void authority_command(const std::vector<std::string> &args);
  static bool decode_admin(const std::string &bytes, RecordMap &rules, unsigned &seats, std::string &error);
  void install_admin(RecordMap rules, unsigned seats);
  std::string admin_snapshot(const RecordMap &rules, size_t participants) const;


  PeerProject session_;
  Store access_store_, identity_store_;
  AccessPolicy policy_;
  RecordMap access_rules_;
  std::string identity_;
  std::filesystem::path asset_root_;
  LanSignaling lan_;
  HostAdmission admission_;
  std::string session_link_, hosted_ice_, join_session_, join_code_, join_ice_;
  std::string advertised_address_, rendezvous_origin_, rendezvous_room_;
  std::map<std::string, std::string> nearby_sessions_;
  std::unique_ptr<RendezvousPump> rendezvous_;
  bool join_via_rendezvous_ = false;
  LanAddress join_target_;
  HostAdmission::Clock::time_point join_expires_{}, join_retry_{};
  LanAddress lan_remote_;
  std::string lan_invite_, lan_sent_;
  bool lan_advertise_ = false;
  std::vector<Connection> connections_;
  std::map<std::string, collab_scene::Ids> ids_;
  RecordMap shown_;
  std::string scene_, shown_head_, status_;
  std::optional<Edit> last_edit_;
  std::map<std::string, Value> choices_;
  std::pair<std::string, std::string> conflict_heads_;
  uint64_t capture_serial_ = 0, pending_capture_ = 0;
  std::shared_ptr<const SceneBase> capture_base_, pending_capture_base_;
  bool capture_ok_ = false;
  bool opened_ = false, choose_ = false;
  bool restricted_copy_ = false;
  std::string shown_project_;
  std::filesystem::path authority_root_;
  std::unique_ptr<AuthoritySession> authority_;
  std::string device_fingerprint_, authority_export_file_, authority_export_digest_;
  std::vector<std::string> authority_nominees_;
  size_t authority_seats_ = 4;
  bool authority_applied_ = false;

};

bool Worker::open(bool create) {
  auto &project = session_.project();
  if (!opened_) {
    std::string error;
    const bool enrolled = AuthoritySession::configured(authority_root_);
    if (!session_.open(error, !enrolled) || !access_store_.open(error)) {
      status_ = error;
      return false;
    }
    if (!policy_.set_role_rule("project", "editor", AccessLevel::Write) ||
        !policy_.set_role_rule("project", "viewer", AccessLevel::View)) return false;
    if (!enrolled && !access_store_.head().empty()) {
      Revision stored;
      if (!access_store_.read_revision(access_store_.head(), stored, error)) {
        status_ = error;
        return false;
      }
      for (const auto &entry : stored.records) {
        if (apply_policy_record(entry.first, entry.second)) continue;
        status_ = "Could not read the shared project's permission rules";
        return false;
      }
      access_rules_ = std::move(stored.records);
    }
    restricted_copy_ = record_value(project.records(), "project/view-only") == std::string("1");
    if (enrolled) {
      auto actor = make_authority();
      if (!actor || restricted_copy_ || !actor->reopen(error) ||
          (!project.id().empty() && actor->roster().project != project.id()) ||
          !bind_authority(std::move(actor))) {
        status_ = error.empty() ? "The trusted hosting setup could not reopen" : error;
        return false;
      }
    }
    opened_ = true;
  }
  if (!create && project.id().empty()) status_ = "Open an existing copy, create a project, or join another peer.";
  else status_ = "Project copy open";
  return true;
}

bool Worker::ensure_identity() {
  if (!identity_.empty()) return true;
  std::string error;
  if (!identity_store_.open(error) || !identity_store_.read_draft(identity_, error)) return false;
  if (!identity_.empty()) return valid_join_code(identity_);
  auto next = random_join_code();
  if (next.empty() || !identity_store_.write_draft(next, {}, error)) return false;
  identity_ = std::move(next);
  return true;
}

std::unique_ptr<AuthoritySession> Worker::make_authority() {
  if (!ensure_identity()) return {};
  const auto seed = identity_seed(identity_);
  auto public_key = identity_public_key(seed);
  if (public_key.empty()) return {};
  const auto fingerprint = net::sha256(public_key);
  return std::make_unique<AuthoritySession>(authority_root_,
      AuthorityDevice{fingerprint, std::move(public_key),
                      [seed](const std::string &message) { return identity_sign(seed, message); }});
}

bool Worker::bind_authority(std::unique_ptr<AuthoritySession> actor) {
  if (!actor || !session_.defer_commits([this](const Revision &next, std::string &error) {
        return authority_ && authority_->stage_revision(next, error);
      })) return false;
  authority_ = std::move(actor);
  return true;
}

bool Worker::authority_ready() const {
  return !authority_ || (authority_applied_ && authority_->state() == AuthorityState::host);
}

std::string Worker::admin_snapshot(const RecordMap &rules, size_t participants) const {
  auto records = rules;
  records["admin/seats"] = std::to_string(participants);
  return pack_authority_records(std::move(records));
}

bool Worker::decode_admin(const std::string &bytes, RecordMap &rules, unsigned &seats, std::string &error) {
  Revision packet;
  if (!decode_revision(bytes, packet) || !packet.parents.empty() ||
      !parse_number(record_value(packet.records, "admin/seats").value_or(""), seats) || seats < 2 || seats > 8) {
    error = "Committed host settings are malformed";
    return false;
  }
  packet.records.erase("admin/seats");
  AccessPolicy verified;
  for (const auto &[key, level] : packet.records) {
    if (!read_policy(verified, key, level)) {
      error = "Committed permission rules are invalid";
      return false;
    }
  }
  rules = std::move(packet.records);
  return true;
}

void Worker::install_admin(RecordMap rules, unsigned seats) {
  // The enrolled actor's committed manifest is the durable source for these
  // settings. Ordinary local rules keep their separate store.
  if (rules != access_rules_) {
    for (auto &connection : connections_) {
      if (!connection.peer.empty()) session_.remove(connection.peer);
      connection.transport->close();
    }
    connections_.clear();
    for (const auto &[key, level] : access_rules_) apply_policy_record(key, {});
    for (const auto &[key, level] : rules) apply_policy_record(key, level);
    access_rules_ = std::move(rules);
  }
  authority_seats_ = seats;
  apply_session_limit(seats);
}

void Worker::apply_session_limit(size_t limit) {
  if (admission_.active()) admission_.set_limit(limit);
  session_.set_guest_limit(limit - 1);
  size_t used = 1 + std::count_if(connections_.begin(), connections_.end(), [](const Connection &connection) {
    return !connection.peer.empty();
  });
  for (auto &connection : connections_) {
    if (!connection.peer.empty()) continue;
    if (used >= limit) connection.expires = HostAdmission::Clock::now();
    else ++used;
  }
}

bool Worker::authority_step(HostAdmission::Clock::time_point now) {
  if (!authority_) return false;
  const auto millis = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
  authority_->tick(static_cast<uint64_t>(millis));
  const auto event = authority_->poll();
  if (event.kind == AuthorityEventKind::none) return false;
  if (event.kind == AuthorityEventKind::lost) {
    session_.abandon_deferred();
    close();
    status_ = "Hosting suspended until a trusted voter has a majority";
    return true;
  }
  std::string error;
  RecordMap rules;
  unsigned seats = 0;
  authority_applied_ = false;
  if (!decode_admin(event.manifest.administration, rules, seats, error) ||
      !authority_->restore(event, session_.project().store(), error) ||
      !session_.activate_committed(event.manifest.head, error, false)) {
    close();
    status_ = error.empty() ? "Could not activate the committed host state" : error;
    return true;
  }
  install_admin(std::move(rules), seats);
  if (!authority_->applied(event)) {
    close();
    status_ = "The committed host state could not be acknowledged";
    return true;
  }
  authority_applied_ = true;
  if (event.kind == AuthorityEventKind::activate) session_.announce_committed();
  authority_nominees_ = event.manifest.nominees;
  status_ = authority_ready() ? (admission_.active() ? "Trusted change published" :
                                "Trusted host ready. Start hosting to issue join links.") :
                                "Trusted backup synchronized";
  return true;
}

void Worker::authority_command(const std::vector<std::string> &args) {
  const auto arg = [&](size_t i) -> std::string { return i < args.size() ? args[i] : ""; };
  const auto operation = arg(0);
  if (restricted_copy_) {
    status_ = "A filtered view cannot become a trusted backup";
    return;
  }
  if (operation == "authority-id") {
    if (ensure_identity()) {
      device_fingerprint_ = net::sha256(identity_public_key(identity_seed(identity_)));
      status_ = "Device fingerprint " + device_fingerprint_;
    } else status_ = "Could not open the local collaboration identity";
    return;
  }
  std::string error;
  auto &project = session_.project();
  if (operation == "authority-create" || operation == "authority-load") {
    if (!PeerTransport::available()) {
      status_ = "This build cannot connect trusted voters";
      return;
    }
    if (authority_ || admission_.active() || !connections_.empty() || session_.role() != Role::Offline ||
        session_.editing() || session_.conflict()) {
      status_ = "Finish edits and disconnect before setting up trusted hosts";
      return;
    }
    auto actor = make_authority();
    if (!actor) { status_ = "Could not open the local collaboration identity"; return; }
    AuthorityRoster roster;
    std::string genesis, bundle;
    if (operation == "authority-create") {
      const auto self = net::sha256(identity_public_key(identity_seed(identity_)));
      roster = {new_collaboration_id(), project.id(), root_revision(project.store(), project.head()), {self}, {{self, self}}};
      for (size_t i = 1; i < args.size(); ++i) {
        if (!valid_digest(args[i]) || !roster.pins.emplace(args[i], args[i]).second) {
          status_ = "Enter distinct fingerprints from approved backup devices";
          return;
        }
        roster.voters.push_back(args[i]);
      }
      if (roster.root.empty() || roster.voters.size() < 2 || roster.voters.size() > 8) {
        status_ = "Open a full project and enroll one to seven distinct backups";
        return;
      }
      const TrustedManifest initial{project.head(), admin_snapshot(access_rules_, authority_seats_), roster.voters};
      if (!actor->provision_host(roster, project.store(), initial, genesis, bundle, error)) { status_ = error; return; }
    } else {
      const auto bytes = read_local_file(std::filesystem::u8path(arg(1)), 20u << 20);
      if (!bytes || !valid_digest(arg(2)) || net::sha256(*bytes) != arg(2) || !decode_setup(*bytes, roster, genesis, bundle) ||
          !project.id().empty()) {
        status_ = "Use an empty project folder and confirm the trusted setup digest independently";
        return;
      }
      if (!actor->provision_backup(roster, genesis, bundle, error)) { status_ = error; return; }
    }
    if (!bind_authority(std::move(actor))) { status_ = "Could not fence ordinary hosting"; return; }
    status_ = "Trusted roster saved. Connect the voting devices.";
    return;
  }
  if (!authority_) { status_ = "Open a trusted roster first"; return; }
  if (operation == "authority-export") {
    std::string genesis, bundle;
    if (!authority_->export_genesis(genesis, bundle, error)) { status_ = error; return; }
    const auto setup = encode_setup(authority_->roster(), genesis, bundle);
    if (setup.empty() || arg(1).empty() || !copy_new_file(std::filesystem::u8path(arg(1)), setup)) {
      status_ = "Choose an unused path for the trusted setup file";
      return;
    }
    authority_export_file_ = arg(1);
    authority_export_digest_ = net::sha256(setup);
    status_ = "Trusted setup digest " + authority_export_digest_;
  } else if (operation == "voter-offer") {
    status_ = authority_->offer(arg(1), transport_options(arg(2)), error) ? "Preparing a trusted offer" : error;
  } else if (operation == "voter-export") {
    const auto invite = authority_->local_invite(arg(1));
    if (invite.empty() || arg(2).empty() || !copy_new_file(std::filesystem::u8path(arg(2)), invite)) {
      status_ = "Wait for a trusted offer or answer, then choose an unused file";
      return;
    }
    authority_export_file_ = arg(2);
    authority_export_digest_ = PeerTransport::invite_digest(invite);
    status_ = "Trusted link digest " + authority_export_digest_;
  } else if (operation == "voter-join" || operation == "voter-approve") {
    const auto invite = read_local_file(std::filesystem::u8path(arg(2)), 32768);
    if (!invite) { status_ = "Choose a trusted offer or answer file"; return; }
    const bool ok = operation == "voter-join" ? authority_->join(arg(1), *invite, arg(3), transport_options(arg(4)), error) :
                                                authority_->approve_answer(arg(1), *invite, arg(3));
    status_ = ok ? "Connecting the trusted voter" : error.empty() ? "Trusted voter verification failed" : error;
  } else if (operation == "voter-disconnect") {
    authority_->disconnect(arg(1));
    status_ = "Trusted link disconnected";
  } else if (operation == "voter-transfer") {
    status_ = authority_->transfer(arg(1)) ? "Transferring host authority" : "The chosen backup cannot take over yet";
  } else if (operation == "voter-rank") {
    std::vector<std::string> order(args.begin() + 1, args.end());
    const std::set<std::string> distinct(order.begin(), order.end());
    if (!authority_ready() || order.empty() || distinct.size() != order.size() ||
        !std::all_of(order.begin(), order.end(), [&](const std::string &id) { return authority_->roster().pins.count(id); })) {
      status_ = "Rank distinct devices from the trusted voter list";
      return;
    }
    status_ = authority_->stage_administration(admin_snapshot(access_rules_, authority_seats_), order, error)
                ? "Waiting for voters to commit the successor order" : error;
  } else if (operation == "voter-status") {
    status_ = std::to_string(authority_->ready_peers().size()) + " connected backup devices. ";
    status_ += authority_ready() ? "This device has host authority." : "This device is waiting for host authority.";
  }
}

bool Worker::apply_policy_record(const std::string &key, const Value &value) {
  return read_policy(policy_, key, value);
}

bool Worker::read_policy(AccessPolicy &policy, const std::string &key, const Value &value) {
  const auto slash = key.find('/', 2);
  if (slash == key.npos || (key.compare(0, 2, "r/") != 0 && key.compare(0, 2, "p/") != 0)) return false;
  unsigned rank = 0;
  if (value && (!parse_number(*value, rank) || rank > static_cast<unsigned>(AccessLevel::Write))) return false;
  const auto level = value ? std::optional(static_cast<AccessLevel>(rank)) : std::nullopt;
  const std::string subject = key.substr(2, slash - 2);
  const std::string scope = key.substr(slash + 1);
  return key[0] == 'r' ? policy.set_role_rule(scope, subject, level) :
                         policy.set_named_rule(scope, subject, level);
}

void Worker::set_permission(const std::vector<std::string> &args) {
  if (!admission_.active() || !authority_ready() || args.size() != 5) return;
  const bool named = args[0] == "member";
  if (!named && args[0] != "role") return;
  const std::string &subject = args[1];
  if (named ? !valid_join_code(subject) : (subject != "viewer" && subject != "editor")) return;
  AccessPath path;
  if (args[2] == "project") path = {"project"};
  else if (args[2] == "folder") path = folder_access_path(args[3]);
  else if (args[2] == "scene" && session_.project().records().count(scene_prefix(scene_) + "name"))
    path = scene_access_path(scene_);
  else if (args[2] == "object") {
    const auto ids = ids_.find(scene_);
    if (ids != ids_.end() && ids->second.count(args[3])) path = scene_access_path(scene_, {args[3]});
  }
  if (path.empty()) return;
  const std::string key = (named ? "p/" : "r/") + subject + "/" + path.back();
  const Value level = args[4].empty() ? Value{} : Value{args[4]};
  auto records = access_rules_;
  if (level) {
    unsigned rank = 0;
    if (!parse_number(*level, rank) || rank > static_cast<unsigned>(AccessLevel::Write)) return;
    records[key] = *level;
  } else {
    if (!records.erase(key)) return;
  }
  Revision next;
  std::string error;
  if (authority_) {
    status_ = authority_->stage_administration(admin_snapshot(records, authority_seats_), authority_nominees_, error)
                ? "Waiting for voters to commit the permission change" : error;
    return;
  }
  if (!access_store_.commit(records, next, error)) {
    status_ = error;
    return;
  }
  access_rules_ = std::move(records);
  // A full-view connection cannot be made safe by changing rules mid-stream.
  // Close it before any next poll can send buffered canonical frames.
  for (auto &connection : connections_) {
    if (!connection.peer.empty()) session_.remove(connection.peer);
    connection.transport->close();
  }
  connections_.clear();
  if (!apply_policy_record(key, level)) {
    close();
    status_ = "Could not apply the permission rule";
    return;
  }
  status_ = "Permissions updated. Guests can reconnect with fresh links.";
}

std::shared_ptr<const GuestFeed> Worker::scoped_feed(const std::string &principal, bool viewer, bool can_write) {
  auto snapshot = std::make_shared<ReplicaProjection>();
  const auto binding = policy_.bind(principal, viewer ? "viewer" : "editor");
  auto feed = std::make_shared<GuestFeed>();
  feed->current = [this, binding] { return policy_.current(binding); };
  ProjectionCodecs codecs;
  codecs.offer_transforms = can_write;
  feed->refresh = [this, binding, snapshot, codecs](std::string &project, std::string &head) {
    std::string error;
    if (!snapshot->update(policy_, binding, session_.project().records(), codecs, error)) return false;
    head = snapshot->head(policy_, binding);
    const auto *revision = snapshot->find(policy_, binding, head);
    if (!revision) return false;
    project = record_value(revision->records, "project/id").value_or("");
    return collaboration_id(project);
  };
  feed->find = [this, binding, snapshot](const std::string &revision) {
    return snapshot->find(policy_, binding, revision);
  };
  if (can_write) {
    feed->lock = [this, binding, snapshot](const std::vector<std::string> &keys) {
      const auto head = snapshot->head(policy_, binding);
      const auto *revision = snapshot->find(policy_, binding, head);
      return revision && !keys.empty() && std::all_of(keys.begin(), keys.end(), [&](const std::string &key) {
        const auto permission = transform_access_key(key, "/scene/object/");
        return !permission.empty() && record_value(revision->records, permission) == std::string("1");
      });
    };
    feed->write = [this, binding, snapshot](const std::string &head, const Edit &edit, Edit &authorized) {
      std::string error;
      return snapshot->authorize_transforms(policy_, binding, session_.project().records(), head, edit, authorized, error);
    };
  }
  return feed;
}

void Worker::submit(Edit edit) {
  if (restricted_copy_) {
    status_ = "This shared copy has View access";
    return;
  }
  if (edit.changes.empty()) return;
  std::string error;
  if (session_.submit(edit, error)) {
    last_edit_ = std::move(edit);
    status_ = session_.editing() ? "Waiting for the host to commit the edit" : "Edit saved to this project copy";
  }
  else status_ = error;
}

void Worker::set(const std::string &key, std::optional<std::string> value) {
  auto before = record_value(session_.project().records(), key);
  if (before != value) submit({{{key, std::move(before), std::move(value)}}});
}

bool Worker::publish_scene(const std::string &scene, std::unique_ptr<Scene> snapshot, const SceneBase *visible,
                           std::shared_ptr<const SceneBase> *captured_base) {
  if (restricted_copy_ && (!visible || session_.role() != Role::Guest)) {
    status_ = "This shared copy has View access";
    return false;
  }
  if (!snapshot || !collaboration_id(scene) || session_.project().id().empty() || session_.editing()) {
    status_ = "The scene is waiting for a writable project copy";
    return false;
  }
  const std::string name = snapshot->name.empty() ? "Untitled" : snapshot->name;
  const auto &all = session_.project().records();
  const RecordMap empty;
  const RecordMap &base = visible ? visible->records : empty;
  RecordMap captured;
  std::string error;
  collab_scene::Ids mapping = visible ? visible->ids : collab_scene::Ids{};
  if (!collab_scene::encode(std::move(snapshot), base, mapping, captured, error)) {
    status_ = error;
    return false;
  }
  Scene verified;
  auto verified_ids = mapping;
  if (!collab_scene::apply_remote(captured, verified_ids, verified, error,
                                  [this](const std::string &path) { return admit_asset(path); })) {
    status_ = "Scene could not be shared: " + error;
    return false;
  }
  Edit edit = record_difference(base, captured);
  const std::string prefix = scene_prefix(scene);
  for (auto &change : edit.changes) change.key.insert(0, prefix);
  const Value old_name = visible ? Value{visible->name} : Value{};
  if (old_name != name) edit.changes.push_back({prefix + "name", old_name, name});
  edit.changes.erase(std::remove_if(edit.changes.begin(), edit.changes.end(), [&](const Change &change) {
    return record_value(all, change.key) == change.after;
  }), edit.changes.end());
  if (restricted_copy_ && std::any_of(edit.changes.begin(), edit.changes.end(), [&](const Change &change) {
        const auto permission = transform_access_key(change.key, "/scene/transform/");
        return permission.empty() || !change.before || !change.after ||
               record_value(all, permission) != std::string("1");
      })) {
    status_ = "Write access is required for every object transform in this edit";
    return false;
  }
  if (!edit.changes.empty() && !session_.submit(edit, error)) {
    status_ = error;
    return false;
  }
  if (captured_base)
    *captured_base = std::make_shared<SceneBase>(SceneBase{session_.project().id(), scene, name, restricted_copy_, std::move(captured), mapping});
  if (edit.changes.empty()) return true;
  last_edit_ = std::move(edit);
  ids_[scene] = std::move(mapping);
  if (!visible) scene_ = scene;
  status_ = session_.editing() ? "Waiting for the host to commit the scene" : "Scene published";
  return true;
}

TransportOptions Worker::transport_options(const std::string &servers) {
  TransportOptions options;
  if (!servers.empty()) options.ice_servers.push_back(servers);
  return options;
}

void Worker::attach(const std::string &file) {
  const auto path = std::filesystem::u8path(file);
  auto bytes = read_local_file(path, attachment_limit);
  if (!bytes) {
    status_ = "Choose a readable attachment no larger than 8 MiB";
    return;
  }
  const std::string id = new_collaboration_id();
  submit({{{"docs/files/" + id, {}, std::move(*bytes)}, {"docs/names/" + id, {}, path.filename().u8string()}}});
}

void Worker::save_attachment(const std::string &id, const std::string &destination) {
  if (!collaboration_id(id) || destination.empty()) return;
  const auto data = record_value(session_.project().records(), "docs/files/" + id);
  const bool copied = data && copy_new_file(std::filesystem::u8path(destination), *data);
  status_ = copied ? "Attachment saved" : "Could not save attachment. Existing files are kept.";
}

std::optional<std::filesystem::path> Worker::asset_path(const std::string &name, bool make_dirs) const {
  if (!portable_asset_name(name)) return {};
  std::error_code ec;
  std::filesystem::path parent = asset_root_;
  const auto directory = [&](const std::filesystem::path &path) {
    auto status = std::filesystem::symlink_status(path, ec);
    if (status.type() == std::filesystem::file_type::not_found && make_dirs) {
      ec.clear();
      if (!std::filesystem::create_directory(path, ec)) return false;
      status = std::filesystem::symlink_status(path, ec);
    }
    return !ec && std::filesystem::is_directory(status);
  };
  if (!directory(parent)) return {};
  const auto relative = std::filesystem::u8path(name);
  for (const auto &segment : relative.parent_path()) {
    parent /= segment;
    if (!directory(parent)) return {};
  }
  const auto target = parent / relative.filename();
  const auto status = std::filesystem::symlink_status(target, ec);
  if (std::filesystem::is_symlink(status) || std::filesystem::is_directory(status)) return {};
  return target;
}

bool Worker::admit_asset(const std::string &relative) {
  if (relative.compare(0, 7, "Assets/") != 0) return false;
  const std::string name = relative.substr(7);
  if (!portable_asset_name(name)) return false;
  auto extension = std::filesystem::u8path(name).extension().u8string();
  for (char &c : extension) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
  // Material and procedural assets can have dependencies outside the verified file.
  static const std::set<std::string> image_formats{
      ".png", ".jpg", ".jpeg", ".webp", ".bmp", ".exr", ".hdr", ".tga", ".tif", ".tiff", ".dds"};
  if (!image_formats.count(extension)) return false;
  const auto &records = session_.project().records();
  const auto approved = records.find(asset_prefix + name);
  if (approved == records.end()) return false;
  const auto path = asset_path(name, false);
  if (!path) return false;
  const auto bytes = read_local_file(*path, attachment_limit);
  return bytes && *bytes == approved->second;
}

void Worker::share_asset(const std::string &name) {
  const auto path = asset_path(name, false);
  auto bytes = path ? read_local_file(*path, attachment_limit) : std::optional<std::string>{};
  if (!bytes) {
    status_ = "Choose a portable relative path under Assets. The limit is 8 MiB per file.";
    return;
  }
  set(asset_prefix + name, std::move(bytes));
}

void Worker::install_assets() {
  const auto &records = session_.project().records();
  int copied = 0, existing = 0, skipped = 0;
  for (auto it = records.lower_bound(asset_prefix);
       it != records.end() && it->first.compare(0, std::char_traits<char>::length(asset_prefix), asset_prefix) == 0; ++it) {
    const auto path = asset_path(it->first.substr(std::char_traits<char>::length(asset_prefix)), true);
    if (!path || it->second.size() > attachment_limit) { ++skipped; continue; }
    const auto old = read_local_file(*path, attachment_limit);
    if (old && *old == it->second) ++existing;
    else if (!old && copy_new_file(*path, it->second)) ++copied;
    else ++skipped;
  }
  status_ = "Assets installed " + std::to_string(copied) + ", already present " +
            std::to_string(existing) + ", kept or skipped " + std::to_string(skipped);
  if (copied) choose_ = true;
}

void Worker::choose_conflict(const std::vector<std::string> &args) {
  const auto *conflict = session_.conflict();
  if (!conflict || args.size() < 2) return;
  const auto ids = std::make_pair(conflict->local, conflict->remote);
  if (ids != conflict_heads_) {
    conflict_heads_ = ids;
    choices_.clear();
  }
  const auto item = conflict->conflicts.find(args[0]);
  if (item == conflict->conflicts.end()) return;
  if (args[1] == "local") choices_[item->first] = item->second.local;
  else if (args[1] == "remote") choices_[item->first] = item->second.remote;
  else if (args[1] == "base") choices_[item->first] = item->second.base;
  else if (args[1] == "text" && args.size() >= 3 && item->first.compare(0, 6, "notes/") == 0)
    choices_[item->first] = args[2];
  else return;
  if (choices_.size() < conflict->conflicts.size()) {
    status_ = std::to_string(conflict->conflicts.size() - choices_.size()) + " conflicts still need a choice";
    return;
  }
  std::string error;
  if (session_.resolve(choices_, error)) {
    choices_.clear();
    status_ = "Conflict resolution saved";
  }
  else status_ = error;
}

void Worker::start_lan_session(const std::string &limit, const std::string &port, const std::string &ice,
                               const std::string &advertised, const std::string &origin, const std::string &mode) {
  if (!authority_ready()) {
    status_ = "Hosting needs a majority of trusted voting devices";
    return;
  }
  unsigned capacity = 0, listen = 0;
  const AccessMode access = mode == "passcode" ? AccessMode::Passcode :
                            mode == "public" ? AccessMode::Public : AccessMode::InviteOnly;
  if (access == AccessMode::Public && origin.empty()) {
    status_ = "Public hosting requires an HTTPS rendezvous origin";
    return;
  }
  if (restricted_copy_ || session_.project().id().empty() || !connections_.empty() || admission_.active() ||
      !parse_number(limit, capacity) || (!port.empty() && !parse_number(port, listen)) || listen > 65535 ||
      advertised.size() > 15 || advertised.find_first_not_of("0123456789.") != std::string::npos ||
      !admission_.start(access, authority_ ? authority_seats_ : capacity)) {
    status_ = "Open a shared copy and choose a limit between 2 and 8";
    return;
  }
  if (!lan_.open(true, static_cast<unsigned short>(listen))) {
    admission_.stop();
    status_ = "Could not open the local hosting port";
    return;
  }
  session_.set_guest_limit((authority_ ? authority_seats_ : capacity) - 1);
  session_.host();
  hosted_ice_ = ice;
  advertised_address_ = advertised;
  if (!origin.empty()) {
    rendezvous_ = std::make_unique<RendezvousPump>();
    if (!rendezvous_->start_host({origin, false})) {
      rendezvous_.reset();
      if (access == AccessMode::Public) {
        close();
        status_ = "Public hosting needs a valid HTTPS rendezvous origin";
      } else status_ = "The rendezvous origin is invalid. Local hosting is available.";
      return;
    }
    rendezvous_origin_ = origin;
  }
  status_ = access == AccessMode::Public ? "Preparing a public session" :
            access == AccessMode::Passcode ? "Hosting a passcode session" : "Hosting an Invite Only session";
}

void Worker::join_lan_session(const std::string &link, const std::string &address, const std::string &ice,
                              const std::string &passcode) {
  const size_t session_at = join_prefix.size();
  const size_t code_at = session_at + 65;
  const size_t code_end = link.find(':', code_at);
  if (code_end == std::string::npos) {
    status_ = "Enter a valid session link";
    return;
  }
  const auto code = std::string_view(link).substr(code_at, code_end - code_at);
  const size_t port_at = code_end + 1;
  const auto route_at = link.find('@', port_at);
  const std::string_view route = route_at == std::string::npos ? std::string_view{} :
                                 std::string_view(link).substr(route_at + 1);
  const bool remote = route.compare(0, 8, "https://") == 0;
  const bool allowed_code = code == "public" ? remote :
                            code == "passcode" ? valid_join_code(passcode) : valid_join_code(code);
  unsigned port = 0;
  if (admission_.active() || !connections_.empty() || link.size() < port_at + 1 ||
      link.size() > 1536 || link.compare(0, session_at, join_prefix) != 0 ||
      link[code_at - 1] != ':' || link[port_at - 1] != ':' ||
      !valid_join_code(std::string_view(link).substr(session_at, 64)) ||
      !allowed_code ||
      !parse_number(std::string_view(link).substr(port_at, route_at - port_at), port) || port == 0 || port > 65535 ||
      (!remote && (route.size() > 15 || route.find_first_not_of("0123456789.") != std::string_view::npos))) {
    status_ = code == "passcode" ? "Enter the host's generated passcode" :
                                  "Enter a valid session link or disconnect from the current host";
    return;
  }
  if (remote) {
    const auto slash = route.rfind('/');
    auto pump = std::make_unique<RendezvousPump>();
    if (slash <= 7 || !pump->start_guest({std::string(route.substr(0, slash)), false}, std::string(route.substr(slash + 1)))) {
      status_ = "This join link has an invalid rendezvous address";
      return;
    }
    lan_.close();
    rendezvous_ = std::move(pump);
  }
  else if (!lan_.open(false)) {
    status_ = "Could not open the local join port";
    return;
  }
  lan_advertise_ = false;
  join_session_ = link.substr(session_at, 64);
  join_code_ = code == "public" ? std::string{} : code == "passcode" ? passcode : std::string(code);
  join_via_rendezvous_ = remote;
  join_target_ = {address.empty() ? (route.empty() ? "255.255.255.255" : std::string(route)) : address,
                  static_cast<unsigned short>(port)};
  join_ice_ = ice;
  join_expires_ = HostAdmission::Clock::now() + join_timeout;
  join_retry_ = {};
  status_ = "Looking for the invited host";
}

bool Worker::handle_session_signal(const LanAddress &sender, std::string_view message) {
  if (message.size() < lan_session_prefix.size() + 65 || message.substr(0, lan_session_prefix.size()) != lan_session_prefix)
    return false;
  const char kind = message[lan_session_prefix.size()];
  const auto host = message.substr(lan_session_prefix.size() + 1, 64);
  const auto payload = message.substr(lan_session_prefix.size() + 65);
  if (admission_.active()) {
    if (kind == '*' && host == std::string(64, '0') && payload.empty() && sender.port &&
        admission_.mode() == AccessMode::Passcode) {
      auto name = record_value(session_.project().records(), "project/name").value_or("Shared project");
      if (name.size() > 96) name.resize(96);
      lan_.send_invite(sender, std::string(lan_session_prefix) + '#' + admission_.session() + name);
      return true;
    }
    if (host != admission_.session() || (admission_.mode() == AccessMode::Public && sender.port)) return true;
    auto found = std::find_if(connections_.begin(), connections_.end(), [&](const Connection &c) {
      return c.protected_join && !c.incoming && same_endpoint(c.signaling, sender);
    });
    if (kind == '?' && payload.empty() && found == connections_.end()) {
      if (!admission_.has_room(connections_.size())) {
        if (!sender.port && rendezvous_) rendezvous_->dismiss(sender.ipv4);
        return true;
      }
      auto transport = std::make_unique<PeerTransport>();
      if (!transport->host(transport_options(hosted_ice_))) return true;
      connections_.push_back({std::move(transport)});
      auto &pending = connections_.back();
      pending.protected_join = true;
      pending.signaling = sender;
      pending.expires = HostAdmission::Clock::now() + join_timeout;
    }
    else if (kind == 'A' && found != connections_.end() && found->peer.empty() &&
             found->answer_digest.empty() && !found->offer_digest.empty() && !payload.empty()) {
      std::string answer(payload);
      const auto digest = PeerTransport::invite_digest(answer);
      if (found->transport->approve_answer(answer, digest)) found->answer_digest = digest;
    }
    return true;
  }
  if (kind == '#' && sender.port && valid_join_code(host) && !payload.empty() && payload.size() <= 96 &&
      nearby_sessions_.size() < 24) {
    const std::string link = std::string(join_prefix) + std::string(host) + ":passcode:" +
                             std::to_string(sender.port) + "@" + sender.ipv4;
    nearby_sessions_[link] = std::string(payload);
    return true;
  }
  if (join_session_.empty() || host != join_session_ || kind != 'O' || payload.empty() || !connections_.empty()) return true;
  if (join_via_rendezvous_ != (sender.port == 0)) return true;
  if (sender.port && ((join_target_.ipv4 != "255.255.255.255" && join_target_.ipv4 != sender.ipv4) ||
                      join_target_.port != sender.port)) return true;
  std::string offer(payload);
  const std::string digest = PeerTransport::invite_digest(offer);
  auto transport = std::make_unique<PeerTransport>();
  if (!transport->join(offer, digest, transport_options(join_ice_))) return true;
  connections_.push_back({std::move(transport), true});
  auto &pending = connections_.back();
  pending.protected_join = true;
  pending.signaling = sender;
  pending.offer_digest = digest;
  pending.expires = join_expires_;
  status_ = "Connecting to the invited host";
  return true;
}

bool Worker::poll_rendezvous() {
  if (!rendezvous_) return false;
  RendezvousEvent event;
  bool changed = false;
  for (int i = 0; i < 8 && rendezvous_->poll(event); ++i) {
    changed = true;
    if (event.type == RendezvousEventType::ready) {
      if (admission_.active()) {
        rendezvous_room_ = event.id;
        status_ = "Internet join links are ready";
      }
      continue;
    }
    if (event.type == RendezvousEventType::failed) {
      status_ = "The rendezvous could not complete the connection";
      for (auto &connection : connections_) {
        if (connection.protected_join && connection.peer.empty() && !connection.signaling.port &&
            (event.id.empty() || connection.signaling.ipv4 == event.id))
          connection.expires = HostAdmission::Clock::now();
      }
      if (event.id.empty() && admission_.active()) {
        rendezvous_origin_.clear();
        rendezvous_room_.clear();
        status_ = admission_.mode() == AccessMode::Public ? "Public hosting lost its HTTPS rendezvous" :
                  "Internet rendezvous unavailable. Local hosting is available.";
      }
      if (join_via_rendezvous_ && connections_.empty()) {
        join_session_.clear();
        join_code_.clear();
      }
      continue;
    }
    const auto &id = admission_.active() ? admission_.session() : join_session_;
    const char kind = event.type == RendezvousEventType::join_request ? '?' :
                      event.type == RendezvousEventType::offer ? 'O' : 'A';
    handle_session_signal({event.id, 0}, std::string(lan_session_prefix) + kind + id + event.sdp);
    if (kind == 'A' && admission_.active()) rendezvous_->dismiss(event.id);
  }
  return changed;
}

void Worker::send_session_signal(Connection &connection, HostAdmission::Clock::time_point now) {
  if (!connection.protected_join || !connection.peer.empty() ||
      now - connection.last_signal < std::chrono::seconds(1)) return;
  const std::string description = connection.transport->local_invite();
  if (description.empty()) return;
  const bool guest = connection.incoming;
  if (!guest && !connection.answer_digest.empty()) return;
  auto &digest = guest ? connection.answer_digest : connection.offer_digest;
  if (!connection.signaling.port) {
    if (!rendezvous_ || !digest.empty()) return;
    const auto &id = connection.signaling.ipv4;
    const bool queued = guest ? rendezvous_->answer(id, description) : rendezvous_->offer(id, description);
    if (queued) digest = PeerTransport::invite_digest(description);
    return;
  }
  const auto &id = guest ? join_session_ : admission_.session();
  const std::string packet = std::string(lan_session_prefix) + (guest ? 'A' : 'O') + id + description;
  if (!lan_.send_invite(connection.signaling, packet)) return;
  connection.last_signal = now;
  digest = PeerTransport::invite_digest(description);
}

bool Worker::authenticate(Connection &connection, HostAdmission::Clock::time_point now, bool &ready) {
  ready = false;
  auto &transport = *connection.transport;
  if (connection.offer_digest.empty() || connection.answer_digest.empty()) return true;
  if (connection.incoming) {
    if (!connection.proof_sent) {
      const auto proof = admission_proof(join_code_, join_session_, connection.offer_digest, connection.answer_digest, false);
      const SendResult sent = transport.send("BL6G" + proof);
      connection.proof_sent = sent == SendResult::sent;
      return connection.proof_sent || sent == SendResult::busy;
    }
    if (!connection.proof_confirmed) {
      std::string frame;
      if (!transport.receive(frame)) return true;
      const auto proof = admission_proof(join_code_.empty() ? join_session_ : join_code_, join_session_,
                                         connection.offer_digest, connection.answer_digest, true);
      if (frame.size() != 69 || frame.compare(0, 4, "BL6H") != 0 ||
          !proof_matches(proof, std::string_view(frame).substr(4, 64)) ||
          (frame.back() != 'R' && frame.back() != 'E') || (join_code_.empty() && frame.back() != 'R') ||
          (!join_code_.empty() && !ensure_identity())) return false;
      connection.projected_incoming = frame.back() == 'R';
      if (!connection.projected_incoming && restricted_copy_) return false;
      connection.proof_confirmed = true;
    }
    const auto secret = identity_seed(join_code_.empty() ? random_join_code() : identity_);
    const auto public_key = identity_public_key(secret);
    const auto signature = identity_sign(secret, identity_transcript(join_session_, connection.offer_digest,
                                                                     connection.answer_digest));
    if (public_key.size() != 32 || signature.size() != 64) return false;
    const auto sent = transport.send("BL6I" + public_key + signature);
    ready = sent == SendResult::sent;
    return ready || sent == SendResult::busy;
  }
  if (connection.proof_sent) {
    std::string frame;
    if (!transport.receive(frame)) return true;
    if (frame.size() != 100 || frame.compare(0, 4, "BL6I") != 0) return false;
    const auto public_key = frame.substr(4, 32);
    if (!identity_verify(public_key, identity_transcript(admission_.session(), connection.offer_digest,
                                                          connection.answer_digest),
                         std::string_view(frame).substr(36))) return false;
    connection.principal = net::sha256(public_key);
    ready = true;
    return true;
  }
  if (connection.reply.empty()) {
    std::string frame;
    if (!transport.receive(frame)) return true;
    AdmissionRole role = AdmissionRole::Viewer;
    std::string proof;
    if (frame.compare(0, 4, "BL6G") != 0 ||
        !admission_.authenticate(std::string_view(frame).substr(4), connection.offer_digest,
                                 connection.answer_digest, now, proof, role)) {
      transport.send("BL6N");
      connection.expires = std::min(connection.expires, now + std::chrono::milliseconds(250));
      return true;
    }
    connection.viewer = role == AdmissionRole::Viewer;
    connection.public_admission = admission_.mode() == AccessMode::Public && frame.size() == 4;
    connection.reply = "BL6H" + proof + (!authority_ && !connection.viewer && access_rules_.empty() ? 'E' : 'R');
  }
  const auto sent = transport.send(connection.reply);
  connection.proof_sent = sent == SendResult::sent;
  return connection.proof_sent || sent == SendResult::busy;
}

void Worker::process(EditorJob job) {
  const auto arg = [&](size_t index) -> std::string { return index < job.args.size() ? job.args[index] : std::string(); };
  if (!open(job.action == Action::Create)) return;
  auto &project = session_.project();
  switch (job.action) {
    case Action::Open: {
      if (arg(0) == "original") {
        std::string error;
        if (!session_.select_original(error)) {
          status_ = error;
          break;
        }
        restricted_copy_ = false;
      }
      choose_ = true;
      break;
    }
    case Action::Create: {
      if (authority_) { status_ = "This copy is enrolled in a trusted project"; break; }
      if (!project.id().empty()) {
        status_ = "That project copy already exists";
        break;
      }
      std::string error;
      if (!project.create(new_collaboration_id(), arg(0), error)) {
        status_ = error;
        break;
      }
      choose_ = publish_scene(new_collaboration_id(), std::move(job.scene), nullptr);
      break;
    }
    case Action::AddScene:
      if (publish_scene(new_collaboration_id(), std::move(job.scene), nullptr)) choose_ = true;
      break;
    case Action::Capture: {
      if (!job.base || job.base->project != project.id() || job.base->scene != arg(0)) {
        status_ = "The edit is based on another shared copy";
        capture_serial_ = job.serial;
        capture_base_.reset();
        capture_ok_ = false;
        break;
      }
      std::shared_ptr<const SceneBase> captured;
      const bool ok = publish_scene(arg(0), std::move(job.scene), job.base.get(), &captured);
      if (ok && session_.editing()) {
        pending_capture_ = job.serial;
        pending_capture_base_ = std::move(captured);
      }
      else {
        capture_serial_ = job.serial;
        capture_base_ = std::move(captured);
        capture_ok_ = ok;
      }
      break;
    }
    case Action::ChooseScene:
      if (collaboration_id(arg(0)) && record_value(project.records(), scene_prefix(arg(0)) + "name")) {
        scene_ = arg(0);
        choose_ = true;
      }
      break;
    case Action::Offer: {
      if (authority_) { status_ = "Use a hosted session link for this trusted room"; break; }
      if (admission_.active() || !join_session_.empty() || !access_rules_.empty()) break;
      if (restricted_copy_ || project.id().empty() || session_.role() == Role::Guest || connections_.size() >= 3) {
        status_ = "Open a project copy to make an invite. Up to three guests can join.";
        break;
      }
      if (std::any_of(connections_.begin(), connections_.end(), [](const Connection &c) { return c.peer.empty(); })) {
        status_ = "Finish approving the current invite first";
        break;
      }
      auto transport = std::make_unique<PeerTransport>();
      if (!transport->host(transport_options(arg(0)))) {
        status_ = "Peer networking is unavailable in this build or could not start";
        break;
      }
      session_.host();
      connections_.push_back({std::move(transport), false, {}});
      status_ = "Preparing an invite";
      break;
    }
    case Action::Join: {
      if (authority_) { status_ = "Use trusted voter links for this enrolled copy"; break; }
      if (admission_.active() || !join_session_.empty()) break;
      if (!connections_.empty()) {
        status_ = "Disconnect before joining another host";
        break;
      }
      auto transport = std::make_unique<PeerTransport>();
      if (!transport->join(arg(0), arg(1), transport_options(arg(2)))) {
        status_ = "Could not join. Check the invite and its independently confirmed digest.";
        break;
      }
      connections_.push_back({std::move(transport), true, {}});
      status_ = "Preparing the answer for the host";
      break;
    }
    case Action::Approve: {
      if (authority_) break;
      if (admission_.active() || !join_session_.empty()) break;
      auto it = std::find_if(connections_.begin(), connections_.end(),
                             [](const Connection &c) { return c.peer.empty() && !c.incoming; });
      if (it == connections_.end() || !it->transport->approve_answer(arg(0), arg(1)))
        status_ = "Could not approve the answer. Check its independently confirmed digest.";
      else status_ = "Connecting";
      break;
    }
    case Action::Offline: close(); status_ = "Working offline"; break;
    case Action::StartHosting: start_lan_session(arg(0), arg(1), arg(2), arg(3), arg(4), arg(5)); break;
    case Action::SessionLimit: {
      unsigned limit = 0;
      if (!admission_.active() || !authority_ready() || !parse_number(arg(0), limit) || limit < 2 || limit > 8) {
        status_ = "The host can choose a limit between 2 and 8";
        break;
      }
      if (authority_) {
        std::string error;
        status_ = authority_->stage_administration(admin_snapshot(access_rules_, limit), authority_nominees_, error)
                    ? "Waiting for voters to commit the seat limit" : error;
        break;
      }
      apply_session_limit(limit);
      status_ = "Session limit updated";
      break;
    }
    case Action::IssueSessionInvite: {
      if (!admission_.active() || !authority_ready()) break;
      const bool public_host = admission_.mode() == AccessMode::Public;
      if (rendezvous_room_.empty() && (public_host ||
          (rendezvous_ && !rendezvous_origin_.empty() && advertised_address_.empty()))) {
        status_ = "Wait for the internet join route to finish starting";
        break;
      }
      const bool passcode_link = admission_.mode() == AccessMode::Passcode && arg(0) != "editor";
      const bool public_link = public_host && arg(0) != "editor";
      const auto code = public_link ? "public" : passcode_link ? "passcode" :
                        admission_.issue_invite(HostAdmission::Clock::now());
      if (code.empty()) {
        status_ = "Could not create another session invite";
        break;
      }
      session_link_ = std::string(join_prefix) + admission_.session() + ":" + code + ":" +
                      std::to_string(lan_.port());
      if (!rendezvous_room_.empty()) session_link_ += "@" + rendezvous_origin_ + "/" + rendezvous_room_;
      else if (!advertised_address_.empty()) session_link_ += "@" + advertised_address_;
      status_ = public_link ? "Public session link created" :
                passcode_link ? "Passcode session link created" : "Private join link created";
      break;
    }
    case Action::RevokeSessionInvites: {
      if (!admission_.active() || !authority_ready()) break;
      const bool rotate = admission_.mode() == AccessMode::Passcode && arg(0) != "editor";
      if (rotate) {
        if (!admission_.rotate_passcode()) {
          status_ = "Could not rotate the passcode";
          break;
        }
      } else admission_.revoke_invites();
      for (auto &connection : connections_) if (connection.peer.empty()) connection.expires = HostAdmission::Clock::now();
      session_link_.clear();
      status_ = rotate ? "Passcode rotated" : "Pending invitations revoked";
      break;
    }
    case Action::JoinHosted:
      if (authority_) status_ = "Use trusted voter links for this enrolled copy";
      else join_lan_session(arg(0), arg(1), arg(2), arg(3));
      break;
    case Action::BrowseSessions:
      if (admission_.active() || !connections_.empty() || !join_session_.empty()) break;
      nearby_sessions_.clear();
      if (lan_.open(false))
        lan_.send_invite({arg(0).empty() ? "255.255.255.255" : arg(0), LanSignaling::discovery_port},
                         std::string(lan_session_prefix) + '*' + std::string(64, '0'));
      status_ = "Looking for nearby sessions";
      break;
    case Action::Permission: set_permission(job.args); break;
    case Action::Authority: authority_command(job.args); break;
    case Action::Board: {
      if (restricted_copy_) {
        status_ = "This shared copy has View access";
        break;
      }
      std::string error;
      Revision base;
      Edit edit;
      if (!project.store().read_revision(arg(4), base, error) ||
          record_value(base.records, "project/id") != project.id()) {
        status_ = "Reload the board before editing";
        break;
      }
      if (!board_edit(base.records, job.args, edit, error)) {
        status_ = error;
        break;
      }
      const std::string prefix = "board/" + arg(1) + "/";
      if (arg(0) == "delete" && under(base.records, prefix) != under(project.records(), prefix)) {
        status_ = "The card changed. Reload it before deleting.";
        break;
      }
      if (arg(0) == "set" && !record_value(project.records(), prefix + "title")) {
        status_ = "This card was removed";
        break;
      }
      if (!matches_before(edit, [&](const std::string &key) { return record_value(project.records(), key); })) {
        status_ = "The card changed. Reload it before editing.";
        break;
      }
      submit(std::move(edit));
      break;
    }
    case Action::Note: {
      if (arg(1).size() > note_limit || (!arg(0).empty() && !collaboration_id(arg(0)))) {
        status_ = "The note is too large or has no target scene";
        break;
      }
      const std::string key = note_key(arg(0));
      Revision base;
      std::string error;
      if (!project.store().read_revision(arg(2), base, error)) {
        status_ = "Load the current note before saving";
        break;
      }
      const Value before = record_value(base.records, key);
      if (record_value(project.records(), key) == Value{arg(1)}) break;
      if (record_value(project.records(), key) != before) {
        status_ = "Note changed elsewhere. Copy your text before reloading the note.";
        break;
      }
      submit({{{key, before, arg(1)}}});
      break;
    }
    case Action::Label:
      if (collaboration_id(scene_) && valid_record_key(arg(0)) && arg(0).find('/') == std::string::npos && arg(1).size() <= 256)
        set("labels/" + scene_ + "/" + arg(0), arg(1).empty() ? Value{} : Value{arg(1)});
      else status_ = "Select a shared object and enter a short label";
      break;
    case Action::Pin:
      if (collaboration_id(scene_) && !arg(1).empty() && arg(1).size() <= note_limit)
        set("pins/" + scene_ + "/" + new_collaboration_id(), arg(0) + "\n" + arg(1));
      else status_ = "Open a shared scene and enter a comment";
      break;
    case Action::Attachment: attach(arg(0)); break;
    case Action::SaveAttachment: save_attachment(arg(0), arg(1)); break;
    case Action::ShareAsset: share_asset(arg(0)); break;
    case Action::InstallAssets: install_assets(); break;
    case Action::LanListen:
      if (authority_) break;
      if (admission_.active() || !join_session_.empty() || !access_rules_.empty()) break;
      lan_advertise_ = lan_.open(true);
      status_ = lan_advertise_ ? "LAN discovery enabled while this panel is hosting" : "LAN discovery could not start";
      break;
    case Action::LanFind: {
      if (admission_.active() || !join_session_.empty()) break;
      lan_advertise_ = false;
      lan_remote_ = {};
      const LanAddress target{arg(0).empty() ? "255.255.255.255" : arg(0), LanSignaling::discovery_port};
      status_ = lan_.open(false) && lan_.discover(target) ? "Looking for local hosts" : "LAN search could not start";
      break;
    }
    case Action::Resolve: choose_conflict(job.args); break;
    case Action::Undo:
      if (last_edit_) {
        std::string error;
        if (session_.submit(inverse_edit(*last_edit_), error)) {
          last_edit_.reset();
          status_ = "Undo submitted";
        }
        else status_ = error;
      }
      break;
  }
}

bool Worker::network() {
  const auto now = HostAdmission::Clock::now();
  bool changed = authority_step(now);
  if (authority_ && session_.role() == Role::Host && !authority_ready()) {
    session_.abandon_deferred();
    close();
    status_ = "Hosting suspended until a trusted voter has a majority";
    changed = true;
  }
  changed = poll_rendezvous() || changed;
  if (!join_session_.empty() && connections_.empty()) {
    if (now >= join_expires_) {
      join_session_.clear();
      join_code_.clear();
      status_ = "Join timed out. Check the link and the host address.";
      changed = true;
    }
    else if (!join_via_rendezvous_ && now >= join_retry_) {
      lan_.send_invite(join_target_, std::string(lan_session_prefix) + '?' + join_session_);
      join_retry_ = now + std::chrono::seconds(1);
    }
  }
  if (lan_.port()) {
    LanAddress sender;
    std::string invite;
    for (int i = 0; i < 8; ++i) {
      const auto event = lan_.poll(sender, invite);
      if (event == LanEvent::none) break;
      if (event == LanEvent::invite && handle_session_signal(sender, invite)) {
        changed = true;
        continue;
      }
      if (admission_.active() || !join_session_.empty()) continue;
      if (event == LanEvent::requested && lan_advertise_) {
        if (!lan_remote_.port || (lan_remote_.ipv4 == sender.ipv4 && lan_remote_.port == sender.port)) {
          lan_remote_ = sender;
          const bool pending_invite = std::any_of(connections_.begin(), connections_.end(),
                                                  [](const Connection &c) { return c.peer.empty(); });
          if (!pending_invite) process({Action::Offer, {}, {}});
        }
      }
      if (event == LanEvent::invite) {
        if (lan_remote_.ipv4 != sender.ipv4 || lan_remote_.port != sender.port) lan_sent_.clear();
        lan_remote_ = sender;
        lan_invite_ = std::move(invite);
        status_ = "LAN invitation received. Confirm the sender's digest separately.";
      }
      if (event == LanEvent::discovered && !lan_advertise_) status_ = "Local host found. Waiting for its invitation.";
      changed = true;
    }
  }
  for (auto it = connections_.begin(); it != connections_.end();) {
    auto &connection = *it;
    auto &transport = *connection.transport;
    const auto state = transport.state();
    send_session_signal(connection, now);
    if (!connection.protected_join && lan_remote_.port && connection.peer.empty()) {
      const std::string invite = transport.local_invite();
      if (!invite.empty() && invite != lan_sent_ && lan_.send_invite(lan_remote_, invite)) lan_sent_ = invite;
    }
    if (state != connection.state) {
      changed = true;
      connection.state = state;
    }
    const bool expired = connection.protected_join && connection.peer.empty() && now >= connection.expires;
    bool ok = state != PeerState::closed && state != PeerState::failed && !expired;
    if (ok && state == PeerState::connected) {
      if (connection.peer.empty() && connection.protected_join && !connection.transport_verified) {
        ok = authenticate(connection, now, connection.transport_verified);
        if (ok && !connection.transport_verified) {
          ++it;
          continue;
        }
      }
      if (ok && authority_ && !connection.incoming && connection.peer.empty()) {
        std::string error;
        ok = connection.transport_verified && (!connection.authority_ticket.empty() ||
             authority_->begin_admission(connection.authority_ticket, error));
        if (ok) {
          const auto result = authority_->finish_admission(connection.authority_ticket);
          if (result == AuthorityAdmission::pending) {
            ++it;
            continue;
          }
          ok = result == AuthorityAdmission::approved;
        }
      }
    }
    if (ok && state == PeerState::connected) {
      if (connection.peer.empty()) {
        connection.peer = transport.peer_id();
        const auto feed = connection.protected_join && !connection.incoming &&
                          (authority_ || connection.viewer || !access_rules_.empty()) ?
                          scoped_feed(connection.principal, connection.viewer, !connection.public_admission) : nullptr;
        ok = session_.add(connection.peer, connection.incoming, feed, connection.projected_incoming);
        if (connection.protected_join && connection.incoming) {
          join_session_.clear();
          join_code_.clear();
          if (join_via_rendezvous_ && rendezvous_) rendezvous_->close();
        }
        if (connection.protected_join && ok) status_ = "Session connected";
        lan_remote_ = {};
        lan_sent_.clear();
        changed = true;
      }
      std::string frame;
      for (unsigned i = 0; ok && i < 2 * frame_window && transport.receive(frame); ++i) {
        if (frame.size() == 1) {
          const auto count = static_cast<unsigned char>(frame.front());
          ok = count != 0 && count <= connection.unacknowledged;
          if (ok) connection.unacknowledged -= count;
        }
        else {
          ok = connection.acknowledgements < frame_window && session_.receive(connection.peer, frame);
          if (ok) ++connection.acknowledgements;
          changed = true;
        }
      }
      if (ok && connection.acknowledgements) {
        const auto result = transport.send(std::string(1, static_cast<char>(connection.acknowledgements)));
        if (result == SendResult::sent) connection.acknowledgements = 0;
        ok = result == SendResult::sent || result == SendResult::busy;
      }
      while (ok && connection.unacknowledged < frame_window) {
        frame = session_.next(connection.peer);
        if (frame.empty()) break;
        const auto result = transport.send(frame);
        if (result == SendResult::sent) {
          ++connection.unacknowledged;
          session_.sent(connection.peer);
        }
        else {
          if (result != SendResult::busy) ok = false;
          break;
        }
      }
      ok = ok && session_.connected(connection.peer);
    }
    if (!ok) {
      const bool rejected = connection.protected_join && connection.peer.empty();
      if (rejected && !connection.signaling.port && rendezvous_ && !connection.incoming)
        rendezvous_->dismiss(connection.signaling.ipv4);
      if (rejected && connection.incoming) {
        join_session_.clear();
        join_code_.clear();
      }
      if (!connection.peer.empty()) session_.remove(connection.peer);
      else {
        lan_remote_ = {};
        lan_sent_.clear();
      }
      transport.close();
      it = connections_.erase(it);
      status_ = rejected ? "Session join could not be verified" :
                           session_.status().empty() ? "Peer connection closed" : session_.status();
      changed = true;
    }
    else ++it;
  }
  return changed;
}

EditorView Worker::view() {
  EditorView result;
  const auto &project = session_.project();
  const auto &records = project.records();
  result.status = status_.empty() ? session_.status() : status_;
  result.device_fingerprint = device_fingerprint_;
  result.authority_export_file = authority_export_file_;
  result.authority_export_digest = authority_export_digest_;
  result.authority_enrolled = authority_ != nullptr;
  result.authority_host = authority_ && authority_ready();
  if (authority_) result.voters = authority_->roster().voters;
  if (authority_ && !authority_applied_) {
    result.board_can_edit = false;
    result.role = "Offline";
    return result;
  }
  result.role = session_.role() == Role::Host ? "Host" : session_.role() == Role::Guest ? "Guest" : "Offline";
  result.project = record_value(records, "project/name").value_or("");
  result.board = read_board(records);
  result.restricted_copy = restricted_copy_;
  result.board_can_edit = !restricted_copy_;
  result.permissions = access_rules_;
  result.scene = scene_;
  result.head = project.head();
  result.note = record_value(records, note_key(scene_)).value_or("");
  result.project_note = record_value(records, note_key({})).value_or("");
  result.lan_invite = lan_invite_;
  result.hosting = admission_.active();
  result.public_host = result.hosting && admission_.mode() == AccessMode::Public;
  result.seats = result.hosting ? admission_.limit() : authority_ ? authority_seats_ : 0;
  result.session_link = session_link_;
  result.session_passcode = admission_.passcode();
  result.nearby_sessions = nearby_sessions_;
  result.joining = !join_session_.empty();
  result.labels = under(records, "labels/" + scene_ + "/");
  result.pins = under(records, "pins/" + scene_ + "/");
  result.attachments = under(records, "docs/names/");
  for (auto it = records.lower_bound(asset_prefix);
       it != records.end() && it->first.compare(0, std::char_traits<char>::length(asset_prefix), asset_prefix) == 0; ++it)
    ++result.assets;
  auto ids = ids_.find(scene_);
  if (ids != ids_.end()) result.object_ids = ids->second;
  result.busy = session_.editing();
  result.capture_serial = capture_serial_;
  result.capture_base = capture_base_;
  result.capture_ok = capture_ok_;
  for (auto it = records.lower_bound("scenes/"); it != records.end() && it->first.compare(0, 7, "scenes/") == 0; ++it) {
    const size_t slash = it->first.find('/', 7);
    if (slash != std::string::npos && it->first.compare(slash, std::string::npos, "/name") == 0)
      result.scenes.emplace(it->first.substr(7, slash - 7), it->second);
  }
  for (auto &connection : connections_) {
    if (!connection.peer.empty()) {
      ++result.peers;
      result.connected_peers.push_back(connection.incoming ? "Host " + connection.peer.substr(0, 8) :
          "Guest " + (connection.principal.empty() ? connection.peer : connection.principal).substr(0, 8));
      if (!connection.principal.empty())
        result.participants.emplace(connection.principal, "Guest " + connection.principal.substr(0, 8));
      continue;
    }
    if (connection.protected_join) {
      ++result.pending_joins;
      continue;
    }
    result.invite = connection.transport->local_invite();
    if (!result.invite.empty()) result.digest = PeerTransport::invite_digest(result.invite);
  }
  if (const auto *conflict = session_.conflict()) {
    const bool have_choices = std::make_pair(conflict->local, conflict->remote) == conflict_heads_;
    for (const auto &entry : conflict->conflicts) {
      if (have_choices && choices_.count(entry.first)) continue;
      const bool note = entry.first.compare(0, 6, "notes/") == 0;
      const auto info = [&](const Value &value) {
        if (!value) return std::string("Deleted");
        if (note) return value->substr(0, 96);
        return std::to_string(value->size()) + " bytes";
      };
      result.conflicts.emplace(entry.first, EditorView::ConflictText{info(entry.second.base), info(entry.second.local),
                                                                     info(entry.second.remote)});
    }
  }
  return result;
}

SceneLanding Worker::refresh() {
  if (authority_ && !authority_applied_) return {};
  auto &project = session_.project();
  if (!project.id().empty() && shown_project_ != project.id()) {
    restricted_copy_ = record_value(project.records(), "project/view-only") == std::string("1");
    if (!shown_project_.empty()) {
      scene_.clear();
      shown_.clear();
      ids_.clear();
      last_edit_ = {};
    }
    shown_project_ = project.id();
  }
  if (pending_capture_ && !session_.editing()) {
    capture_serial_ = pending_capture_;
    pending_capture_ = 0;
    capture_ok_ = session_.conflict() == nullptr && !session_.publication_failed();
    capture_base_ = capture_ok_ ? std::move(pending_capture_base_) : nullptr;
    pending_capture_base_.reset();
  }
  if (project.head().empty() || session_.editing() || (!choose_ && shown_head_ == project.head())) return {};
  shown_head_ = project.head();
  if (scene_.empty()) {
    const auto scenes = view().scenes;
    if (scenes.empty()) return {};
    scene_ = scenes.begin()->first;
    choose_ = true;
  }
  RecordMap next = scene_records(project.records(), scene_);
  if (next.empty() || (!choose_ && next == shown_)) return {};
  choose_ = false;
  auto scene = std::make_unique<Scene>();
  std::string error;
  if (!collab_scene::apply_remote(next, ids_[scene_], *scene, error,
                                  [this](const std::string &path) { return admit_asset(path); })) {
    status_ = error;
    return {};
  }
  scene->name = record_value(project.records(), scene_prefix(scene_) + "name").value_or("Shared scene");
  scene->path.clear();  // Replicas never write an incoming scene over a local file.
  shown_ = next;
  auto base = std::make_shared<SceneBase>(SceneBase{project.id(), scene_, scene->name, restricted_copy_, std::move(next), ids_[scene_]});
  return {std::move(scene), std::move(base)};
}

void Worker::close() {
  lan_.close();
  admission_.stop();
  session_.set_guest_limit(3);
  session_link_.clear();
  join_session_.clear();
  join_code_.clear();
  join_target_ = {};
  if (rendezvous_) {
    rendezvous_->close();
    rendezvous_.reset();
  }
  rendezvous_origin_.clear();
  rendezvous_room_.clear();
  advertised_address_.clear();
  join_via_rendezvous_ = false;
  lan_remote_ = {};
  lan_invite_.clear();
  lan_sent_.clear();
  for (auto &link : connections_) link.transport->close();
  connections_.clear();
  session_.offline();
}

}  // namespace

EditorCollaboration::EditorCollaboration(std::filesystem::path replica, std::filesystem::path identity)
    : thread_([this, replica = std::move(replica), identity = std::move(identity)]() mutable {
        run(std::move(replica), std::move(identity));
      }) {}

EditorCollaboration::~EditorCollaboration() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    stop_ = true;
  }
  wake_.notify_one();
  thread_.join();
}

bool EditorCollaboration::enqueue(EditorJob job) {
  std::lock_guard<std::mutex> lock(mutex_);
  if (paused_for_checkout_ || jobs_.size() == 16) return false;
  jobs_.push_back(std::move(job));
  wake_.notify_one();
  return true;
}

// Hold both enqueue and the network tick while Git replaces files. A completed discovery
// query may be paused. A bound replica, a network session, or any pending edit stays live.
bool EditorCollaboration::pause_for_checkout() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (processing_ || !jobs_.empty() || paused_for_checkout_ || !view_.head.empty() ||
      view_.authority_enrolled || view_.busy || view_.hosting || view_.peers || view_.pending_joins ||
      !view_.invite.empty() || !view_.session_link.empty()) return false;
  paused_for_checkout_ = true;
  return true;
}

void EditorCollaboration::resume_after_checkout() {
  {
    std::lock_guard<std::mutex> lock(mutex_);
    paused_for_checkout_ = false;
  }
  wake_.notify_one();
}

NetworkView EditorCollaboration::network_view() {
  std::lock_guard<std::mutex> lock(mutex_);
  return view_;
}

EditorView EditorCollaboration::view() {
  std::lock_guard<std::mutex> lock(mutex_);
  return view_;
}

SceneLanding EditorCollaboration::take_scene() {
  std::lock_guard<std::mutex> lock(mutex_);
  return std::move(landing_);
}

void EditorCollaboration::run(std::filesystem::path replica, std::filesystem::path identity) {
  Worker worker(replica, identity);
  for (;;) {
    std::deque<EditorJob> jobs;
    bool stop = false;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      processing_ = false;
      wake_.wait_for(lock, std::chrono::milliseconds(25), [&] { return stop_ || !jobs_.empty() || paused_for_checkout_; });
      wake_.wait(lock, [&] { return stop_ || !paused_for_checkout_; });
      processing_ = true;
      jobs.swap(jobs_);
      stop = stop_;
    }
    bool changed = !jobs.empty();
    for (auto &job : jobs) {
      try {
        worker.process(std::move(job));
      }
      catch (const std::exception &) {
        Log::warn("Collaboration could not process the requested file or edit");
      }
    }
    if (stop) break;
    changed = worker.network() || changed;
    if (!changed) continue;
    auto landing = worker.refresh();
    auto view = worker.view();
    {
      std::lock_guard<std::mutex> lock(mutex_);
      view_ = std::move(view);
      if (landing.scene) landing_ = std::move(landing);
    }
    changed_.store(true, std::memory_order_release);
  }
  worker.close();
}

}  // namespace bl::collab

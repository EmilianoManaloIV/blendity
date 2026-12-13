// SPDX-License-Identifier: GPL-2.0-or-later
#include "editor_collaboration.h"
#include "../core/collab_admission.h"

#include "../core/collab_peers.h"
#include "../core/collab_transport.h"
#include "../core/core.h"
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
};

class Worker {
public:
  explicit Worker(const std::filesystem::path &replica) : session_(replica), asset_root_(replica.parent_path() / "Assets") {}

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
  void start_lan_session(const std::string &limit, const std::string &port, const std::string &ice);
  void join_lan_session(const std::string &link, const std::string &address, const std::string &ice);
  bool handle_session_signal(const LanAddress &sender, std::string_view message);
  void send_session_signal(Connection &connection, HostAdmission::Clock::time_point now);
  bool authenticate(Connection &connection, HostAdmission::Clock::time_point now, bool &ready);

  PeerProject session_;
  std::filesystem::path asset_root_;
  LanSignaling lan_;
  HostAdmission admission_;
  std::string session_link_, hosted_ice_, join_session_, join_code_, join_ice_;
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
};

bool Worker::open(bool create) {
  auto &project = session_.project();
  if (!opened_) {
    std::string error;
    if (!session_.open(error)) {
      status_ = error;
      return false;
    }
    opened_ = true;
  }
  if (!create && project.id().empty()) status_ = "Open an existing copy, create a project, or join another peer.";
  else status_ = "Project copy open";
  return true;
}

void Worker::submit(Edit edit) {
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
  if (!edit.changes.empty() && !session_.submit(edit, error)) {
    status_ = error;
    return false;
  }
  if (captured_base)
    *captured_base = std::make_shared<SceneBase>(SceneBase{scene, name, std::move(captured), mapping});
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

void Worker::start_lan_session(const std::string &limit, const std::string &port, const std::string &ice) {
  unsigned capacity = 0, listen = 0;
  if (session_.project().id().empty() || !connections_.empty() || admission_.active() ||
      !parse_number(limit, capacity) || (!port.empty() && !parse_number(port, listen)) || listen > 65535 ||
      !admission_.start(AccessMode::InviteOnly, capacity)) {
    status_ = "Open a shared copy and choose a limit between 2 and 8";
    return;
  }
  if (!lan_.open(true, static_cast<unsigned short>(listen))) {
    admission_.stop();
    status_ = "Could not open the local hosting port";
    return;
  }
  session_.set_guest_limit(capacity - 1);
  session_.host();
  hosted_ice_ = ice;
  status_ = "Hosting an Invite Only session";
}

void Worker::join_lan_session(const std::string &link, const std::string &address, const std::string &ice) {
  const size_t session_at = join_prefix.size();
  const size_t code_at = session_at + 65;
  const size_t port_at = code_at + 65;
  unsigned port = 0;
  if (admission_.active() || !connections_.empty() || link.size() < port_at + 1 ||
      link.size() > port_at + 5 || link.compare(0, session_at, join_prefix) != 0 ||
      link[code_at - 1] != ':' || link[port_at - 1] != ':' ||
      !valid_join_code(std::string_view(link).substr(session_at, 64)) ||
      !valid_join_code(std::string_view(link).substr(code_at, 64)) ||
      !parse_number(std::string_view(link).substr(port_at), port) || port == 0 || port > 65535) {
    status_ = "Enter a valid session link or disconnect from the current host";
    return;
  }
  if (!lan_.open(false)) {
    status_ = "Could not open the local join port";
    return;
  }
  lan_advertise_ = false;
  join_session_ = link.substr(session_at, 64);
  join_code_ = link.substr(code_at, 64);
  join_target_ = {address.empty() ? "255.255.255.255" : address, static_cast<unsigned short>(port)};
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
    if (host != admission_.session()) return true;
    auto found = std::find_if(connections_.begin(), connections_.end(), [&](const Connection &c) {
      return c.protected_join && !c.incoming && same_endpoint(c.signaling, sender);
    });
    if (kind == '?' && payload.empty() && found == connections_.end()) {
      if (!admission_.has_room(connections_.size())) return true;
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
  if (join_session_.empty() || host != join_session_ || kind != 'O' || payload.empty() || !connections_.empty()) return true;
  if (join_target_.ipv4 != "255.255.255.255" && join_target_.ipv4 != sender.ipv4) return true;
  if (join_target_.port != sender.port) return true;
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

void Worker::send_session_signal(Connection &connection, HostAdmission::Clock::time_point now) {
  if (!connection.protected_join || !connection.peer.empty() ||
      now - connection.last_signal < std::chrono::seconds(1)) return;
  const std::string description = connection.transport->local_invite();
  if (description.empty()) return;
  const bool guest = connection.incoming;
  if (!guest && !connection.answer_digest.empty()) return;
  const auto &id = guest ? join_session_ : admission_.session();
  const std::string packet = std::string(lan_session_prefix) + (guest ? 'A' : 'O') + id + description;
  if (!lan_.send_invite(connection.signaling, packet)) return;
  connection.last_signal = now;
  auto &digest = guest ? connection.answer_digest : connection.offer_digest;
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
    std::string frame;
    if (!transport.receive(frame)) return true;
    const auto proof = admission_proof(join_code_, join_session_, connection.offer_digest, connection.answer_digest, true);
    ready = frame.compare(0, 4, "BL6H") == 0 && proof_matches(proof, std::string_view(frame).substr(4));
    return ready;
  }
  if (connection.reply.empty()) {
    std::string frame;
    if (!transport.receive(frame)) return true;
    AdmissionRole role = AdmissionRole::Viewer;
    std::string proof;
    if (frame.compare(0, 4, "BL6G") != 0 ||
        !admission_.authenticate(std::string_view(frame).substr(4), connection.offer_digest,
                                 connection.answer_digest, now, proof, role) ||
        role != AdmissionRole::Editor) {
      transport.send("BL6N");
      connection.expires = std::min(connection.expires, now + std::chrono::milliseconds(250));
      return true;
    }
    connection.reply = "BL6H" + proof;
  }
  const auto sent = transport.send(connection.reply);
  ready = sent == SendResult::sent;
  return ready || sent == SendResult::busy;
}

void Worker::process(EditorJob job) {
  const auto arg = [&](size_t index) -> std::string { return index < job.args.size() ? job.args[index] : std::string(); };
  if (!open(job.action == Action::Create)) return;
  auto &project = session_.project();
  switch (job.action) {
    case Action::Open: choose_ = true; break;
    case Action::Create: {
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
      if (!job.base || job.base->scene != arg(0)) {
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
      if (admission_.active() || !join_session_.empty()) break;
      if (project.id().empty() || session_.role() == Role::Guest || connections_.size() >= 3) {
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
      if (admission_.active() || !join_session_.empty()) break;
      auto it = std::find_if(connections_.begin(), connections_.end(),
                             [](const Connection &c) { return c.peer.empty() && !c.incoming; });
      if (it == connections_.end() || !it->transport->approve_answer(arg(0), arg(1)))
        status_ = "Could not approve the answer. Check its independently confirmed digest.";
      else status_ = "Connecting";
      break;
    }
    case Action::Offline: close(); status_ = "Working offline"; break;
    case Action::StartHosting: start_lan_session(arg(0), arg(1), arg(2)); break;
    case Action::SessionLimit: {
      unsigned limit = 0;
      if (!admission_.active() || !parse_number(arg(0), limit) || !admission_.set_limit(limit)) {
        status_ = "Choose a limit between 2 and 8";
        break;
      }
      session_.set_guest_limit(limit - 1);
      size_t count = std::count_if(connections_.begin(), connections_.end(), [](const Connection &c) {
        return !c.peer.empty();
      });
      for (auto &connection : connections_) {
        if (!connection.peer.empty()) continue;
        if (count + 1 >= limit) connection.expires = HostAdmission::Clock::now();
        else ++count;
      }
      status_ = "Session limit updated";
      break;
    }
    case Action::IssueSessionInvite: {
      const auto code = admission_.issue_invite(HostAdmission::Clock::now());
      if (code.empty()) {
        status_ = "Could not create another session invite";
        break;
      }
      session_link_ = std::string(join_prefix) + admission_.session() + ":" + code + ":" +
                      std::to_string(lan_.port());
      status_ = "Private join link created";
      break;
    }
    case Action::RevokeSessionInvites:
      admission_.revoke_invites();
      session_link_.clear();
      status_ = "Pending invitations revoked";
      break;
    case Action::JoinHosted: join_lan_session(arg(0), arg(1), arg(2)); break;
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
      if (admission_.active() || !join_session_.empty()) break;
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
  bool changed = false;
  const auto now = HostAdmission::Clock::now();
  if (!join_session_.empty() && connections_.empty()) {
    if (now >= join_expires_) {
      join_session_.clear();
      join_code_.clear();
      status_ = "Join timed out. Check the link and the host address.";
      changed = true;
    }
    else if (now >= join_retry_) {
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
      if (connection.peer.empty() && connection.protected_join) {
        bool ready = false;
        ok = authenticate(connection, now, ready);
        if (ok && !ready) {
          ++it;
          continue;
        }
      }
    }
    if (ok && state == PeerState::connected) {
      if (connection.peer.empty()) {
        connection.peer = transport.peer_id();
        ok = session_.add(connection.peer, connection.incoming);
        if (connection.protected_join && connection.incoming) {
          join_session_.clear();
          join_code_.clear();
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
  result.role = session_.role() == Role::Host ? "Host" : session_.role() == Role::Guest ? "Guest" : "Offline";
  result.project = record_value(records, "project/name").value_or("");
  result.scene = scene_;
  result.head = project.head();
  result.note = record_value(records, note_key(scene_)).value_or("");
  result.project_note = record_value(records, note_key({})).value_or("");
  result.lan_invite = lan_invite_;
  result.hosting = admission_.active();
  result.seats = result.hosting ? admission_.limit() : 0;
  result.session_link = session_link_;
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
  auto &project = session_.project();
  if (pending_capture_ && !session_.editing()) {
    capture_serial_ = pending_capture_;
    pending_capture_ = 0;
    capture_ok_ = session_.conflict() == nullptr;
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
  auto base = std::make_shared<SceneBase>(SceneBase{scene_, scene->name, std::move(next), ids_[scene_]});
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
  lan_remote_ = {};
  lan_invite_.clear();
  lan_sent_.clear();
  for (auto &link : connections_) link.transport->close();
  connections_.clear();
  session_.offline();
}

}  // namespace

EditorCollaboration::EditorCollaboration(std::filesystem::path replica)
    : thread_([this, replica = std::move(replica)]() mutable { run(std::move(replica)); }) {}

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
  if (jobs_.size() == 16) return false;
  jobs_.push_back(std::move(job));
  wake_.notify_one();
  return true;
}

EditorView EditorCollaboration::view() {
  std::lock_guard<std::mutex> lock(mutex_);
  return view_;
}

SceneLanding EditorCollaboration::take_scene() {
  std::lock_guard<std::mutex> lock(mutex_);
  return std::move(landing_);
}

void EditorCollaboration::run(std::filesystem::path replica) {
  Worker worker(std::move(replica));
  for (;;) {
    std::deque<EditorJob> jobs;
    bool stop = false;
    {
      std::unique_lock<std::mutex> lock(mutex_);
      wake_.wait_for(lock, std::chrono::milliseconds(25), [&] { return stop_ || !jobs_.empty(); });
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

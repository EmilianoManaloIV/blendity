// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_installer.h"
#include "../../core/json.h"
#include "../../core/net.h"

#include <algorithm>
#include <array>
#include <ctime>
#include <iterator>
#include <mutex>
#include <set>
#include <sstream>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <map>
#include <stdexcept>

namespace bl::ll125 {
namespace {
namespace disk = std::filesystem;
using Path = disk::path;
using Version = std::array<int, 3>;

void require(bool valid, const std::string &message) {
  if (!valid) throw std::runtime_error(message);
}

Version number(const std::string &s, bool unity = false) {
  Version v{};
  const char *p = s.data(), *end = p + s.size();
  for (int i = 0; i < 3; ++i) {
    const auto parsed = std::from_chars(p, end, v[i]);
    require(parsed.ec == std::errc{} && v[i] >= 0, "Invalid version: " + s);
    p = parsed.ptr;
    if (i >= 1 && p == end) return v;
    if (unity && i == 2 && p != end && std::strchr("abfp", *p)) return v;
    require(i < 2 && p != end && *p++ == '.', "Invalid version: " + s);
  }
  return v;
}

std::string field(const std::string &text, const std::string &key) {
  size_t pos = 0;
  while (pos < text.size()) {
    const size_t end = text.find('\n', pos);
    const std::string line = text.substr(pos, end - pos);
    const size_t start = line.find_first_not_of(" \t");
    if (start != std::string::npos && line.compare(start, key.size(), key) == 0) {
      const size_t eq = line.find_first_not_of(" \t", start + key.size());
      if (eq != std::string::npos && (line[eq] == '=' || line[eq] == ':')) {
        size_t value = line.find_first_not_of(" \t\"", eq + 1);
        if (key == "config/features") {
          const std::string marker = "PackedStringArray(\"";
          require(value != std::string::npos && line.compare(value, marker.size(), marker) == 0, "Invalid Godot features");
          value += marker.size();
          require(line.find('"', value) > value && line.find('"', value) != std::string::npos, "Invalid Godot feature version");
        }
        if (value != std::string::npos) return line.substr(value, line.find_first_of("\" \t\r,", value) - value);
      }
    }
    if (end == std::string::npos) break;
    pos = end + 1;
  }
  return "";
}

Json object(const std::string &text) {
  JsonParser parser{text.data(), text.data() + text.size()};
  if (text.compare(0, 3, "\xef\xbb\xbf") == 0) parser.p += 3;
  Json j = parser.value();
  parser.ws();
  require(parser.ok && parser.p == parser.e && j.type == Json::Obj, "Invalid project or package JSON");
  return j;
}

std::string read_bytes(const Path &path) {
  require(disk::is_regular_file(disk::symlink_status(path)), "Expected a regular file: " + path.u8string());
  const auto size = disk::file_size(path);
  require(size <= 64 * 1024 * 1024, "Oversized bridge file: " + path.u8string());
  std::string bytes(size, '\0');
  std::ifstream in(path, std::ios::binary);
  require(bool(in.read(bytes.data(), bytes.size())), "Cannot read " + path.u8string());
  return bytes;
}

void write_bytes(const Path &path, const std::string &bytes) {
  disk::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out.write(bytes.data(), bytes.size());
  out.close();
  require(bool(out) && read_bytes(path) == bytes, "Cannot save " + path.u8string());
}

// Refuse redirected or shared files before changing any project data.
bool present(const Path &root, const Path &relative) {
  Path path = root;
  for (const Path &part : relative) {
    path /= part;
    const auto status = disk::symlink_status(path);
    if (!disk::exists(status)) return false;
    require(!disk::is_symlink(status) && disk::canonical(path) == path, "Redirected bridge path: " + path.u8string());
  }
  require(disk::is_regular_file(path) && disk::hard_link_count(path) == 1, "Unsafe target: " + path.u8string());
  return true;
}

struct Change {
  Path relative;
  std::string before, after;
  bool existed;
  bool erase = false;
};

struct Snapshot {
  Path folder;
  std::string version, host, date, digest;
  std::map<Path, std::string> files, added;
};

std::string identity(const Path &root, const std::string &engine) {
  return "Blendity bridge 1 " + engine + " " + net::sha256(root.generic_u8string());
}

std::string utc_now() {
  const auto stamp = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
  std::tm utc{};
#ifdef _WIN32
  gmtime_s(&utc, &stamp);
#else
  gmtime_r(&stamp, &utc);
#endif
  char date[32]{};
  std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M:%S UTC", &utc);
  return date;
}

std::string checksum(const Path &path) {
  return net::sha256(read_bytes(path));
}

Path saved_path(const Path &relative) {
  return Path(relative).concat(".bak");
}

void check_relative(const Path &file) {
  const auto name = file.generic_u8string();
  require(!name.empty() && !file.has_root_path() && name.find_first_of(":\t\r\n\\") == std::string::npos,
          "Unexpected backup filename.");
  for (const auto &part : file) require(part != ".." && part != "." && !part.empty(), "Invalid backup path.");
}

std::vector<Snapshot> history(const Path &root, const std::string &engine) {
  std::vector<Snapshot> saved;
  if (!disk::exists(root)) return saved;
  const std::string prefix = ".blendity-bridge-backup-";
  for (const auto &dir : disk::directory_iterator(root)) {
    const auto name = dir.path().filename().u8string();
    if (name.find(prefix) != 0 || name.find_first_not_of("0123456789", prefix.size()) != std::string::npos) continue;
    if (!disk::is_directory(dir.symlink_status()) || disk::canonical(dir.path()) != dir.path()) continue;
    // Incomplete old installations are recovery evidence, never restore targets.
    if (present(dir.path(), "protected.txt")) continue;
    if (!present(dir.path(), "completed.txt") || !present(dir.path(), "snapshot.txt")) continue;
    const auto body = read_bytes(dir.path() / "snapshot.txt");
    Snapshot item{};
    item.digest = net::sha256(body);
    if (read_bytes(dir.path() / "completed.txt") != item.digest) continue;
    std::istringstream in(body);
    std::string line;
    if (!std::getline(in, line) || line != identity(root, engine)) continue;
    if (!std::getline(in, item.host) || !std::getline(in, item.version) || !std::getline(in, item.date)) continue;
    item.folder = dir.path();
    while (std::getline(in, line)) {
      const auto split = line.find('\t', 1);
      require(split != std::string::npos && (line[0] == '+' || line[0] == '='), "Incomplete backup manifest.");
      const auto file = disk::u8path(line.substr(split + 1));
      check_relative(file);
      (line[0] == '+' ? item.added : item.files)[file] = line.substr(1, split - 1);
    }
    if (!item.files.empty()) saved.push_back(std::move(item));
  }
  std::sort(saved.begin(), saved.end(), [](const Snapshot &a, const Snapshot &b) {
    return a.folder.filename() > b.folder.filename();
  });
  return saved;
}

// Prune only files this installer created. Never recursively delete a directory
// that might contain extra work, redirected paths or an unrelated backup.
void prune(const Path &root, const std::string &engine) {
  const auto items = history(root, engine);
  if (items.size() <= 5) return;
  for (size_t i = 0; i < 5; ++i) {
    for (const auto &entry : items[i].files) {
      const auto path = saved_path(entry.first);
      require(present(items[i].folder, path) && checksum(items[i].folder / path) == entry.second,
              "Keeping older versions because a newer backup is incomplete.");
    }
  }
  for (size_t i = 5; i < items.size(); ++i) {
    const auto &item = items[i];
    std::set<Path> folders;
    for (const auto &entry : item.files) {
      const auto path = saved_path(entry.first);
      require(present(item.folder, path) && checksum(item.folder / path) == entry.second, "Backup has changed.");
      for (Path p = path.parent_path(); !p.empty(); p = p.parent_path()) folders.insert(p);
    }
    require(present(item.folder, "rollback.txt"), "Missing rollback receipt.");
    disk::remove(item.folder / "completed.txt");
    for (const auto &entry : item.files) disk::remove(item.folder / saved_path(entry.first));
    disk::remove(item.folder / "snapshot.txt");
    disk::remove(item.folder / "rollback.txt");
    std::error_code ec;
    for (auto it = folders.rbegin(); it != folders.rend(); ++it) disk::remove(item.folder / *it, ec);
    disk::remove(item.folder, ec);
  }
}

std::string snapshot(const Path &root, const Path &dest, const Path &backup, const std::string &engine,
                     const std::string &declared, const std::string &installed, const std::vector<Change> &changes) {
  std::string body = identity(root, engine) + "\n" + declared + "\n" + installed + "\n" + utc_now() + "\n";
  std::map<Path, std::string> hashes;
  if (disk::exists(root / dest)) {
    require(disk::canonical(root / dest) == root / dest && disk::is_directory(disk::symlink_status(root / dest)),
            "Cannot back up redirected package.");
    for (const auto &f : disk::recursive_directory_iterator(root / dest)) {
      const auto relative = f.path().lexically_relative(root);
      check_relative(relative);
      require(!f.is_symlink() && disk::canonical(f.path()) == f.path(), "Cannot back up redirected package content.");
      if (f.is_directory()) continue;
      require(present(root, relative), "Package changed during backup.");
      const auto bytes = read_bytes(f.path());
      write_bytes(backup / saved_path(relative), bytes);
      hashes[relative] = net::sha256(bytes);
    }
  }
  for (const auto &change : changes) {
    if (change.existed) {
      const auto digest = net::sha256(change.before);
      if (hashes.count(change.relative)) require(hashes.at(change.relative) == digest, "Package changed during backup.");
      else {
        write_bytes(backup / saved_path(change.relative), change.before);
        hashes[change.relative] = digest;
      }
    } else body += "+" + net::sha256(change.after) + "\t" + change.relative.generic_u8string() + "\n";
  }
  for (const auto &entry : hashes) {
    require(checksum(backup / saved_path(entry.first)) == entry.second && checksum(root / entry.first) == entry.second,
            "Backup verification failed. Installation stopped.");
    body += "=" + entry.second + "\t" + entry.first.generic_u8string() + "\n";
  }
  write_bytes(backup / "snapshot.txt", body);
  return net::sha256(body);
}


BridgeResult apply(const Path &root, const std::vector<Change> &changes, std::string report, const std::function<bool()> &activate,
                   const Path &dest, const std::string &engine, const std::string &host, const std::string &installed,
                   bool recoverable) {
  const bool prior_package = disk::exists(root / dest);
  std::string digest;
  Path backup;
  size_t written = 0;
  std::vector<Path> created;
  if (!changes.empty()) {
    backup = root / (".blendity-bridge-backup-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));
    require(disk::create_directory(backup), "Cannot reserve bridge backup");
    std::string inventory;
    for (const auto &c : changes) {
      inventory += (c.existed ? "restore " : "remove ") + c.relative.generic_u8string() + "\n";
    }
    write_bytes(backup / "rollback.txt", inventory);
    digest = snapshot(root, dest, backup, engine, host, installed, changes);
    if (prior_package && !recoverable) {
      write_bytes(backup / "protected.txt", "Incomplete prior package. Preserve these files for manual recovery.\n");
      report += " | Incomplete prior installation kept for manual recovery";
    }
    report += " | Backup " + backup.u8string();
  }
  try {
    for (const auto &c : changes) {
      require(present(root, c.relative) == c.existed && (!c.existed || read_bytes(root / c.relative) == c.before),
              "Project changed during installation");
      Path parent = root;
      for (const auto &part : c.relative.parent_path()) {
        parent /= part;
        if (disk::create_directory(parent)) created.push_back(parent);
      }
      ++written;
      if (c.erase) require(disk::remove(root / c.relative), "Cannot remove superseded bridge file.");
      else write_bytes(root / c.relative, c.after);
    }
    require(!activate || activate(), "Bridge activation failed");
    if (!digest.empty() && prior_package) {
      write_bytes(backup / "completed.txt", digest);
      try {
        if (recoverable) prune(root, engine);
      } catch (const std::exception &e) {
        report += " | Backup cleanup deferred. " + std::string(e.what());
      }
    }
    return {true, report};
  } catch (const std::exception &e) {
    bool restored = true;
    while (written) {
      const auto &c = changes[--written];
      try {
        if (c.existed)
          write_bytes(root / c.relative, c.before);
        else
          disk::remove(root / c.relative);
      } catch (const std::exception &) {
        restored = false;
      }
    }
    for (auto it = created.rbegin(); it != created.rend(); ++it) {
      std::error_code ec;
      disk::remove(*it, ec);  // Only empty directories created during this attempt.
      if (ec) restored = false;
    }
    return {false, std::string(e.what()) + (restored ? " | File changes rolled back | " : " | Restore manually | ") + report};
  }
}

static std::string godot_enable(std::string text) {
  const std::string plugin = "\"res://addons/blendity_livelink/plugin.cfg\"";
  const std::string prefix = "enabled=PackedStringArray(";
  size_t section = std::string::npos, key = std::string::npos;
  bool inside = false;
  for (size_t pos = 0; pos < text.size();) {
    const size_t end = text.find('\n', pos);
    auto line = text.substr(pos, end - pos);
    const auto start = line.find_first_not_of(" \t");
    line.erase(0, start);
    line.erase(line.find_last_not_of(" \t\r") + 1);
    if (!line.empty() && line.front() == '[') {
      inside = line == "[editor_plugins]";
      if (inside) {
        require(section == std::string::npos, "Duplicate Godot plugin section");
        section = end == std::string::npos ? text.size() : end;
      }
    } else if (inside && line.rfind("enabled", 0) == 0) {
      require(key == std::string::npos && line.rfind(prefix, 0) == 0 && line.back() == ')', "Review nonstandard Godot plugin list first");
      key = pos + start + prefix.size();
      if (line.find(plugin) != std::string::npos) return text;
    }
    if (end == std::string::npos) break;
    pos = end + 1;
  }
  if (key != std::string::npos) return text.insert(key, plugin + (text[key] == ')' ? "" : ", "));
  if (section == std::string::npos) {
    if (!text.empty() && text.back() != '\n') text += "\n";
    text += "\n[editor_plugins]";
    section = text.size();
  }
  if (section == text.size()) text += "\n";
  return text.insert(section + 1, "\n" + prefix + plugin + ")\n");
}
static std::string unreal_enable(std::string text) {
  const size_t named = text.find("\"BlendityLiveLink\"");
  if (named != std::string::npos) {  // (listed: its "Enabled" in the same entry turned on)
    const size_t end = text.find('}', named), en = text.find("\"Enabled\"", named);
    const size_t off = en == std::string::npos || en > end ? std::string::npos : text.find("false", en);
    if (off != std::string::npos && off < end) {
      const auto colon = text.find(':', en);
      if (colon != std::string::npos && text.find_first_not_of(" \t\r\n", colon + 1) == off) text.replace(off, 5, "true");
    }
    return text;
  }
  const std::string entry = "{\n\t\t\t\"Name\": \"BlendityLiveLink\",\n\t\t\t\"Enabled\": true\n\t\t}";
  const size_t key = text.find("\"Plugins\"");
  if (key != std::string::npos) {
    const size_t open = text.find('[', key);
    const size_t after = text.find_first_not_of(" \t\r\n", open + 1);
    const bool empty = after != std::string::npos && text[after] == ']';
    return text.insert(open + 1, "\n\t\t" + entry + (empty ? "\n\t" : ","));
  }
  const size_t close = text.rfind('}');
  if (close == std::string::npos) return text;
  size_t last = text.find_last_not_of(" \t\r\n", close - 1);
  const bool comma = last != std::string::npos && text[last] != '{';
  return text.insert(last + 1, std::string(comma ? "," : "") + "\n\t\"Plugins\": [\n\t\t" + entry + "\n\t]");
}

std::string package_version(const std::string &engine, const std::string &text) {
  if (engine == "unity") {
    auto j = object(text);
    require(j["name"].str == "com.blendity.livelink", "Unexpected Unity package");
    return j["version"].str;
  }
  if (engine == "unreal") {
    auto j = object(text);
    require(j["FriendlyName"].str == "Blendity Live Link", "Unexpected Unreal plugin");
    return j["VersionName"].str;
  }
  require(engine == "godot" ? field(text, "script") == "plugin.gd" : field(text, "id") == "blendity_livelink", "Unexpected bridge manifest");
  return field(text, "version");
}

// A partially written descriptor must not strand the artist without a restore
// action. An intact descriptor naming a different package is still a conflict.
std::string installed_version(const std::string &engine, const std::string &text) {
  std::string version;
  if (engine == "unity" || engine == "unreal") {
    Json j;
    try {
      j = object(text);
    } catch (const std::runtime_error &) {
      return "damaged";
    }
    const bool unity = engine == "unity";
    const auto name = j[unity ? "name" : "FriendlyName"].str;
    if (name.empty()) return "damaged";
    require(name == (unity ? "com.blendity.livelink" : "Blendity Live Link"), "Unexpected installed package.");
    version = j[unity ? "version" : "VersionName"].str;
  } else {
    const auto name = field(text, engine == "godot" ? "script" : "id");
    if (name.empty()) return "damaged";
    require(name == (engine == "godot" ? "plugin.gd" : "blendity_livelink"), "Unexpected installed package.");
    version = field(text, "version");
  }
  try {
    number(version);
  } catch (const std::runtime_error &) {
    return "damaged";
  }
  return version;
}

}  // namespace

std::vector<BridgeBackup> bridge_history(const std::string &project, const std::string &engine) try {
  std::vector<BridgeBackup> items;
  if (project.empty()) return items;
  const auto root = disk::canonical(disk::u8path(project));
  for (const auto &item : history(root, engine)) {
    items.push_back({item.folder.filename().u8string() + "-" + item.digest,
                     item.version + "  |  " + item.date + "  |  " + item.digest.substr(0, 8)});
  }
  return items;
} catch (const std::exception &) {
  return {};
}

BridgeResult install_bridge(const std::string &bridges, const std::string &engine, const std::string &project, BridgeAction action,
                            const std::string &version, const std::function<bool()> &activate, const BridgeResult *review) {
  return install_bridge(bridges, engine, project, action, version, activate, review, "");
}

BridgeResult install_bridge(const std::string &bridges, const std::string &engine, const std::string &project, BridgeAction action,
                            const std::string &version, const std::function<bool()> &activate, const BridgeResult *review,
                            const std::string &backup_id) try {
  static std::mutex installer;
  const std::lock_guard<std::mutex> guard(installer);
  require(!project.empty() && !bridges.empty(), "Choose a project and a bridge source");
  if (review)
    require(review->ok && !review->plan_digest.empty() && disk::u8path(project).is_absolute() && disk::is_directory(disk::u8path(project)),
            "Choose an existing destination and preview again.");
  Path root = disk::absolute(disk::u8path(project));
  Path dest, manifest, entry, settings;
  std::string declared, original, enabled, minimum;
  if (engine == "blender") {
    dest = "blendity_livelink";
    manifest = "blender_manifest.toml";
    entry = "__init__.py";
    declared = version;
    require(!declared.empty(), "Unknown Blender version");
  } else {
    if (engine == "unity")
      require(disk::is_directory(root / "Assets") && disk::is_directory(root / "ProjectSettings"), project + " isn't a Unity project");
    root = disk::canonical(root);
    if (engine == "unity") {
      dest = "Packages/com.blendity.livelink";
      manifest = "package.json";
      entry = "Editor/LiveLinkClient.cs";
      require(!disk::exists(root / "Assets/BlendityLiveLink"), "Assets/BlendityLiveLink already present. Use Unity to review the imported package.");
      if (!disk::exists(root / dest) && present(root, "Packages/manifest.json")) {
        const auto dependencies = object(read_bytes(root / "Packages/manifest.json"));
        const auto &external = dependencies["dependencies"]["com.blendity.livelink"];
        require(external.type == Json::Null, "Unity already references com.blendity.livelink " + external.str + ". Review it in Package Manager.");
      }
      const Path info = "ProjectSettings/ProjectVersion.txt";
      if (present(root, info)) {
        declared = field(read_bytes(root / info), "m_EditorVersion");
        require(!declared.empty(), "Missing Unity editor version");
      }
    } else if (engine == "godot") {
      dest = "addons/blendity_livelink";
      manifest = "plugin.cfg";
      entry = "plugin.gd";
      minimum = "4.2";
      settings = "project.godot";
      require(present(root, settings), "Choose a Godot project");
      original = read_bytes(root / settings);
      require(field(original, "config_version") == "5", "Expected a Godot 4 project");
      declared = field(original, "config/features");
      enabled = godot_enable(original);
    } else {
      require(engine == "unreal", "Unknown bridge");
      dest = "Plugins/BlendityLiveLink";
      manifest = "BlendityLiveLink.uplugin";
      entry = "Source/BlendityLiveLink/Private/BlendityLinkProtocol.cpp";
      minimum = "5.3";
      for (const auto &item : disk::directory_iterator(root)) {
        auto ext = item.path().extension().u8string();
        for (char &ch : ext)
          if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        if (ext != ".uproject") continue;
        require(settings.empty(), "Multiple Unreal projects in folder");
        settings = item.path().filename();
      }
      require(!settings.empty() && present(root, settings), "Choose an Unreal project");
      original = read_bytes(root / settings);
      auto j = object(original);
      declared = j["EngineAssociation"].str;
      require(j["Plugins"].type == Json::Null || j["Plugins"].type == Json::Arr, "Invalid Plugins list");
      bool already_enabled = false;
      for (const auto &plugin : j["Plugins"].arr)
        if (plugin["Name"].str == "BlendityLiveLink") already_enabled = plugin["Enabled"].b;
      enabled = already_enabled ? original : unreal_enable(original);
      int matches = 0;
      auto updated = object(enabled);
      for (const auto &plugin : updated["Plugins"].arr) {
        if (plugin["Name"].str != "BlendityLiveLink") continue;
        require(plugin["Enabled"].b, "Enable BlendityLiveLink in the Unreal project first");
        ++matches;
      }
      require(matches == 1, "Expected one BlendityLiveLink plugin entry");
    }
  }
  const Path source = disk::u8path(bridges) / engine / (engine == "unity" || engine == "unreal" ? dest.filename() : dest);
  const auto metadata = read_bytes(source / manifest);
  const auto bundled = package_version(engine, metadata);
  const auto target = number(bundled);
  if (engine == "unity") minimum = object(metadata)["unity"].str;
  if (engine == "blender") minimum = field(metadata, "blender_version_min");
  const auto min_version = number(minimum);
  if (!declared.empty()) {
    const auto host = number(declared, engine == "unity");
    require(host >= min_version && (engine == "unity" || engine == "blender" || host[0] == min_version[0]),
            engine + " " + declared + " incompatible, requires " + minimum + "+");
  }

  root = disk::weakly_canonical(root);
  std::map<Path, Path> files;
  for (disk::recursive_directory_iterator it(source), end; it != end; ++it) {
    const auto name = it->path().filename().u8string();
    if (name == "__pycache__" || name.front() == '.') {
      it.disable_recursion_pending();
      continue;
    }
    require(!it->is_symlink(), "Linked file in bridge source");
    if (!it->is_directory()) files[it->path().lexically_relative(source)] = it->path();
  }
  require(files.count(entry) && files.count(manifest), "Incomplete bridge source");
  const Path replay = disk::u8path(bridges) / "../tests/fixtures/livelink_stream.bin";
  if (engine == "unreal" && disk::is_regular_file(replay)) files["Resources/livelink_stream.bin"] = replay;
  // Hash the same buffers used to build the write plan. Fixed-width field
  // hashes preserve boundaries even for binary files and arbitrary paths.
  const bool bind = action == BridgeAction::Preview || review;
  std::string inputs;
  if (bind) {
    inputs = net::sha256(root.generic_u8string()) + net::sha256(engine) + net::sha256(declared) + net::sha256(bundled);
    inputs += net::sha256(settings.generic_u8string()) + net::sha256(original) + net::sha256(enabled);
  }
  std::vector<Change> changes;
  size_t replacements = 0;
  for (const auto &file : files) {
    const auto relative = dest / file.first;
    const bool exists = present(root, relative);
    auto before = exists ? read_bytes(root / relative) : "";
    auto after = read_bytes(file.second);
    if (bind) {
      inputs += net::sha256(relative.generic_u8string());
      inputs += exists ? '1' : '0';
      inputs += net::sha256(before) + net::sha256(after);
    }
    if (exists && before == after) continue;
    replacements += exists;
    changes.push_back({relative, std::move(before), std::move(after), exists});
  }
  std::string installed = "none", state = "missing";
  if (present(root, dest / manifest)) {
    installed = installed_version(engine, read_bytes(root / dest / manifest));
    if (installed == "damaged") state = "modified";
    else {
      const auto old = number(installed);
      state = old < target ? "older" : old > target ? "newer" : changes.empty() ? "current" : "modified";
    }
  } else if (replacements || disk::exists(root / dest))
    state = "modified";
  std::string report = engine + " " + (declared.empty() ? "unknown" : declared) + " | " + state + " " + installed + " -> " + bundled + " | add " +
                       std::to_string(changes.size() - replacements) + ", replace " + std::to_string(replacements);
  if (original != enabled) {
    changes.push_back({settings, original, enabled, true});
    report += " | enable in " + settings.u8string();
  }
  report += " | " + (root / dest).u8string();
  if (action == BridgeAction::Preview) return {true, report, net::sha256(inputs)};
  if (review)
    require(review->message == report && review->plan_digest == net::sha256(inputs),
            "Bridge or destination changed. Preview again.");
  const bool recoverable = installed != "none" && installed != "damaged" && present(root, dest / entry);
  if (action == BridgeAction::Restore) {
    const auto backups = history(root, engine);
    require(!backups.empty(), "No previous installation for this project.");
    const auto found = std::find_if(backups.begin(), backups.end(), [&](const Snapshot &item) {
      return backup_id.empty() || item.folder.filename().u8string() + "-" + item.digest == backup_id;
    });
    require(found != backups.end(), "Backup selection changed. Preview again.");
    const auto &saved = *found;
    require(saved.host == declared, "This backup belongs to a different engine version.");
    require(saved.files.count(dest / manifest) && saved.files.count(dest / entry), "Incomplete package backup.");
    changes.clear();
    // Restore the package, preserving unrelated project settings and external files.
    const auto inside = [&](const Path &file) {
      const auto relative = file.lexically_relative(dest);
      return !relative.empty() && *relative.begin() != ".." && relative != ".";
    };
    for (const auto &entry_file : saved.files) {
      const auto &file = entry_file.first;
      if (file == settings) continue;
      require(inside(file) && present(saved.folder, saved_path(file)), "Unexpected or missing backup content.");
      auto bytes = read_bytes(saved.folder / saved_path(file));
      require(net::sha256(bytes) == entry_file.second, "Backup verification failed. Project left unchanged.");
      const bool exists = present(root, file);
      auto before = exists ? read_bytes(root / file) : "";
      if (!exists || before != bytes) changes.push_back({file, std::move(before), std::move(bytes), exists});
    }
    // Older restores may span several upgrades. Remove only known installer additions.
    std::set<Path> removed;
    for (auto it = backups.begin(); it != std::next(found); ++it) {
      for (const auto &addition : it->added) {
        const auto &file = addition.first;
        if (saved.files.count(file) || !removed.insert(file).second) continue;
        require(inside(file), "Unexpected backup path.");
        if (!present(root, file)) continue;
        auto bytes = read_bytes(root / file);
        if (net::sha256(bytes) == addition.second)
          changes.push_back({file, std::move(bytes), "", true, true});
        // A later edit breaks the installation receipt. Preserve that file in place.
      }
    }
    return apply(root, changes, "Restored " + engine + " " + saved.version + " | " + saved.date, activate,
                 dest, engine, declared, installed, recoverable);
  }
  require(state != "newer", "Downgrade blocked | " + report);
  require(action == BridgeAction::Replace || state == "current" || state == "missing",
          "Review local edits first. To back up and overwrite use livelink install replace " + engine + " | " + report);
  if (!disk::exists(root)) disk::create_directories(root);
  return apply(root, changes, report, activate, dest, engine, declared, installed, recoverable);
} catch (const std::exception &e) {
  return {false, e.what()};
}

}  // namespace bl::ll125

// SPDX-License-Identifier: GPL-2.0-or-later
#include "ll125_installer.h"
#include "../../core/json.h"

#include <array>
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
};

BridgeResult apply(const Path &root, const std::vector<Change> &changes, std::string report, const std::function<bool()> &activate) {
  Path backup;
  size_t written = 0;
  std::vector<Path> created;
  if (!changes.empty()) {
    backup = root / (".blendity-bridge-backup-" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()));
    require(disk::create_directory(backup), "Cannot reserve bridge backup");
    std::string inventory;
    for (const auto &c : changes) {
      inventory += (c.existed ? "restore " : "remove ") + c.relative.generic_u8string() + "\n";
      if (c.existed) write_bytes((backup / c.relative).concat(".bak"), c.before);
    }
    write_bytes(backup / "rollback.txt", inventory);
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
      write_bytes(root / c.relative, c.after);
    }
    require(!activate || activate(), "Bridge activation failed");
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

}  // namespace

BridgeResult install_bridge(const std::string &bridges, const std::string &engine, const std::string &project, BridgeAction action,
                            const std::string &version, const std::function<bool()> &activate) try {
  require(!project.empty() && !bridges.empty(), "Choose a project and a bridge source");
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
  std::vector<Change> changes;
  size_t replacements = 0;
  for (const auto &file : files) {
    const auto relative = dest / file.first;
    const bool exists = present(root, relative);
    auto before = exists ? read_bytes(root / relative) : "";
    auto after = read_bytes(file.second);
    if (exists && before == after) continue;
    replacements += exists;
    changes.push_back({relative, std::move(before), std::move(after), exists});
  }
  std::string installed = "none", state = "missing";
  if (present(root, dest / manifest)) {
    installed = package_version(engine, read_bytes(root / dest / manifest));
    const auto old = number(installed);
    state = old < target ? "older" : old > target ? "newer" : changes.empty() ? "current" : "modified";
  } else if (replacements || disk::exists(root / dest))
    state = "modified";
  std::string report = engine + " " + (declared.empty() ? "unknown" : declared) + " | " + state + " " + installed + " -> " + bundled + " | add " +
                       std::to_string(changes.size() - replacements) + ", replace " + std::to_string(replacements);
  if (original != enabled) {
    changes.push_back({settings, original, enabled, true});
    report += " | enable in " + settings.u8string();
  }
  report += " | " + (root / dest).u8string();
  if (action == BridgeAction::Preview) return {true, report};
  require(state != "newer", "Downgrade blocked | " + report);
  require(action == BridgeAction::Replace || state == "current" || state == "missing",
          "Review local edits first. To back up and overwrite use livelink install replace " + engine + " | " + report);
  if (!disk::exists(root)) disk::create_directories(root);
  return apply(root, changes, report, activate);
} catch (const std::exception &e) {
  return {false, e.what()};
}

}  // namespace bl::ll125

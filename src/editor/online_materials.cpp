// SPDX-License-Identifier: GPL-2.0-or-later
// Opt-in ambientCG v3 material import (ADR 0189). No response supplies a local path.
#include "online_materials.h"
#include "editor.h"
#include "../core/command_capture.h"
#include "../core/json.h"
#include "../core/net.h"
#include "../scene/unity_package.h"

#include <algorithm>
#include <filesystem>
#include <cstdio>
#include <map>
#include <cstring>
#include <chrono>
#include <future>

namespace bl::online {
namespace {
constexpr size_t mib = 1024 * 1024, package_limit = 40 * mib;
constexpr char letters[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr char media[] = "https://acg-media.struffelproductions.com/file/ambientCG-Web/media/thumbnail/128-PNG/";
constexpr char cdn[] = "https://acg-download.struffelproductions.com/file/ambientCG-Web/download/";
bool valid_id(const std::string &id) {
  return !id.empty() && id.size() <= 64 && id.find_first_not_of(letters) == std::string::npos;
}
std::string package(const std::string &id) { return id + "_1K-PNG.zip"; }
std::string url(const std::string &id) { return "https://ambientcg.com/get?file=" + package(id); }

Reply request(const std::string &address, size_t limit, const std::atomic<bool> &stop) {
#ifdef _WIN32
  const auto curl = sys::find_executable("curl");
#else
  const std::string curl = "/usr/bin/curl";
#endif
  if (curl.empty()) return {};
  // No config, globbing or automatic redirects. Keep status separate from arbitrary binary data.
  const int seconds = limit > mib ? 60 : 10;
  auto r = sys::run_captured({curl, "-q", "-sS", "--globoff", "--proto", "=https", "--connect-timeout", "6",
                              "--max-time", std::to_string(seconds), "--max-filesize", std::to_string(limit),
                              "--user-agent", "Blendity/OnlineMaterials", "--write-out", "\\n%{http_code}\\n%{redirect_url}", address},
                             {}, &stop, seconds + 2, limit + 2048);
  auto &s = r.stdout_bytes;
  size_t last = s.rfind('\n');
  if (r.exit_code || r.truncated || last == std::string::npos || last < 4 || s[last-4] != '\n' || last-4 > limit) return {};
  auto code = s.substr(last-3, 3);
  Reply out;
  out.status = code == "200" ? 200 : code == "302" || code == "307" ? 302 : 0;
  out.redirect = s.substr(last+1);
  s.resize(last-4);
  out.body = std::move(s);
  return out;
}

uint32_t be(const std::string &s, size_t p) {
  uint32_t v = 0;
  for (int i = 0; i < 4; i++) v = (v << 8) | uint8_t(s[p+i]);
  return v;
}

// Check dimensions, framing and decompressed size before using the general image decoder.
// Strip ancillary chunks so profiles and metadata cannot trigger other parsers on later loads.
bool png(std::string &s, unsigned side, Bitmap &image) {
  if (s.size() < 45 || s.compare(0, 8, "\x89PNG\r\n\x1a\n") || s.compare(12, 4, "IHDR")) return false;
  const auto width = be(s,16), height = be(s,20);
  if (!width || !height || std::max(width,height) != side || (side == 128 && width != height)) return false;
  std::string clean = s.substr(0, 8);
  std::vector<uint8_t> compressed, raw;
  for (size_t p = 8; p + 12 <= s.size();) {
    size_t n = be(s, p);
    if (n > s.size()-p-12 || crc32(s.substr(p+4, n+4)) != be(s, p+8+n)) return false;
    auto tag = s.substr(p+4, 4);
    if (tag == "IHDR") {
      if (p != 8 || n != 13 ||
          (s[24] != 8 && s[24] != 16) || (s[25] != 0 && s[25] != 2 && s[25] != 4 && s[25] != 6) ||
          s[26] || s[27] || s[28]) return false;
    } else if (tag == "IDAT") {
      compressed.insert(compressed.end(), s.begin()+p+8, s.begin()+p+8+n);
    } else if (tag == "IEND") {
      if (n || p+12 != s.size() || compressed.empty() ||
          !zlib_inflate(compressed.data(), compressed.size(), raw, true, (8*width+1)*height)) return false;
      clean.append(s, p, 12);
      std::string error;
      if (!decode_image_own(clean, image, error) || image.rgba8.size() != width*height*4) return false;
      s = std::move(clean);
      return true;
    } else if (!(tag[0] & 32) && tag != "PLTE") return false;
    if (tag == "IHDR" || tag == "IDAT") clean.append(s, p, n+12);
    p += n+12;
  }
  return false;
}

using Maps = std::map<std::string, std::string>;
bool extract(const std::string &s, const std::string &id, Maps &maps) {
  // Single disk ZIP, bounded central directory. Only exact known members ever leave memory.
  if (s.size() < 22 || s.size() > package_limit) return false;
  auto word = [&](size_t p) { return uint32_t(uint8_t(s[p])) | (uint32_t(uint8_t(s[p+1])) << 8); };
  auto dword = [&](size_t p) { return word(p) | (word(p+2) << 16); };
  size_t end = s.rfind("PK\x05\x06");
  if (end == std::string::npos || end+22 > s.size() || end+22+word(end+20) != s.size() ||
      dword(end+4) || word(end+8) != word(end+10) || word(end+10) > 128) return false;
  size_t start = dword(end+16), p = start;
  if (start > end || dword(end+12) != end-start) return false;
  for (unsigned i = 0; i < word(end+10); ++i) {
    if (p+46 > end || dword(p) != 0x02014b50) return false;
    size_t name = word(p+28), next = p+46+name+word(p+30)+word(p+32);
    if (next > end) return false;
    for (std::string key : {"Color", "NormalGL", "Roughness", "Metalness"}) {
      auto expected = id + "_1K-PNG_" + key + ".png";
      if (s.compare(p+46, name, expected)) continue;
      size_t local = dword(p+42), packed = dword(p+20), size = dword(p+24);
      if (maps.count(key) || word(p+8)&1 || size > 10*mib || local > start || local+30 > start ||
          dword(local) != 0x04034b50 || word(local+8) != word(p+10) || word(local+26) != name ||
          s.compare(local+30, name, expected)) return false;
      size_t data = local+30+name+word(local+28);
      if (data > start || packed > start-data || !size || !packed) return false;
      auto &bytes = maps[key];
      if (word(p+10) == 0 && size == packed) bytes = s.substr(data, size);
      else if (word(p+10) == 8) {
        std::vector<uint8_t> expanded;
        if (!zlib_inflate(reinterpret_cast<const uint8_t *>(s.data()+data), packed, expanded, false, size) ||
            expanded.size() != size) return false;
        bytes.assign(expanded.begin(), expanded.end());
      } else return false;
      Bitmap image;
      if (crc32(bytes) != dword(p+16) || !png(bytes, 1024, image)) return false;
    }
    p = next;
  }
  return p == end && maps.count("Color");
}
}  // namespace

Result search(const std::string &query, int offset, const Get &get) {
  if (offset < 0 || offset > 100000 || query.size() > 80) return {"Use up to 80 characters."};
  std::string q;
  for (unsigned char c : query) q += c && std::strchr(letters, c) ? std::string(1, char(c)) : strprintf("%%%02X", unsigned(c));
  auto reply = get("https://ambientcg.com/api/v3/assets?type=material&q=" + q + "&limit=6&offset=" +
                   std::to_string(offset) + "&include=downloads,thumbnails", mib);
  if (reply.status != 200 || reply.body.size() > mib) return {"Search failed. Check internet and curl."};
  JsonParser parser{reply.body.data(), reply.body.data()+reply.body.size()};
  auto doc = parser.value();
  const auto &items = doc["assets"];
  if (!parser.ok || items.type != Json::Arr || items.size() > 6) return {"Unexpected catalog response."};
  Result result;
  result.more = doc["totalResults"].number() > offset+6;
  for (const auto &item : items.arr) {
    Tile tile;
    tile.id = item["id"].str;
    if (!valid_id(tile.id)) continue;
    for (const auto &file : item["downloads"].arr) {
      double size = file["size"].number();
      if (file["url"].str == url(tile.id) && size > 0 && size <= package_limit) tile.bytes = size_t(size);
    }
    std::string thumb = media + tile.id + ".png";
    if (item["thumbnails"]["128-PNG"].str == thumb) {
      auto r = get(thumb, mib);
      Bitmap image;
      if (r.status == 200 && r.body.size() <= mib && png(r.body, 128, image)) {
        const auto &b = image.rgba8;
        for (size_t i = 0; i < b.size(); i += 4)
          tile.pixels.push_back(0xff000000u | (b[i]<<16) | (b[i+1]<<8) | b[i+2]);
      }
    }
    result.tiles.push_back(std::move(tile));
  }
  result.message = result.tiles.empty() ? "No matches. Try another keyword." : "Download saves a material in Assets.";
  return result;
}

Result download(const std::string &id, const std::string &project, const Get &get, const std::atomic<bool> *cancel) {
  if (!valid_id(id) || project.empty()) return {"Invalid material or project."};
  auto first = get(url(id), 64*1024);
  const std::string prefix = cdn + id + "_", suffix = "/" + package(id);
  const auto &to = first.redirect;
  if (first.status != 302 || to.size() <= prefix.size()+suffix.size() || to.size() > 512 ||
      to.compare(0, prefix.size(), prefix) || to.compare(to.size()-suffix.size(), suffix.size(), suffix) ||
      to.substr(prefix.size(), to.size()-prefix.size()-suffix.size()).find_first_not_of(std::string(letters)+"-_") != std::string::npos)
    return {"Download unavailable. Check internet and curl."};
  auto archive = get(to, package_limit);
  if (archive.status != 200) return {"Download failed or exceeded 40 MiB."};
  Maps maps;
  if (!extract(archive.body, id, maps)) return {"Unsupported or damaged 1K PNG package."};

  if (cancel && cancel->load()) return {"Canceled."};
  namespace disk = std::filesystem;
  std::error_code ec;
  auto root = disk::canonical(disk::u8path(project), ec);
  if (ec) return {"Project unavailable."};
  auto assets = root / "Assets";
  if (disk::canonical(assets, ec) != assets || ec || !disk::is_directory(assets, ec))
    return {"Assets must be a local project folder."};
  std::string name;
  disk::path dir;
  for (int i = 0; i < 1000; ++i) {
    name = "ambientCG_" + id + (i ? "_" + std::to_string(i) : "");
    dir = assets / name;
    if (disk::create_directory(dir, ec)) break;
    if (ec || i == 999) return {"Cannot create a fresh material folder."};
  }
  const auto relative = "Assets/" + name + "/";
  Material mat;
  mat.name = name;
  mat.base_color = Vec3(1.0f);
  mat.base_map = {relative + "Color.png", false};
  if (maps.count("NormalGL")) mat.normal_map = {relative + "NormalGL.png", true};
  if (maps.count("Roughness")) {
    mat.roughness = 1;
    mat.roughness_map = {relative + "Roughness.png", true};
  }
  if (maps.count("Metalness")) {
    mat.metallic = 1;
    mat.metallic_map = {relative + "Metalness.png", true};
  }
  std::vector<disk::path> created;
  auto save = [&](const std::string &file, const std::string &bytes) {
    auto path = dir / file;
    if (disk::canonical(dir, ec) != dir || ec) return false;
#ifdef _WIN32
    FILE *f = _wfopen(path.c_str(), L"wbx");
#else
    FILE *f = std::fopen(path.c_str(), "wbx");
#endif
    if (!f) return false;
    created.push_back(path);
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    return std::fclose(f) == 0 && ok;
  };
  std::string credit = id + " from ambientCG.com\nhttps://ambientcg.com/a/" + id +
                       "\nCC0 1.0 Universal\nhttps://creativecommons.org/publicdomain/zero/1.0/\n" +
                       url(id) + "\nArchive SHA-256 " + net::sha256(archive.body) + "\n";
  bool ok = save("Source.txt", credit);
  for (const auto &map : maps) ok = ok && save(map.first + ".png", map.second);
  if (!ok || !save(name + ".mat", save_material_text(mat))) {
    if (disk::canonical(dir, ec) == dir && !ec) {
      for (const auto &path : created) disk::remove(path, ec);
      disk::remove(dir, ec);
    }
    return {"Could not save all files. Check disk space."};
  }
  return {"Saved " + name, relative + name + ".mat"};
}
}  // namespace bl::online

namespace bl {
struct Editor::OnlineMaterials {
  std::string input, query, root, message;
  int offset = 0;
  online::Result page;
  std::atomic<bool> cancel{false};
  std::future<online::Result> task;
  ~OnlineMaterials() { cancel = true; }  // future joins before cancel is destroyed
};

bool Editor::downloading_material() const {
  const auto &s = online_materials_;
  return s && !s->root.empty() && s->task.valid() &&
         s->task.wait_for(std::chrono::milliseconds(0)) != std::future_status::ready;
}

void Editor::draw_online_materials(const Recti &r) {
  if (!online_materials_) online_materials_ = std::make_shared<OnlineMaterials>();
  auto &s = *online_materials_;
  auto &u = ui_;
  if (s.task.valid() && s.task.wait_for(std::chrono::milliseconds(0)) == std::future_status::ready) {
    auto result = s.task.get();
    s.message = s.cancel && result.material.empty() ? "Canceled." : result.message;
    if (!result.material.empty() && s.root == project_root_) {
      invalidate_project_listing();
      // Returning to the catalog may consume a completed save after the user left it.
      // Refresh the listing, but never replace a newer selection after cancellation.
      if (!s.cancel) {
        material_selected_ = material_asset(result.material);
        if (material_selected_) {
          material_search_.clear();
          online_materials_open_ = false;
          u.redraw = true;
          return;
        }
        s.message = "Saved, but cannot open material.";
      }
    } else if (!s.cancel && result.material.empty() && s.root.empty()) {
      s.page = std::move(result);
    }
  }
  const int pad = u.px(6), h = u.row_h(), w = std::max(0, r.w-2*pad), x = r.x+pad;
  int y = r.y+pad;
  if (u.button({x, y, u.px(96), h}, "Materials")) {
    s.cancel = true;
    online_materials_open_ = false;
    u.redraw = true;
    return;
  }
  u.label({x+u.px(104),y,std::max(0,w-u.px(104)),h}, "ambientCG  /  CC0 1.0");
  y += h+pad;
  u.label({x,y,w,h}, "Search sends keywords to ambientCG.", u.theme.text_dim);
  y += h+pad;
  auto start = [&](int offset, std::string id) {
    if (s.task.valid()) return;
    s.cancel = false;
    if (id.empty()) {
      if (offset < 0) { s.query = s.input; offset = 0; }
      s.offset = offset;
      s.page = {};
      s.root.clear();
      s.message = "Loading previews...";
    } else {
      if (version_control_mutating()) {
        s.message = "Wait for the project file operation to finish.";
        return;
      }
      s.root = project_root_;
      s.message = "Downloading " + id + "...";
    }
    try {
      s.task = std::async(std::launch::async, [query=s.query, offset, root=s.root, id, stop=&s.cancel]() -> online::Result {
        try {
          auto get = [stop](const std::string &address, size_t limit) {
            return online::request(address, limit, *stop);
          };
          return id.empty() ? online::search(query, offset, get) : online::download(id, root, get, stop);
        } catch (...) { return {"Could not process material data."}; }
      });
    } catch (...) { s.message = "Could not start worker."; }
  };
  const int field = std::max(0,w-u.px(84));
  u.text_field(u.id("online_query"), {x,y,field,h}, s.input, nullptr, "Wood, stone, fabric...");
  if (s.task.valid()) {
    if (u.button({x+field+pad,y,u.px(78),h}, "Cancel")) s.cancel = true;
    u.redraw = true;
  } else if (u.button({x+field+pad,y,u.px(78),h}, "Search")) start(-1, {});
  y += h+pad;
  if (s.offset || s.page.more) {
    if (u.button_enabled({x,y,u.px(84),h}, "Previous", s.offset > 0 && !s.task.valid(), "No earlier results."))
      start(s.offset-6, {});
    if (u.button_enabled({x+u.px(90),y,u.px(72),h}, "Next", s.page.more && !s.task.valid(), "No more results."))
      start(s.offset+6, {});
    u.label({x+u.px(168),y,std::max(0,w-u.px(168)),h}, "Page " + std::to_string(1+s.offset/6));
    y += h+pad;
  }
  u.label({x,y,w,h}, s.message);
  u.tooltip(s.message);  // Keep a clipped failure readable in a narrow dock.
  y += h+pad;
  if (y >= r.bottom() || w < u.px(140)) return;
  const int cols = std::max(1, (w-u.px(14))/u.px(160));
  const int cell = std::max(1,(w-u.px(14))/cols);
  const int side = std::min(cell-pad, u.px(128)), row = side+2*h+3*pad;
  Recti grid{x,y,w,r.bottom()-y};
  int scroll = u.begin_scroll(u.id("online_results"), grid, ((int(s.page.tiles.size())+cols-1)/cols)*row);
  for (int i = 0; i < int(s.page.tiles.size()); ++i) {
    auto &t = s.page.tiles[i];
    int left = x + i%cols*cell, top = y + i/cols*row-scroll;
    if (top+row <= y || top >= r.bottom()) continue;
    Recti pic{left+(cell-side-pad)/2,top,side,side};
    u.canvas.fill_rect(pic,u.theme.bar);
    if (t.pixels.empty()) u.label(pic,"No preview");
    else {
      auto c = pic.intersect(u.canvas.clip());
      for (int py = c.y; py < c.bottom(); ++py)
        for (int px = c.x; px < c.right(); ++px)
          u.canvas.target()->row(py)[px] = t.pixels[(py-pic.y)*128/side*128+(px-pic.x)*128/side];
    }
    u.label({left,pic.bottom(),cell-pad,h}, t.id);
    u.push_id(t.id.c_str());
    auto label = t.bytes ? strprintf("Download %.1f MiB", double(t.bytes)/1048576) : std::string("No 1K PNG");
    if (u.button_enabled({left,pic.bottom()+h+pad,cell-pad,h}, label, t.bytes && !s.task.valid(),
                         t.bytes ? "Wait for the current request." : "Requires a public 1K PNG file up to 40 MiB."))
      start(0, t.id);
    u.tooltip("Save maps, material and credit to Assets. Assign to Slot 0 separately.");
    u.pop_id();
  }
  u.end_scroll();
}
}  // namespace bl

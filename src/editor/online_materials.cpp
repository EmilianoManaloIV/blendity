// SPDX-License-Identifier: GPL-2.0-or-later
// Opt-in native materials and source-verified images (ADRs 0189 and 0195). No response supplies a local path.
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
#include <cmath>
#include <mutex>
#if defined(_WIN32)
#  ifndef NOMINMAX
#    define NOMINMAX
#  endif
#  include <windows.h>
#elif defined(__linux__)
#  include <fstream>
#endif

namespace bl::online {
// Budget the peak single-map decoder, compressed inputs and hash copies. Leave half free.
bool fits_memory(unsigned side, size_t bytes, uint64_t available) {
  if (!side || side > 8192 || !bytes || bytes > 192ull*1024*1024) return false;
  return 56ull*side*side + 5ull*bytes <= available/2;
}
namespace {
uint64_t headroom() {
#if defined(_WIN32)
  MEMORYSTATUSEX m{};
  m.dwLength = sizeof(m);
  if (GlobalMemoryStatusEx(&m)) return std::min(m.ullAvailPhys,m.ullAvailPageFile);
#elif defined(__linux__)
  // Unified cgroups can give this process much less RAM than /proc/meminfo reports.
  uint64_t max_bytes = UINT64_MAX;
  std::ifstream membership("/proc/self/cgroup");
  std::string line;
  while (std::getline(membership,line)) {
    if (line.find("0::/")!=0 || line.find("..")!=line.npos) continue;
    std::filesystem::path dir = "/sys/fs/cgroup"+line.substr(3);
    while (dir != "/sys/fs" && dir.has_parent_path() && dir!=dir.parent_path()) {
      uint64_t limit, current;
      if (std::ifstream(dir/"memory.max") >> limit && std::ifstream(dir/"memory.current") >> current)
        max_bytes = std::min(max_bytes,limit>current ? limit-current : uint64_t(0));
      dir = dir.parent_path();
    }
  }
  std::ifstream mem("/proc/meminfo");
  std::string field;
  uint64_t kb;
  while (mem >> field >> kb) {
    if (field == "MemAvailable:") return std::min(kb*1024,max_bytes);
    mem.ignore(1024,'\n');
  }
#endif
  const uint64_t total = sys::physical_memory_bytes(), used = sys::working_set_bytes();
  return total > used ? std::min<uint64_t>((total-used)/4,1024ull*1024*1024) : 0;
}
constexpr size_t mib = 1024 * 1024;
constexpr unsigned sizes[] = {1024,2048,4096,8192};
size_t transfer_limit(unsigned side) { return (side==1024 ? 40 : side==2048 ? 96 : 192)*mib; }
size_t map_limit(unsigned side) { return (side==1024 ? 10 : side==2048 ? 36 : 96)*mib; }
constexpr char letters[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
constexpr char media[] = "https://acg-media.struffelproductions.com/file/ambientCG-Web/media/thumbnail/128-PNG/";
constexpr char cdn[] = "https://acg-download.struffelproductions.com/file/ambientCG-Web/download/";
bool valid_id(const std::string &id) {
  return !id.empty() && id.size() <= 64 && id.find_first_not_of(letters) == std::string::npos;
}
std::string stem(const std::string &id, unsigned side) { return id+"_"+std::to_string(side/1024)+"K-PNG"; }
std::string package(const std::string &id, unsigned side) { return stem(id,side)+".zip"; }
std::string url(const std::string &id, unsigned side) { return "https://ambientcg.com/get?file=" + package(id,side); }

Reply request(const std::string &address, size_t limit, const std::atomic<bool> &stop) {
#ifdef _WIN32
  const auto curl = sys::find_executable("curl");
#else
  const std::string curl = "/usr/bin/curl";
#endif
  if (curl.empty()) return {};
  // No config, globbing or automatic redirects. Keep status separate from arbitrary binary data.
  const int seconds = limit > mib ? 60 : 10;
  using Clock = std::chrono::steady_clock;
  static std::mutex mutex;
  static std::map<std::string, Clock::time_point> next;
  const auto host = address.substr(0,address.find('/',8));
  {
    std::lock_guard<std::mutex> guard(mutex);
    if (Clock::now() < next[host]) return {429};
    if (host == "https://api.openverse.org") next[host] = Clock::now()+std::chrono::seconds(12);
  }
  auto r = sys::run_captured({curl, "-q", "-sS", "--globoff", "--proto", "=https", "--connect-timeout", "6",
                              "--max-time", std::to_string(seconds), "--max-filesize", std::to_string(limit),
                              "--user-agent", "Blendity/OnlineMaterials (https://github.com/EmilianoManaloIV/blendity)", "--write-out", "\\n%{http_code}\\n%{redirect_url}", address},
                             {}, &stop, seconds + 2, limit + 2048);
  auto &s = r.stdout_bytes;
  size_t last = s.rfind('\n');
  if (r.exit_code || r.truncated || last == std::string::npos || last < 4 || s[last-4] != '\n' || last-4 > limit) return {};
  auto code = s.substr(last-3, 3);
  Reply out;
  out.status = code == "429" ? 429 : code == "200" ? 200 : code == "302" || code == "307" ? 302 : 0;
  if (out.status == 429) {
    std::lock_guard<std::mutex> guard(mutex);
    next[host] = Clock::now()+std::chrono::minutes(10);
  }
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
// Strip profiles and metadata. Grayscale and RGB transparency keys are pixel data.
bool png(std::string &s, unsigned side, Bitmap &image, bool preview = false) {
  if (s.size() < 45 || s.compare(0, 8, "\x89PNG\r\n\x1a\n") || s.compare(12, 4, "IHDR")) return false;
  const auto width = be(s,16), height = be(s,20);
  if (!width || !height || std::max(width,height) != side || (preview && width != height)) return false;
  std::string clean = s.substr(0, 8);
  std::vector<uint8_t> compressed, raw;
  bool transparency = false, started = false;
  for (size_t p = 8; p + 12 <= s.size();) {
    size_t n = be(s, p);
    if (n > s.size()-p-12 || crc32(s.substr(p+4, n+4)) != be(s, p+8+n)) return false;
    auto tag = s.substr(p+4, 4);
    if (tag == "IHDR") {
      if (p != 8 || n != 13 ||
          (s[24] != 8 && s[24] != 16) || (s[25] != 0 && s[25] != 2 && s[25] != 4 && s[25] != 6) ||
          s[26] || s[27] || s[28]) return false;
    } else if (tag == "tRNS") {
      if (transparency || started || !((s[25] == 0 && n == 2) || (s[25] == 2 && n == 6))) return false;
      if (s[24] == 8)
        for (size_t i = 0; i < n; i += 2)
          if (s[p+8+i] != 0) return false;
      transparency = true;
      clean.append(s, p, n+12);
    } else if (tag == "IDAT") {
      started = true;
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
bool extract(const std::string &s, const std::string &id, unsigned side, Maps &maps) {
  // Single disk ZIP, bounded central directory. Only exact known members ever leave memory.
  if (s.size() < 22 || s.size() > transfer_limit(side)) return false;
  auto word = [&](size_t p) { return uint32_t(uint8_t(s[p])) | (uint32_t(uint8_t(s[p+1])) << 8); };
  auto dword = [&](size_t p) { return word(p) | (word(p+2) << 16); };
  size_t end = s.rfind("PK\x05\x06");
  if (end == std::string::npos || end+22 > s.size() || end+22+word(end+20) != s.size() ||
      dword(end+4) || word(end+8) != word(end+10) || word(end+10) > 128) return false;
  size_t start = dword(end+16), p = start;
  if (start > end || dword(end+12) != end-start) return false;
  unsigned width = 0, height = 0;
  size_t total = 0;
  for (unsigned i = 0; i < word(end+10); ++i) {
    if (p+46 > end || dword(p) != 0x02014b50) return false;
    size_t name = word(p+28), next = p+46+name+word(p+30)+word(p+32);
    if (next > end) return false;
    for (std::string key : {"Color", "NormalGL", "Roughness", "Metalness"}) {
      auto expected = stem(id,side) + "_" + key + ".png";
      if (s.compare(p+46, name, expected)) continue;
      size_t local = dword(p+42), packed = dword(p+20), size = dword(p+24);
      if (maps.count(key) || word(p+8)&1 || size > map_limit(side) || (total+=size)>transfer_limit(side) || local > start || local+30 > start ||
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
      if (crc32(bytes) != dword(p+16) || !png(bytes,side,image)) return false;
      if (!width) { width = be(bytes,16); height = be(bytes,20); }
      if (width != be(bytes,16) || height != be(bytes,20)) return false;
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
  if (reply.status == 429) return {"Provider limit reached. Try again later."};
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
    tile.inspected = true;
    tile.source = "https://ambientcg.com/a/"+tile.id;
    const auto ram = headroom();
    for (unsigned side : sizes) {
      for (const auto &file : item["downloads"].arr) {
        double size = file["size"].number();
        if (file["url"].str != url(tile.id,side)) continue;
        if (size > 0 && size <= transfer_limit(side) && size == std::floor(size) && fits_memory(side,size_t(size),ram))
          tile.offers.push_back({side,size_t(size),{}});
        break;
      }
    }
    if (!tile.offers.empty()) tile.bytes = tile.offers.front().bytes;
    std::string thumb = media + tile.id + ".png";
    if (item["thumbnails"]["128-PNG"].str == thumb) {
      auto r = get(thumb, mib);
      Bitmap image;
      if (r.status == 200 && r.body.size() <= mib && png(r.body, 128, image,true)) {
        const auto &b = image.rgba8;
        for (size_t i = 0; i < b.size(); i += 4)
          tile.pixels.push_back(0xff000000u | (b[i]<<16) | (b[i+1]<<8) | b[i+2]);
      }
    }
    result.tiles.push_back(std::move(tile));
  }
  result.listed = true;
  result.message = result.tiles.empty() ? "No matches. Try another keyword." : "Download saves a material in Assets.";
  return result;
}

static Result publish(const std::string &, const std::string &, const Maps &, std::string &, bool, const std::atomic<bool> *);

static Result ambient(const std::string &id, unsigned side, size_t bytes, const std::string &project,
                      const Get &get, const std::atomic<bool> *cancel) {
  if (!valid_id(id) || project.empty() || std::find(std::begin(sizes),std::end(sizes),side)==std::end(sizes) ||
      bytes>transfer_limit(side)) return {"Invalid material or project."};
  if (!fits_memory(side,bytes ? bytes : transfer_limit(side),headroom())) return {"Insufficient memory. Choose a smaller file."};
  if (cancel && cancel->load()) return {"Canceled."};
  auto first = get(url(id,side), 64*1024);
  const std::string prefix = cdn + id + "_", suffix = "/" + package(id,side);
  const auto &to = first.redirect;
  if (first.status != 302 || to.size() <= prefix.size()+suffix.size() || to.size() > 512 ||
      to.compare(0, prefix.size(), prefix) || to.compare(to.size()-suffix.size(), suffix.size(), suffix) ||
      to.substr(prefix.size(), to.size()-prefix.size()-suffix.size()).find_first_not_of(std::string(letters)+"-_") != std::string::npos)
    return {"Download unavailable. Check internet and curl."};
  if (cancel && cancel->load()) return {"Canceled."};
  auto archive = get(to, bytes ? bytes : transfer_limit(side));
  if (archive.status != 200 || (bytes && archive.body.size()!=bytes)) return {"Download failed or size changed. Search again."};
  if (!fits_memory(side,archive.body.size(),headroom())) return {"Insufficient memory. Choose a smaller file."};
  Maps maps;
  if (!extract(archive.body,id,side,maps)) return {"Unsupported or damaged PNG package or mismatched dimensions."};

  std::string credit = id + " from ambientCG.com\nhttps://ambientcg.com/a/" + id +
                       "\n" + url(id,side) + "\nArchive SHA-256 " + net::sha256(archive.body) + "\n";
  return publish("ambientCG_" + id, project, maps, credit, false, cancel);
}

Result download(const std::string &id, const std::string &project, const Get &get, const std::atomic<bool> *cancel) {
  return ambient(id,1024,0,project,get,cancel);
}

static Result publish(const std::string &base, const std::string &project, const Maps &maps, std::string &credit,
                      bool image, const std::atomic<bool> *cancel) {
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
    name = base + (i ? "_" + std::to_string(i) : "");
    dir = assets / name;
    if (disk::create_directory(dir, ec)) break;
    if (ec || i == 999) return {"Cannot create a fresh material folder."};
  }
  struct Rollback {
    const disk::path &dir;
    std::vector<disk::path> created;
    bool committed = false;
    ~Rollback() {
      if (committed) return;
      std::error_code err;
      if (disk::canonical(dir,err) != dir || err) return;
      for (const auto &path : created) disk::remove(path,err);
      disk::remove(dir,err);
    }
  } pending{dir,{}};
  pending.created.reserve(maps.size()+2);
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
  auto save = [&](const std::string &file, const std::string &bytes) {
    if (cancel && cancel->load()) return false;
    auto path = dir / file;
    if (disk::canonical(dir, ec) != dir || ec) return false;
#ifdef _WIN32
    FILE *f = _wfopen(path.c_str(), L"wbx");
#else
    FILE *f = std::fopen(path.c_str(), "wbx");
#endif
    if (!f) return false;
    pending.created.push_back(std::move(path));
    bool ok = std::fwrite(bytes.data(), 1, bytes.size(), f) == bytes.size();
    return std::fclose(f) == 0 && ok;
  };
  credit += "CC0 1.0 Universal\nhttps://creativecommons.org/publicdomain/zero/1.0/\n";
  for (const auto &map : maps)
    credit += map.first + ".png native " + std::to_string(be(map.second,16)) + "x" + std::to_string(be(map.second,20)) +
              (map.first == "Color" ? " sRGB" : " linear") + " SHA-256 " + net::sha256(map.second) + "\n";
  bool ok = save("Source.txt", credit);
  for (const auto &map : maps) ok = ok && save(map.first + ".png", map.second);
  if (!ok || (!image && !save(name + ".mat", save_material_text(mat))) || (cancel && cancel->load()))
    return {"Could not save all files. Check disk space."};
  pending.committed = true;
  if (image) {
    Result r;
    r.image = relative + "Color.png";
    r.message = "Saved image " + r.image;
    return r;
  }
  return {"Saved " + name, relative + name + ".mat"};
}
namespace {
constexpr char commons[] = "https://commons.wikimedia.org/w/index.php?curid=";
constexpr char uploads[] = "https://upload.wikimedia.org/wikipedia/commons/";
constexpr char haven[] = "https://api.polyhaven.com/";
bool safe_id(const std::string &id, Provider p) {
  return !id.empty() && id.size() <= (p == Provider::Commons ? 12 : 80) &&
         id.find_first_not_of(p == Provider::Commons ? std::string("0123456789") : std::string(letters)+"_-") == id.npos;
}
bool metadata(const Reply &reply, size_t limit, Json &out) {
  if (reply.status != 200 || reply.body.empty() || reply.body.size() > limit) return false;
  JsonParser parser{reply.body.data(), reply.body.data()+reply.body.size()};
  out = parser.value();
  parser.ws();
  return parser.ok && parser.p == parser.e && out.type == Json::Obj;
}
bool original_png(const std::string &address) {
  if (address.find(char(0)) != address.npos || address.find(uploads) != 0 || address.size() > 1024) return false;
  auto path = address.substr(std::strlen(uploads));
  if (path.size() < 10 || path[1] != '/' || path[4] != '/' || path.find('/',5) != path.npos ||
      path[0] != path[2] || !std::strchr("0123456789abcdef",path[0]) || !std::strchr("0123456789abcdef",path[3])) return false;
  auto name = path.substr(5);
  return name.find_first_not_of(std::string(letters)+"_-.%()") == name.npos && name.find("..") == name.npos &&
         to_lower(name).find("%2f") == name.npos && to_lower(name).find("%5c") == name.npos &&
         to_lower(name).substr(name.size()-4) == ".png";
}
bool whole(double n, size_t limit) { return n > 0 && n <= double(limit) && n == std::floor(n); }
bool cc0(const std::string &s) {
  for (auto prefix : {"https://creativecommons.org/publicdomain/zero/1.0/", "http://creativecommons.org/publicdomain/zero/1.0/"})
    if (s == prefix || s == std::string(prefix)+"deed.en" || s == std::string(prefix)+"deed.en/") return true;
  return false;
}
constexpr char haven_thumbs[] = "https://cdn.polyhaven.com/asset_img/thumbs/";
bool decode_preview(std::string &bytes, Bitmap &image) {
  constexpr unsigned limit = 1024;
  if (bytes.size() < 24) return false;
  if (bytes.compare(0,2,"\xff\xd8") == 0 && bytes.compare(bytes.size()-2,2,"\xff\xd9") == 0) {
    std::string error;
    return decode_jpeg_lib(reinterpret_cast<const uint8_t *>(bytes.data()),bytes.size(),image,error,limit);
  }
  auto edge = std::max(be(bytes,16),be(bytes,20));
  return edge && edge <= limit && png(bytes,edge,image);
}

// Box-filter the source over an opaque matte, keeping the tile independent of import dimensions.
void fit_preview(const Bitmap &image, std::vector<uint32_t> &pixels) {
  constexpr uint32_t matte = 0xff30343au;
  const int w = image.width, h = image.height, edge = std::max(w,h);
  const int width = std::max(1,(w*128+edge/2)/edge), height = std::max(1,(h*128+edge/2)/edge);
  pixels.assign(128*128,matte);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width; ++x) {
      const int x0 = x*w/width, y0 = y*h/height;
      const int x1 = std::max(x0+1,(x+1)*w/width), y1 = std::max(y0+1,(y+1)*h/height);
      unsigned channels[3] = {};
      for (int j = y0; j < y1; ++j) {
        for (int i = x0; i < x1; ++i) {
          const auto *p = &image.rgba8[(j*w+i)*4];
          for (int c = 0; c < 3; ++c)
            channels[c] += p[c]*p[3] + ((matte >> (16-8*c)) & 255u)*(255-p[3]);
        }
      }
      unsigned scale = 255*(x1-x0)*(y1-y0);
      uint32_t color = 255;
      for (auto sum : channels) color = (color << 8) | ((sum+scale/2)/scale);
      pixels[(y+(128-height)/2)*128+x+(128-width)/2] = color;
    }
  }
}
std::string failure(const Reply &r) {
  return r.status == 429 ? "Provider limit reached. Try again later." : "Provider unavailable. Check internet and curl.";
}
}  // namespace

bool load_preview(Tile &tile, const std::string &address, const Get &get) {
  tile.pixels.clear();
  if (!safe_id(tile.id,tile.provider) || address.size() > 2048 || address.find("..") != address.npos ||
      std::any_of(address.begin(),address.end(),[](unsigned char c){ return c <= 32 || c >= 127 || c == '\\'; }) ||
      !((tile.provider == Provider::Haven && address.find(haven_thumbs) == 0) ||
        (tile.provider == Provider::Commons && address.find(uploads) == 0))) return false;

  using Clock = std::chrono::steady_clock;
  struct Entry { Clock::time_point received; std::vector<uint32_t> pixels; };
  static std::mutex mutex;
  static std::map<std::string,Entry> cache;
  {
    std::lock_guard<std::mutex> lock(mutex);
    auto it = cache.find(address);
    if (it != cache.end() && Clock::now()-it->second.received < std::chrono::minutes(10)) {
      tile.pixels = it->second.pixels;
      return true;
    }
  }
  auto response = get(address,mib);
  Bitmap image;
  if (response.status != 200 || !response.redirect.empty() || response.body.size() > mib ||
      !decode_preview(response.body,image)) return false;
  fit_preview(image,tile.pixels);
  std::lock_guard<std::mutex> lock(mutex);
  // Eight pages, 3 MiB of decoded pixels. Cache no failures or original downloads.
  if (cache.size() >= 48 && cache.find(address) == cache.end())
    cache.erase(std::min_element(cache.begin(),cache.end(),[](const auto &a, const auto &b){
      return a.second.received < b.second.received;
    }));
  cache[address] = {Clock::now(),tile.pixels};
  return true;
}

Result browse(Provider p, const std::string &query, int offset, const Get &get) {
  if (p == Provider::Ambient) return search(query, offset, get);
  if (offset < 0 || offset > 6000 || offset % 6 || query.size() > 80) return {"Use up to 80 characters."};
  Json doc;
  Result r;
  if (p == Provider::Haven) {
    auto res = get(std::string(haven)+"assets?type=textures", 2*mib);
    if (!metadata(res, 2*mib, doc)) return {failure(res)};
    for (const auto &entry : doc.obj) {
      const auto &o = entry.second;
      if (!safe_id(entry.first,p) || o["type"].number(-1)!=1) continue;
      auto match = to_lower(entry.first + " " + o["name"].str);
      for (const auto &tag : o["tags"].arr) match += " "+to_lower(tag.str);
      for (const auto &category : o["categories"].arr) match += " "+to_lower(category.str);
      if (match.find(to_lower(query)) == match.npos) continue;
      if (offset > 0) { --offset; continue; }
      if (r.tiles.size() == 6) { r.more = true; break; }
      Tile tile;
      tile.provider = p;
      tile.id = entry.first;
      tile.source = "https://polyhaven.com/a/" + tile.id;
      tile.title = o["name"].str.substr(0,160);
      const auto &v = o["img_version"].str;
      const auto base = haven_thumbs + tile.id + ".png?width=256&height=256&format=";
      const auto &thumb = o["thumbnail_url"].str;
      if (v.size() == 8 && v.find_first_not_of("0123456789abcdefABCDEF") == v.npos &&
          (thumb == base+"webp&v="+v || thumb == base+"png&v="+v))
        load_preview(tile,base+"png&v="+v,get);
      r.tiles.push_back(std::move(tile));
    }
  } else {
    std::string q;
    for (unsigned char c : query) q += c && std::strchr(letters,c) ? std::string(1,char(c)) : strprintf("%%%02X",unsigned(c));
    auto res = get("https://api.openverse.org/v1/images/?q="+q+"&license=cc0&source=wikimedia&extension=png&page_size=6&page="+
                   std::to_string(offset/6+1),mib);
    if (!metadata(res,mib,doc)) return {failure(res)};
    if (doc["results"].type != Json::Arr || doc["results"].size() > 6) return {"Unexpected catalog response."};
    r.more = doc["page_count"].number() > offset/6+1;
    for (const auto &i : doc["results"].arr) {
      auto page = i["foreign_landing_url"].str;
      if (page.find(commons)!=0 || i["source"].str != "wikimedia") continue;
      Tile tile;
      tile.provider = p;
      tile.id = page.substr(std::strlen(commons));
      if (!safe_id(tile.id,p)) continue;
      tile.source = page;
      tile.title = i["title"].str.substr(0,160);
      if (i["license"].str == "cc0" && i["license_version"].str == "1.0" && cc0(i["license_url"].str) &&
          original_png(i["url"].str)) {
        tile.original = i["url"].str;
        // Wikimedia's 250px rendition keeps search independent of the full
        // download. Restrict the host and filename to the verified PNG path.
        const auto path = tile.original.substr(std::strlen(uploads));
        const auto file = path.substr(path.rfind('/') + 1);
        load_preview(tile, std::string(uploads) + "thumb/" + path + "/250px-" + file, get);
      }
      r.tiles.push_back(std::move(tile));
    }
  }
  r.listed = true;
  r.message = r.tiles.empty() ? "No matches." : "Inspect a result to check available files.";
  return r;
}

Result inspect(Tile t, const Get &get) {
  auto p = t.provider;
  if (p == Provider::Ambient || !safe_id(t.id,p)) return {"Invalid provider or asset."};
  Json doc;
  t.inspected = true;
  t.bytes = 0;
  t.offers.clear();
  if (p == Provider::Haven) {
    t.source = "https://polyhaven.com/a/"+t.id;
    auto res = get(std::string(haven)+"files/"+t.id,mib);
    if (!metadata(res,mib,doc)) return {failure(res)};
    const auto ram = headroom();
    for (unsigned side : sizes) {
      const std::string k = std::to_string(side/1024)+"k";
      Variant v;
      v.side = side;
      struct Role { const char *name, *suffix, *map; };
      for (auto role : {Role{"Diffuse","diff","Color"}, Role{"nor_gl","nor_gl","NormalGL"},
                        Role{"Rough","rough","Roughness"}, Role{"Metal","metal","Metalness"}}) {
        const auto &file = doc[role.name][k.c_str()]["png"];
        if (file.type == Json::Null && std::string(role.name)=="Metal") continue;
        auto path = "https://dl.polyhaven.org/file/ph-assets/Textures/png/"+k+"/"+t.id+"/"+t.id+"_"+role.suffix+"_"+k+".png";
        if (file["url"].str != path || !whole(file["size"].number(),map_limit(side))) { v.files.clear(); break; }
        auto bytes = size_t(file["size"].number());
        v.bytes += bytes;
        v.files.push_back({role.map,path,bytes});
      }
      if (!v.files.empty() && v.bytes <= transfer_limit(side) && fits_memory(side,v.bytes,ram)) t.offers.push_back(std::move(v));
    }
  } else {
    t.source = commons+t.id;
    if (!original_png(t.original)) return {"Unverified. Open the source page only."};
    auto res = get("https://commons.wikimedia.org/w/api.php?action=query&format=json&formatversion=2&prop=imageinfo"
                   "&iiprop=url%7Csize%7Cmime%7Cextmetadata&pageids="+t.id,mib);
    if (!metadata(res,mib,doc)) return {failure(res)};
    const auto &page = doc["query"]["pages"][0];
    const auto &file = page["imageinfo"][0];
    const auto &m = file["extmetadata"];
    auto origin = file["url"].str;
    if (whole(page["pageid"].number(),999999999999ull) && std::to_string(uint64_t(page["pageid"].number())) == t.id &&
        origin.substr(0,origin.find('?')) == t.original && file["mime"].str == "image/png" &&
        m["LicenseShortName"]["value"].str=="CC0" && cc0(m["LicenseUrl"]["value"].str) &&
        whole(file["width"].number(),4096) && whole(file["height"].number(),4096) && whole(file["size"].number(),10*mib)) {
      t.width = unsigned(file["width"].number());
      t.height = unsigned(file["height"].number());
      auto bytes = size_t(file["size"].number());
      if (fits_memory(std::max(t.width,t.height),bytes,headroom())) t.offers.push_back({std::max(t.width,t.height),bytes,{{"Color",t.original,bytes}}});
    }
  }
  if (!t.offers.empty()) t.bytes = t.offers.front().bytes;
  Result r;
  r.message = t.bytes ? "CC0 1.0 verified. Save a new local copy." : "Unsupported or unverified. Source link only.";
  r.tiles.push_back(std::move(t));
  return r;
}

Result acquire(const Tile &t, size_t choice, const std::string &project, const Get &get, const std::atomic<bool> *cancel) {
  auto stopped = [&] { return cancel && cancel->load(); };
  if (project.empty() || stopped()) return {"Canceled."};
  if (!t.inspected || choice >= t.offers.size()) return {"Inspect this result first."};
  const auto &offer = t.offers[choice];
  if (!fits_memory(offer.side,offer.bytes,headroom())) return {"Insufficient memory. Choose a smaller file."};
  if (t.provider == Provider::Ambient) return ambient(t.id,offer.side,offer.bytes,project,get,cancel);
  auto current = inspect(t,get);
  if (current.tiles.empty()) return current;
  const auto &verified = current.tiles.front();
  if (verified.width != t.width || verified.height != t.height || choice >= verified.offers.size())
    return {"Source changed. Inspect again."};
  const auto &v = verified.offers[choice];
  const auto &previous = t.offers[choice];
  if (v.side != previous.side || v.files.size() != previous.files.size()) return {"Offer changed. Search again."};
  const bool image = t.provider == Provider::Commons;
  std::string credit = (image ? "Openverse image via Wikimedia Commons\n" : "Poly Haven\n") + verified.source + "\n";
  Maps maps;
  unsigned width = verified.width, height = verified.height;
  for (size_t i=0; i<v.files.size(); ++i) {
    const auto &f = v.files[i];
    if (f.url != previous.files[i].url || f.bytes != previous.files[i].bytes) return {"Files changed. Search again."};
    if (stopped()) return {"Canceled."};
    if (!fits_memory(v.side,v.bytes,headroom())) return {"Insufficient memory. Choose a smaller file."};
    auto reply = get(f.url,f.bytes);
    if (reply.status != 200) return {failure(reply)};
    if (reply.body.size() != f.bytes) return {"Transfer size changed. Search again."};
    credit += f.url + "\nOriginal SHA-256 " + net::sha256(reply.body) + "\n";
    Bitmap raster;
    if (!png(reply.body,v.side,raster)) return {"Damaged or unsupported PNG."};
    if (!width) { width = be(reply.body,16); height = be(reply.body,20); }
    if (width != be(reply.body,16) || height != be(reply.body,20)) return {"Map dimensions disagree."};
    maps.emplace(f.role,std::move(reply.body));
  }
  return publish((image ? "Commons_" : "PolyHaven_")+t.id,project,maps,credit,image,cancel);
}

std::string source_page_button(ui::Context &u, const Tile &tile, int x, int y, int width) {
  const bool clicked = u.button({x, y, width, u.row_h()}, "Source Page");
  u.tooltip(tile.source);
  return clicked ? tile.source : std::string{};
}
}  // namespace bl::online

namespace bl {
struct Editor::OnlineMaterials : online::Catalog {
  std::string input, root, message;
  int provider = 0, inspecting = -1;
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
    s.message = s.cancel && result.material.empty() && result.image.empty() ? "Canceled." : result.message;
    if (s.inspecting >= 0) {
      if (!s.cancel && size_t(s.inspecting)<s.page.tiles.size() && result.tiles.size()==1)
        s.page.tiles[s.inspecting] = std::move(result.tiles.front());
      s.inspecting = -1;
    } else if (!result.image.empty() && s.root == project_root_) {
      invalidate_project_listing();
    } else if (!result.material.empty() && s.root == project_root_) {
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
    } else if (s.root.empty()) {
      s.replace(u, std::move(result), s.cancel);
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
  const char *sources[] = {"ambientCG", "Poly Haven", "Openverse images"};
  Recti source{x+u.px(104),y,std::max(0,w-u.px(104)),h};
  if (s.task.valid()) u.label(source,sources[s.provider]);
  else if (u.combo(u.id("material_source"),source,s.provider,sources,3)) {
    static_cast<online::Catalog &>(s) = {};
    u.scroll_to(u.id("online_results"), 0);
    s.message.clear();
  }
  u.tooltip("Filter by provider. Openverse images are separate PNG files.");
  y += h+pad;
  const std::string info = s.provider==0 ? "Search sends keywords to ambientCG." :
                           s.provider==1 ? "Poly Haven CC0 textures. Search fetches the catalog." :
                                           "Search sends terms to Openverse. Check CC0 on Commons.";
  u.label({x,y,w,h},info,u.theme.text_dim);
  u.tooltip(info);
  y += h+pad;
  auto start = [&](int offset, int index, bool inspect = false) {
    online::Tile tile;
    if (index >= 0) tile = s.page.tiles[index];
    if (s.task.valid()) return;
    s.cancel = false;
    if (inspect) {
      s.inspecting = index;
      s.root.clear();
      s.message = "Checking source...";
    } else if (index < 0) {
      s.pending_query = offset < 0 ? s.input : s.query;
      s.pending_offset = std::max(0, offset);
      s.root.clear();
      s.message = "Loading previews...";
    } else {
      if (version_control_mutating()) {
        s.message = "Wait for the project file operation to finish.";
        return;
      }
      s.root = project_root_;
      s.message = "Downloading " + tile.id + "...";
    }
    try {
      s.task = std::async(std::launch::async, [query=s.pending_query, offset=s.pending_offset, root=s.root, tile, inspect, provider=s.provider, stop=&s.cancel]() -> online::Result {
        try {
          auto get = [stop](const std::string &address, size_t limit) {
            return online::request(address, limit, *stop);
          };
          if (inspect) return online::inspect(tile,get);
          return tile.id.empty() ? online::browse(online::Provider(provider),query,offset,get)
                                 : online::acquire(tile,size_t(tile.choice),root,get,stop);
        } catch (...) { return {"Could not process material data."}; }
      });
    } catch (...) { s.inspecting = -1; s.message = "Could not start worker."; }
  };
  const int field = std::max(0,w-u.px(84));
  u.text_field(u.id("online_query"), {x,y,field,h}, s.input, nullptr, "Wood, stone, fabric...");
  if (s.task.valid()) {
    if (u.button({x+field+pad,y,u.px(78),h}, "Cancel")) s.cancel = true;
    u.redraw = true;
  } else if (u.button({x+field+pad,y,u.px(78),h}, "Search")) start(-1,-1);
  y += h+pad;
  if (s.offset || s.page.more) {
    const int last_offset = s.provider ? 6000 : 100000;
    if (u.button_enabled({x,y,u.px(84),h}, "Previous", s.offset > 0 && !s.task.valid(), "No earlier results."))
      start(s.offset-6,-1);
    if (u.button_enabled({x+u.px(90),y,u.px(72),h}, "Next", s.page.more && s.offset + 6 <= last_offset && !s.task.valid(), "No more results."))
      start(s.offset+6,-1);
    u.label({x+u.px(168),y,std::max(0,w-u.px(168)),h}, "Page " + std::to_string(1+s.offset/6) + "  " + s.query);
    u.tooltip(s.query);
    y += h+pad;
  }
  u.label({x,y,w,h}, s.message);
  u.tooltip(s.message);  // Keep a clipped failure readable in a narrow dock.
  y += h+pad;
  if (y >= r.bottom() || w < u.px(140)) return;
  auto action = online::draw_results(u, {x,y,w,r.bottom()-y}, s.page, s.task.valid());
  if (!action.source.empty()) fs::open_external(action.source);
  else if (action.inspect >= 0) start(0, action.inspect, true);
  else if (action.download >= 0) start(0, action.download);
}
}  // namespace bl

namespace bl::online {
void Catalog::replace(ui::Context &u, Result result, bool canceled) {
  if (canceled || !result.listed) return;
  page = std::move(result);
  query = pending_query;
  offset = pending_offset;
  u.scroll_to(u.id("online_results"), 0);
}

GridAction draw_results(ui::Context &u, const Recti &grid, Result &page, bool busy) {
  GridAction action;
  const int pad = u.px(6), h = u.row_h(), w = grid.w - u.px(14);
  if (w < u.px(126) || grid.h <= 0 || page.tiles.empty()) return action;
  const int cols = std::max(1, w/u.px(160)), cell = w/cols;
  const int side = std::min(cell-pad, u.px(128));
  const bool external = page.tiles.front().provider != Provider::Ambient;
  const int row = side + (external ? 5 : 4)*h + 3*pad;
  int scroll = u.begin_scroll(u.id("online_results"), grid, ((int(page.tiles.size())+cols-1)/cols)*row);
  for (int i = 0; i < int(page.tiles.size()); ++i) {
    auto &t = page.tiles[i];
    int left = grid.x + i%cols*cell, top = grid.y + i/cols*row-scroll;
    if (top+row <= grid.y || top >= grid.bottom()) continue;
    Recti pic{left+(cell-side-pad)/2,top,side,side};
    u.canvas.fill_rect(pic,u.theme.bar);
    u.push_id((std::to_string(i) + ":" + t.id).c_str());
    if (t.pixels.size() != 128*128) u.label(pic,"No preview");
    else {
      auto c = pic.intersect(u.canvas.clip());
      for (int py = c.y; py < c.bottom(); ++py)
        for (int px = c.x; px < c.right(); ++px)
          u.canvas.target()->row(py)[px] = t.pixels[(py-pic.y)*128/side*128+(px-pic.x)*128/side];
    }
    const auto &title = t.title.empty() ? t.id : t.title;
    u.label({left,pic.bottom(),cell-pad,h}, title);
    u.tooltip(title == t.id ? title : title + "\n" + t.id);
    Recti size_row{left,pic.bottom()+h,cell-pad,h};
    if (external) {
      auto destination = source_page_button(u, t, left, size_row.y, cell-pad);
      if (!destination.empty()) action.source = std::move(destination);
      size_row.y += h;
    }
    if (external && !t.inspected) {
      bool available = t.provider == Provider::Haven || !t.original.empty();
      u.label(size_row,t.provider == Provider::Haven ? "Poly Haven PBR" : "Commons image");
      size_row.y += h+pad;
      if (u.button_enabled(size_row,available ? "Inspect Files" : "Link Only",
                           available && !busy,available ? "Wait for the current request." : "Unverified source."))
        action.inspect = i;
      u.tooltip("Check the selected source for matching CC0 terms and supported PNG files.");
      u.pop_id();
      continue;
    }
    if (t.offers.empty()) {
      u.label(size_row,"Size unknown");
      size_row.y += h;
      u.button_enabled(size_row,external ? "Link Only" : "Unavailable",false,
                       "No supported, size-verified PNG fits the transfer and memory limits.");
      u.tooltip("Review the source or try a different result.");
      u.pop_id();
      continue;
    }
    std::vector<std::string> labels;
    for (const auto &offer : t.offers)
      labels.push_back(t.width ? strprintf("Native %u x %u",t.width,t.height) :
                                 strprintf("Native %uK PNG",offer.side/1024));
    std::vector<const char *> options;
    for (const auto &text : labels) options.push_back(text.c_str());
    t.choice = std::clamp(t.choice,0,int(t.offers.size())-1);
    if (options.size()>1 && !busy)
      u.combo(u.id("resolution"),size_row,t.choice,options.data(),int(options.size()));
    else u.label(size_row,labels[t.choice]);
    t.choice = std::clamp(t.choice,0,int(t.offers.size())-1);
    const auto &offer = t.offers[t.choice];
    const std::string dims = t.width ? "No resizing." : strprintf("Long edge %u px. Other edge unknown.",offer.side);
    u.tooltip(labels[t.choice]+"\n"+dims+"\n"+std::to_string(offer.bytes)+" bytes");
    size_row.y += h;
    u.label(size_row,t.width ? "CC0 1.0 image" : strprintf("%u px / other ?",offer.side));
    u.tooltip(dims+" Exact dimensions are saved in Source.txt.");
    auto label = strprintf("Download %.2f MiB",double(offer.bytes)/1048576);
    if (u.button_enabled({left,size_row.bottom()+pad,cell-pad,h},label,!busy,"Wait for the current request."))
      action.download = i;
    u.tooltip(t.provider == Provider::Commons ? "Save a source-verified CC0 image and credit to Assets. No material is created." :
                              "Save maps, material and credit to Assets. Assign to Slot 0 separately.");
    u.pop_id();
  }
  u.end_scroll();
  return action;
}
}  // namespace bl::online

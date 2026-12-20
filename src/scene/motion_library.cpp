// SPDX-License-Identifier: GPL-2.0-or-later
// Motion data only. No extracted paths, references or runtime scripts (ADR 0199).
#include "motion_library.h"
#include "humanoid.h"
#include "../core/core.h"
#include "../core/net.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <iomanip>
#include <locale>
#include <set>
#include <sstream>
#include <tuple>

namespace bl::motions {
namespace {
constexpr size_t max_bytes = 65536;
constexpr size_t max_packs = 64;
namespace disk = std::filesystem;

bool directory(const std::string &project, bool create, disk::path &out) {
  if (project.empty()) return false;
  std::error_code ec;
  auto root = disk::canonical(disk::u8path(project),ec);
  if (ec) return false;
  const auto assets = root/"Assets";
  if (disk::canonical(assets,ec) != assets || ec) return false;
  out = assets/"Motions";
  if (create) disk::create_directory(out,ec);
  return !ec && disk::canonical(out,ec) == out && !ec && disk::is_directory(out,ec);
}

bool label(const std::string &s) {
  return !s.empty() && s.size()<=64 && s.front()!=' ' && s.back()!=' ' &&
         s.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 _-.()") == s.npos;
}
}  // namespace

std::string packet(const Move &m) {
  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::setprecision(9) << "blendity_move 1\n" << m.name << "\n" << m.category << "\n" << m.source << "\n"
      << m.license << "\n" << m.frames << " " << m.travel << "\n";
  for (const auto &k : m.keys) out << k.part << " " << k.axis << " " << k.frame << " " << k.degrees << "\n";
  return out.str();
}

bool parse(const std::string &data, Move &result) {
  if (data.empty() || data.size()>max_bytes || data.find('\0')!=data.npos) return false;
  std::istringstream in(data);
  in.imbue(std::locale::classic());
  auto line = [&](std::string &s) {
    if (!std::getline(in,s)) return false;
    if (!s.empty() && s.back()=='\r') s.pop_back();
    return label(s);
  };
  Move m;
  std::string tag;
  if (!line(tag) || tag!="blendity_move 1" || !line(m.name) || !line(m.category) || !line(m.source) ||
      !line(m.license) || m.license!="CC0-1.0" || !(in>>m.frames>>m.travel) || m.frames<1 || m.frames>900 ||
      !(std::fabs(m.travel)<=30)) return false;
  std::set<std::tuple<int,int,int>> used;
  while (in>>std::ws && !in.eof()) {
    Key k;
    if (!(in>>k.part>>k.axis>>k.frame>>k.degrees) || k.part<0 || k.part>=humanoid::kParts ||
        k.axis<0 || k.axis>2 || k.frame<0 || k.frame>m.frames || !(std::fabs(k.degrees)<=180) ||
        m.keys.size()>=2048 || !used.emplace(k.part,k.axis,k.frame).second) return false;
    m.keys.push_back(k);
  }
  if (m.keys.empty()) return false;
  m.bytes = data.size();
  result = std::move(m);
  return true;
}

std::vector<Move> starters() {
  using namespace humanoid;
  // Original pose samples for Blendity. No external rig or capture is embedded.
  Move walk{"Walking Loop","Locomotion","Blendity","CC0-1.0",30,1.4f,{}};
  Move wave{"Friendly Wave","Upper Body Gesture","Blendity","CC0-1.0",45,0,{}};
  for (int f=0; f<=30; f+=3) {
    const float swing = std::cos(float(f)*2*kPi/30);
    for (int side : {0,1}) {
      float phase = side ? swing : -swing;
      walk.keys.push_back({side ? RUpperLeg : LUpperLeg,0,f,phase*26});
      walk.keys.push_back({side ? RLowerLeg : LLowerLeg,0,f,-std::max(0.f,phase)*30});
      walk.keys.push_back({side ? RUpperArm : LUpperArm,2,f,side ? -68.f : 68.f});
      walk.keys.push_back({side ? RUpperArm : LUpperArm,0,f,-phase*17});
    }
  }
  for (int f : {0,9,18,27,36,45}) {
    float turn = f==0 || f==45 ? 0.f : f%2 ? 75.f : 105.f;
    wave.keys.push_back({RLowerArm,2,f,turn});
    wave.keys.push_back({RHand,2,f,turn==0 ? 0.f : (f%2 ? -25.f : 25.f)});
  }
  for (auto *m : {&walk,&wave}) {
    m->bytes = packet(*m).size();
    m->bundled = true;
  }
  return {walk,wave};
}

bool matches(const Move &m, const std::string &search) {
  const auto haystack = to_lower(m.name+" "+m.category+" "+m.source+" "+strprintf("%.2fs",m.frames/30.0));
  for (const auto &word : split_ws(to_lower(search)))
    if (haystack.find(word)==haystack.npos) return false;
  return true;
}

std::vector<Move> installed(const std::string &project) {
  auto moves = starters();
  disk::path dir;
  if (!directory(project,false,dir)) return moves;
  std::error_code ec;
  for (disk::directory_iterator it(dir,ec),end; !ec && it!=end && moves.size()<max_packs+2; it.increment(ec)) {
    const auto &file = it->path();
    if (file.extension()!=".blmotion" || !disk::is_regular_file(it->symlink_status(ec)) || ec ||
        disk::canonical(file,ec)!=file || ec) continue;
    std::string data;
    Move m;
    if (fs::read_prefix(file.u8string(),max_bytes+1,data) && parse(data,m) &&
        file.filename()==net::sha256(packet(m))+".blmotion") moves.push_back(std::move(m));
  }
  return moves;
}

bool install(const std::string &project, const std::string &data, std::string &message) {
  Move m;
  message = "Choose a valid CC0 motion packet up to 64 KiB.";
  if (!parse(data,m)) return false;
  auto all = installed(project);
  const auto text = packet(m);
  for (const auto &item : all)
    if (packet(item)==text) { message="Already installed."; return false; }
  if (all.size()>=max_packs+2) { message="Project motion limit reached."; return false; }
  disk::path dir;
  message="Cannot create a new local packet under Assets/Motions.";
  if (!directory(project,true,dir)) return false;
  const auto file = dir/(net::sha256(text)+".blmotion");
#ifdef _WIN32
  FILE *out = _wfopen(file.c_str(),L"wbx");
#else
  FILE *out = std::fopen(file.c_str(),"wbx");
#endif
  if (!out) return false;
  const bool full = std::fwrite(text.data(),1,text.size(),out)==text.size();
  if (std::fclose(out)!=0 || !full) {
    std::error_code ec;
    disk::remove(file,ec);
    return false;
  }
  message="Installed "+m.name+" under Assets/Motions.";
  return true;
}
}  // namespace bl::motions

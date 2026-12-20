// SPDX-License-Identifier: GPL-2.0-or-later
// Motion data only. No extracted paths, references or runtime scripts (ADR 0199).
#include "motion_library.h"
#include "humanoid.h"
#include "body_physics.h"
#include "retarget.h"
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
  // Keep each numeric row independent so a truncated key cannot borrow the next key's part.
  auto numbers = [](const std::string &row, auto &...fields) {
    std::istringstream values(row);
    values.imbue(std::locale::classic());
    auto read = [&](auto &field) {
      if (!(values >> field)) return false;
      const int c = values.peek();
      return c == std::char_traits<char>::eof() || c == ' ' || c == '\t' || c == '\r';
    };
    return (read(fields) && ...) && (values >> std::ws).eof();
  };
  Move m;
  std::string tag, row;
  if (!line(tag) || tag!="blendity_move 1" || !line(m.name) || !line(m.category) || !line(m.source) ||
      !line(m.license) || m.license!="CC0-1.0" || !std::getline(in,row) ||
      !numbers(row,m.frames,m.travel) || m.frames<1 || m.frames>900 ||
      !(std::fabs(m.travel)<=30)) return false;
  std::set<std::tuple<int,int,int>> used;
  while (std::getline(in,row)) {
    Key k;
    if (!numbers(row,k.part,k.axis,k.frame,k.degrees) || k.part<0 || k.part>=humanoid::kParts ||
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
GameObject *mannequin(Scene &s, const std::string &name) {
  auto *arm = s.create(name);
  arm->add<Armature>();
  auto bone = [&](GameObject *parent, const std::string &part, Vec3 offset, float length, float angle=0) {
    auto *g = s.create("mixamorig:"+part,parent);
    g->set_local_position(offset);
    g->set_local_rotation(Quat::euler({0,0,angle}));
    auto *b = g->add<Bone>();
    b->length = length;
    b->set_rest(g->local());
    return g;
  };
  auto *hips = bone(arm,"Hips",{0,1,0},0.1f);
  auto *spine = bone(hips,"Spine",{0,0.1f,0},0.2f);
  auto *chest = bone(spine,"Spine2",{0,0.2f,0},0.2f);
  auto *neck = bone(chest,"Neck",{0,0.2f,0},0.1f);
  bone(neck,"Head",{0,0.1f,0},0.2f);
  for (int sign : {-1,1}) {
    const std::string side = sign>0 ? "Left" : "Right";
    auto *sh = bone(chest,side+"Shoulder",{sign*0.05f,0.15f,0},0.12f,sign*90.f);
    auto *upper = bone(sh,side+"Arm",{0,0.12f,0},0.28f);
    auto *lower = bone(upper,side+"ForeArm",{0,0.28f,0},0.25f);
    bone(lower,side+"Hand",{0,0.25f,0},0.08f);
    auto *leg = bone(hips,side+"UpLeg",{sign*0.10f,0,0},0.45f,180);
    auto *shin = bone(leg,side+"Leg",{0,0.45f,0},0.43f);
    auto *foot = bone(shin,side+"Foot",{0,0.43f,0},0.12f);
    foot->set_local_rotation(Quat::euler({90,0,0}));
    foot->get<Bone>()->set_rest(foot->local());
    bone(foot,side+"ToeBase",{0,0.12f,0},0.06f);
  }
  return arm;
}

bool audition(const Move &move, const Scene *source, uint64_t target, bool in_place, Audition &out, std::string &message) {
  out = {};
  Move checked;
  message = "Invalid motion packet.";
  if (!parse(packet(move),checked)) return false;
  Audition a;
  a.scene = source ? source->clone() : std::make_unique<Scene>();
  a.target = source ? a.scene->find(target) : mannequin(*a.scene,"Neutral");
  auto *arm = a.target ? body::find_armature(*a.target) : nullptr;
  message = "Select a humanoid armature or audition the neutral rig.";
  if (!arm) return false;
  auto *origin = mannequin(*a.scene,"Library Source");
  auto from = humanoid::map(*a.scene,*origin);
  if (!from.valid()) { message=from.problem; return false; }
  AnimationClip src;
  src.name = move.name;
  src.frame_rate = 30;
  src.length = float(move.frames);
  for (const auto &key : move.keys) {
    auto *joint = from.part[key.part];
    if (!joint) { message="Missing source role: "+std::string(humanoid::kPartNames[key.part]); return false; }
    const auto rest = joint->get<Bone>()->rest_rotation.to_euler();
    src.track(anim_path(*origin,*joint),"Rotation",key.axis).set_key(float(key.frame),rest[key.axis]+key.degrees);
  }
  if (move.travel && !in_place && from.part[humanoid::Hips]) {
    auto &track = src.track(anim_path(*origin,*from.part[humanoid::Hips]),"Position",2);
    track.set_key(0,0,AnimLinear);
    track.set_key(src.length,move.travel,AnimLinear);
  }
  RetargetResult result;
  if (!retarget_clip(*a.scene,src,*origin,*a.target,a.clip,result)) {
    if (!result.notes.empty()) message=result.notes.front();
    return false;
  }
  a.clip.name = move.name;
  const auto map = humanoid::rest_map(*a.scene,*const_cast<GameObject *>(arm));
  if (!map.valid()) { message=map.problem; return false; }
  std::set<GameObject *> seen;
  for (int i=0; i<humanoid::kParts; ++i) {
    auto *g = map.part[i];
    if (!g) {
      a.mapping += std::string(humanoid::kPartNames[i])+" missing\n";
      continue;
    }
    const auto path = anim_path(*a.target,*g);
    if (anim_target(*a.target,path)!=g || !seen.insert(g).second || path.find_first_of("\r\n\t")!=path.npos) {
      message="Ambiguous bone mapping. Rename or remap the bones first.";
      return false;
    }
    a.mapping += std::string(humanoid::kPartNames[i])+" = "+g->name+"\n";
    if (g->parent) a.links.emplace_back(g->parent,g);
  }
  if (a.links.empty()) { message="No mapped bones."; return false; }
  apply_clip(a.clip,*a.target,0);
  AABB bounds;
  for (auto &link : a.links) bounds.add(link.second->world_position());
  a.center = bounds.center();
  a.scale = std::max(0.01f,length(bounds.max-bounds.min));
  message = std::to_string(result.parts)+" mapped parts";
  if (!result.notes.empty()) message += " / "+result.notes.front();
  out = std::move(a);
  return true;
}

bool save_new_clip(const std::string &project, const AnimationClip &clip, std::string &path) {
  path.clear();
  if (project.empty() || clip.tracks.empty()) return false;
  std::error_code ec;
  auto root = disk::canonical(disk::u8path(project),ec);
  if (ec) return false;
  const auto assets = root/"Assets", dir = assets/"Animations";
  if (disk::canonical(assets,ec)!=assets || ec) return false;
  disk::create_directory(dir,ec);
  if (ec || disk::canonical(dir,ec)!=dir || ec) return false;
  const auto bytes = save_clip_text(clip);
  const auto base = label(clip.name) ? clip.name : "Motion";
  for (int i=0; i<1000; ++i) {
    auto name = "Motion "+base+(i ? " "+std::to_string(i) : "")+".anim";
    auto file = dir/disk::u8path(name);
#ifdef _WIN32
    FILE *out = _wfopen(file.c_str(),L"wbx");
#else
    FILE *out = std::fopen(file.c_str(),"wbx");
#endif
    if (!out) {
      if (!disk::exists(file,ec) || ec) return false;
      continue;
    }
    const bool ok = std::fwrite(bytes.data(),1,bytes.size(),out)==bytes.size();
    if (std::fclose(out)!=0 || !ok) { disk::remove(file,ec); return false; }
    path = "Assets/Animations/"+name;
    return true;
  }
  return false;
}
}  // namespace bl::motions

// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone C++17. Link Private/BlendityLinkProtocol.cpp with Private and Public on the include path.
#include "BlendityProjectWire.h"
#include <iostream>
#include <cstdlib>

namespace {
using namespace blendity_link;
using namespace blendity_link::project126;
int checks = 0, failed = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failed; std::cerr << __LINE__ << ": " #expr "\n"; } } while (false)

const std::string project(32,'a'), branch(32,'b'), scene(32,'c');
const auto local = project + "/" + branch + "/" + scene;
const auto scope = R"("project":")" + project + R"(","branch":")" + branch + R"(","scene":")" + scene + '"';
const std::string session = R"("peer":"unreal-a","session":"conn1")";
const auto sync = R"({"t":"sync126","mode":"protect",)" + scope + "," + session + "}";

Json json(const std::string& s) {
  Json j;
  if (!parse_json(s.data(), s.size(), j)) {
    std::cerr << "Invalid fixture " << s << '\n';
    std::exit(2);
  }
  return j;
}
std::string replace(std::string s, const std::string& from, const std::string& to) {
  return s.replace(s.find(from),from.size(),to);
}
const Json binding = json(R"({"t":"ll125","v":1,"ready":true,"scene":")" + scene + R"(",)" + session + "}");

State paired() {
  State s;
  s.pair = local;
  CHECK(s.bind(json(sync),binding));
  return s;
}
std::string frame(const std::string& op, const std::string& revision, std::string component = "mesh") {
  const bool root = component == "root", texture = !root && component != "mesh";
  const std::string kind = root ? (op == "delete" ? "delete" : "restore126") : texture ? "texture" : "mesh";
  const auto key = texture ? R"("key":73,)" : R"("id":17,)";
  return R"({"t":")" + kind + R"(",)" + key + session + (root ? R"(,"mode":"protect")" : "") +
      R"(,"revision126":{"type":"revision126",)" + scope + R"(,"object":"17","component":")" + component +
      R"(","asset":")" + (texture ? "material_wood_A" : "") + R"(","revision":")" + revision + R"(","op":")" + op + R"("}})";
}

void requires_local_pair() {
  std::string inherited;
  CHECK(!adopt(inherited,true,local) && inherited.empty());
  CHECK(adopt(inherited,false,local));
  for (int i=0;i<2;++i)
    CHECK(!adopt(inherited,true,replace(local,project,branch)) && inherited == local);
  CHECK(!adopt(inherited,true,{}) && inherited == local);
  CHECK(adopt(inherited,true,local));
  ReceiverSession receiver;
  CHECK(!json(receiver.offer("Unreal","unreal-a",{})).has("pair126"));
  CHECK(offer(receiver,"Unreal","unreal-a",{},"").empty());
  CHECK(offer(receiver,"Unreal","unreal-a",{},local + "/").empty());
  auto line = offer(receiver,"Unreal 5.8.0","unreal-a",{{"materials",1},{"transport",1}},local);
  CHECK(line.size() < 512 && json(line)["pair126"].str == local && json(line)["png126"].b);
  CHECK(json(line)["ll125"].str.find("geometry126=1,texture126=1,recovery126=1") != std::string::npos);
  ReceiverSession full;
  const auto all = offer(full, "Unreal 5.8.0", std::string(32, 'a'),
      {{"materials",1},{"ack",1},{"assets",1},{"atlas",1},{"transport",1},
       {"edits",1},{"environment",1},{"probes",1},{"lights",1}}, local);
  CHECK(!all.empty() && all.size() < 512 && json(all)["ll125"].str.find(",managed127=1") != std::string::npos);
  CHECK(json(all)["ll125"].str.find("auto127=1,enforce127=1") != std::string::npos);
  const auto atomic = offer(full, "Unreal 5.8.0", std::string(22, 'a'),
      {{"materials",1},{"ack",1},{"assets",1},{"atlas",1},{"transport",1},{"bake127",1},
       {"edits",1},{"environment",1},{"probes",1},{"lights",1}}, local);
  CHECK(!atomic.empty() && atomic.size() < 512 && json(atomic)["ll125"].str.find("bake127=1") != std::string::npos);
  CHECK(json(atomic)["ll125"].str.find(",history127=1") != std::string::npos);
  CHECK(json(atomic)["ll125"].str.find(",references127=1") != std::string::npos);
  CHECK(json(atomic)["ll125"].str.find(",save1549=1") != std::string::npos);
  CHECK(json(atomic)["ll125"].str.find("auto127=1,enforce127=1") != std::string::npos);
  const auto compact = offer(full, "Unreal 5.8.0", std::string(22, 'a'),
      {{"materials",1},{"ack",1},{"assets",1},{"atlas",1},{"transport",1},
       {"edits",1},{"environment",1},{"probes",1},{"lights",1}}, local);
  CHECK(!compact.empty() && compact.size() < 512 && json(compact)["ll125"].str.find("history127=1") != std::string::npos);
  CHECK(json(full.offer("Unreal","legacy",{}))["ll125"].str.find("managed127") == std::string::npos);
  State s;
  receiver.bind(binding);
  CHECK(!s.bind(json(sync),receiver.current()));
  s.pair = local;
  CHECK(!s.bind(json(sync),Json{}));
  for (auto bad : {replace(sync,project,branch),replace(sync,branch,scene),replace(sync,scene,project),
                   replace(sync,"unreal-a","other"),replace(sync,"conn1","old"),replace(sync,"protect","purge"),
                   replace(sync,"{",R"({"mode":"protect",)")})
    CHECK(!s.bind(json(bad),receiver.current()));
  CHECK(s.bind(json(sync),receiver.current()));
  CHECK(!s.bind(json(sync),receiver.current()));
  receiver.bind(binding);
  CHECK(!s.session(json(sync),receiver.current()));
}

void exact_replaces_only_current_preview() {
  auto s = paired();
  Change c;
  CHECK(!s.read(json(frame("restore","41","root")),binding,c));
  auto preview = frame("preview","42");
  for (auto bad : {replace(preview,"17,","18,"),replace(preview,"17,","17.0,"),replace(preview,branch,project),
                   replace(preview,"conn1","old"),replace(preview,"42","042"),replace(preview,"42","18446744073709551616"),
                   replace(preview,"{",R"({"id":17,)"),replace(preview,scope,scope + R"(,"scene":")" + scene + '"')})
    CHECK(!s.read(json(bad),binding,c));
  CHECK(s.read(json(preview),binding,c));
  CHECK(s.records.empty() && s.pending.empty()); // A failed native build can retry.
  CHECK(s.read(json(preview),binding,c));
  s.commit(c);
  CHECK(!s.read(json(preview),binding,c));
  CHECK(!s.read(json(frame("final","41")),binding,c));
  CHECK(s.read(json(frame("cancel","42")),binding,c));
  s.commit(c);
  CHECK(s.pending.empty() && !s.read(json(frame("final","42")),binding,c));
  CHECK(s.read(json(frame("preview","43")),binding,c));
  s.commit(c);
  CHECK(s.read(json(frame("final","43")),binding,c));
  s.commit(c);
  CHECK(s.pending.empty() && !s.read(json(frame("preview","43")),binding,c));
}

void texture_needs_matching_material_and_unambiguous_channel() {
  auto s = paired();
  Change c;
  auto packet = frame("preview","44","map_6_wood_A_Base_Map");
  CHECK(!s.read(json(replace(packet,"map_6","map_5")),binding,c));
  CHECK(!s.read(json(replace(packet,"material_wood_A","material_wood_B")),binding,c));
  CHECK(s.read(json(packet),binding,c));
  CHECK(c.id == 17 && c.channel == "Base_Map" && c.material == "wood_A");
  std::string material = R"({"material126":"wood_A","maps":{"Base Map":{"texture":73},"Normal Map":{"texture":89}}})";
  CHECK(map_matches(json(material),c,73));
  CHECK(!map_matches(json(material),c,89));
  CHECK(!map_matches(json(replace(material,"wood_A","wood_B")),c,73));
  CHECK(!map_matches(json(replace(material,"89","73")),c,73));
  CHECK(!map_matches(json(replace(material,"Normal Map","Base Map")),c,73));
  Message m;
  m.bin = {1,2,3}; // Header and payload checksum only. Native decoding is a separate gate.
  std::string header = R"({"format":"png","width":1,"height":1,"non_color":false,"hash":"a094014f35a4929d"})";
  m.json = json(header);
  CHECK(png(m,c));
  c.op = "final";
  for (auto mode : {"automatic", "enforce", "export_only", "invalid"}) {
    m.json = json("{\"import_mode\":\"" + std::string(mode) + "\"," + header.substr(1));
    CHECK(png(m,c) == (std::string(mode) != "invalid"));
  }
  c.op = "preview";
  m.json = json("{\"import_mode\":\"enforce\"," + header.substr(1));
  CHECK(!png(m,c));
  m.json = json(header);
  m.bin[0] = 0;
  CHECK(!png(m,c));
  m.bin[0] = 1;
  for (auto bad : {replace(header,"false","true"),replace(header,"png","jpeg"),replace(header,":1,",":16385,")}) {
    m.json = json(bad);
    CHECK(!png(m,c));
  }
}

void bounded_maps_replace_at_capacity() {
  WaitingMaps waiting;
  size_t bytes = 0;
  Change c;
  Message packet;
  packet.bin = {1};
  packet.json = json(frame("final","1","map_6_wood_A_Base_Map"));
  CHECK(paired().read(packet.json,binding,c));
  for (int i=1;i<=256;++i) {
    c.id = i;
    defer(waiting,bytes,c,packet,256);
  }
  CHECK(bytes == 256 && waiting.size() == 256);
  packet.bin = {2};
  packet.json = json(frame("final","2","map_6_wood_A_Base_Map"));
  c.revision = 2;
  defer(waiting,bytes,c,packet,256);
  CHECK(waiting.size() == 256 && bytes == 256 && waiting.at({256,c.component}).bin[0] == 2);
  packet.bin = {3,3};
  c.revision = 3;
  defer(waiting,bytes,c,packet,256);
  CHECK(waiting.size() == 255 && bytes == 255 && !waiting.count({256,c.component}));
}

void protect_removals_and_reconnect() {
  auto s = paired();
  auto list = R"({"t":"inventory126","mode":"protect","revision":"10","objects":["17","42"],)" + scope + "," + session + "}";
  CHECK(s.reconcile(json(list),binding));
  s.records.at(42).missing = true;
  auto next = replace(list,"10","11");
  auto old = s.save();
  for (auto bad : {list,replace(next,"42","17"),replace(next,"42","0"),replace(next,"42","9007199254740992"),
                   replace(next,"protect","automatic"),replace(next,"conn1","other")})
    CHECK(!s.reconcile(json(bad),binding) && s.save() == old);
  CHECK(s.reconcile(json(replace(next,R"("17",)","")),binding));
  CHECK(!s.records.at(17).source && !s.records.at(17).deleted && s.records.at(42).missing);
  Change c;
  CHECK(s.read(json(frame("preview","51")),binding,c));
  s.commit(c);
  CHECK(!s.read(json(frame("delete","50","root")),binding,c));
  CHECK(!s.read(json(frame("final","51","map_6_wood_A_Base_Map")),binding,c));
  CHECK(!s.read(json(replace(frame("delete","52","root"),"protect","two_way")),binding,c));
  CHECK(s.read(json(frame("delete","52","root")),binding,c));
  s.commit(c);
  CHECK(s.pending.empty());
  State reopened;
  reopened.pair = replace(local,project,branch);
  CHECK(!reopened.load(s.save()));
  reopened.pair = local;
  CHECK(reopened.load(s.save()) && reopened.mode.empty());
  CHECK(!reopened.load(s.save()+"x") && reopened.save() == s.save());
  CHECK(reopened.bind(json(sync),binding));
  CHECK(!reopened.reconcile(json(next),binding));
  CHECK(!reopened.read(json(frame("final","53","map_6_wood_A_Base_Map")),binding,c));
  CHECK(!reopened.read(json(frame("restore","52","root")),binding,c));
  CHECK(reopened.read(json(frame("restore","53","root")),binding,c));
  reopened.commit(c);
  CHECK(!reopened.read(json(frame("final","52")),binding,c));
  CHECK(reopened.read(json(frame("final","54")),binding,c));
  reopened.records.at(17).unlinked = true;
  CHECK(!reopened.read(json(frame("final","55")),binding,c));
}
} // namespace

int main() {
  requires_local_pair();
  exact_replaces_only_current_preview();
  texture_needs_matching_material_and_unambiguous_channel();
  bounded_maps_replace_at_capacity();
  protect_removals_and_reconnect();
  std::cout << checks << " checks, " << failed << " failures\n";
  return failed ? 1 : 0;
}

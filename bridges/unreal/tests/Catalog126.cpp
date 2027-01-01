// SPDX-License-Identifier: GPL-2.0-or-later
// Standalone C++17 with BlendityLinkProtocol.cpp. Run from the worktree root.
#include "LinkCatalogStore.h"
#include <cstdlib>
#include <iostream>
#include <random>

namespace {
using namespace blendity_link;
using namespace blendity_link::project126;
int checks = 0, failed = 0;
#define CHECK(expr) do { ++checks; if (!(expr)) { ++failed; std::cerr << __LINE__ << ": " #expr "\n"; } } while (false)

const std::string scene(32,'c'), pair = std::string(32,'a') + "/" + std::string(32,'b') + "/" + scene;
const std::string mesh("m\0\nesh",6);
constexpr uint64_t day = 86400;
Json json(const std::string& text) {
  Json j;
  if (!parse_json(text.data(),text.size(),j)) std::exit(2);
  return j;
}
const auto session = json(R"({"peer":"ue","session":"conn1","scene":")" + scene + "\"}");

Catalog active() {
  Catalog c;
  c.pair = pair;
  c.destination = "ue_project";
  c.epoch = 8;
  c.meshes[17] = {8,0,0,mesh};
  c.users[17] = {"Meshes/17","Materials/oak","Textures/oak/Base_Map"};
  c.users[42] = {"Materials/oak","Textures/oak/Base_Map"};
  return c;
}
State retirement() {
  State s;
  s.mode = "two_way";
  s.pair = pair;
  s.inventory = 11;
  s.records[17].root = 10;
  s.records[17].deleted = true;
  s.records[42].source = true;
  return s;
}

void history_needs_exact_inventory_and_ownership() {
  auto c = active();
  auto s = retirement();
  s.inventory = 8;
  s.records[17] = {};
  s.records[17].source = true;
  auto read = [&](bool live) { return c.history_mesh(s,session,17,8,live); };
  CHECK(read(true) == &c.meshes.at(17).bytes && !read(false));
  CHECK(!c.history_mesh(s,session,17,7,true) && !c.history_mesh(s,Json{},17,8,true));
  s.records[17].unlinked = true;
  CHECK(!read(true));
  s = retirement();
  CHECK(!read(true));
  c.users.erase(17);
  CHECK(c.reconcile(s,day,7,true));
  CHECK(read(false) == &c.meshes.at(17).bytes && !read(true));
  s.records[17].root++;
  CHECK(!read(false));
}
void only_explicit_current_removal_retires_a_mesh() {
  auto c = active();
  auto s = retirement();
  CHECK(c.reconcile(s,day,7,true) && !c.meshes.at(17).removed); // still used
  c.users.erase(17);
  auto check_safe = [&](State candidate) {
    auto copy = c;
    copy.reconcile(candidate,day,7,true);
    CHECK(copy.meshes.at(17).bytes == mesh && !copy.meshes.at(17).removed);
  };
  s.inventory = 12;
  auto& r = s.records[17];
  r.unlinked = true;
  check_safe(s);
  r.unlinked = false;
  r.missing = true;
  check_safe(s);
  r.missing = false;
  r.source = true;
  check_safe(s);
  r.source = false;
  r.root = 7;
  check_safe(s);
  r.root = 13;
  check_safe(s);
  s.records.erase(17);
  check_safe(s);
}

void recovery_survives_reopen_and_newer_undo() {
  auto c = active();
  c.users.erase(17);
  auto s = retirement();
  CHECK(c.reconcile(s,day,7,true));
  auto bytes = c.save();
  CHECK(bytes.find("Recovery/Meshes/ 17") != std::string::npos);
  Catalog reopened;
  CHECK(reopened.load(bytes,pair));
  CHECK(reopened.meshes.at(17).since == day && reopened.meshes.at(17).bytes == mesh);
  CHECK(reopened.users.at(42) == active().users.at(42));
  CHECK(!reopened.load(bytes.substr(0,bytes.size()-1),pair));
  CHECK(!reopened.load(bytes,std::string(32,'d') + pair.substr(32)));
  CHECK(reopened.save() == bytes);
  auto duplicate = active().save();
  duplicate.replace(duplicate.find("\n42 "),4,"\n17 ");
  CHECK(!reopened.load(duplicate,pair) && reopened.save() == bytes);

  s.inventory = 12;
  s.records[17].source = true;
  s.records[17].deleted = false;
  reopened.users[17] = {"Meshes/17"};
  CHECK(reopened.reconcile(s,day*2,7,true) && reopened.meshes.at(17).removed == 10);
  s.inventory = 13;
  s.records[17].root = 14;
  CHECK(reopened.reconcile(s,day*2,7,true) && reopened.meshes.at(17).removed == 10);
  s.inventory = 15;
  reopened.users[17] = {};
  CHECK(reopened.reconcile(s,day*2,7,true) && reopened.meshes.at(17).removed == 10);
  reopened.users[17] = {"Meshes/17"};
  s.inventory = 16;
  CHECK(reopened.reconcile(s,day*2,7,true));
  CHECK(!reopened.meshes.at(17).removed && !reopened.meshes.at(17).since);
  CHECK(reopened.meshes.at(17).bytes == mesh);
}

void expiry_needs_current_authority() {
  auto c = active();
  c.users.erase(17);
  auto s = retirement();
  CHECK(c.reconcile(s,day,7,false));
  const auto bytes = c.save();
  CHECK(!c.reconcile(s,8*day,7,true) && c.save() == bytes);
  s.inventory++;
  s.mode.clear();
  CHECK(!c.reconcile(s,8*day,7,true) && c.save() == bytes);
  s.mode = "two_way";
  s.pair[0] = 'd';
  CHECK(!c.reconcile(s,8*day,7,true) && c.save() == bytes);
  s.pair = pair;
  CHECK(c.reconcile(s,8*day-1,7,true) && c.meshes.count(17));
  s.inventory++;
  CHECK(c.reconcile(s,8*day,7,false) && c.meshes.count(17));
  s.inventory++;
  CHECK(c.reconcile(s,8*day,14,true) && c.meshes.count(17));
  s.inventory++;
  CHECK(c.reconcile(s,8*day,7,true) && c.meshes.empty());
  CHECK(c.users.at(42) == active().users.at(42));
}

void reverse_requires_one_known_missing_source_owner() {
  auto c = active();
  auto s = retirement();
  s.inventory = c.epoch;
  s.records[17] = {};
  auto& r = s.records[17];
  r.source = true;
  CHECK(json(c.line(s,session))["action"].str == "ready");
  r.missing = true;
  CHECK(c.line(s,session,17).empty());
  c.event = 3;
  auto line = c.line(s,session,17);
  auto j = json(line);
  CHECK(line.back() == '\n' && j["action"].str == "reverse" && j["owner"].str == "17");
  CHECK(j["revision"].str == "8" && j["event"].str == "3" && j["destination"].str == c.destination);
  CHECK(!r.deleted && r.source && c.meshes.count(17));
  auto cancel = c.line(s,session,17,true);
  CHECK(json(cancel)["action"].str == "cancel" && json(cancel)["event"].str == "3");
  std::string out = line + "other";
  revoke(out,0,line,cancel);
  CHECK(out == "other");
  out = line;
  revoke(out,2,line,cancel);
  CHECK(out == line + cancel);
  out.clear();
  revoke(out,0,line,cancel);
  CHECK(out == cancel);
  CHECK(!current_delete(s,17,11,true)); // local Undo before the reverse response
  CHECK(current_delete(s,17,11,false));
  r.source = false;
  r.missing = false;
  CHECK(!current_delete(s,17,7,true)); // retained actor after omitted membership
  CHECK(current_delete(s,17,7,false)); // replay an absent tombstone
  r.source = r.missing = true;
  CHECK(c.line(s,session,42).empty() && c.line(s,session,99).empty());
  CHECK(c.line(s,Json{},17).empty());
  r.unlinked = true;
  CHECK(c.line(s,session,17).empty());
  r.unlinked = false;
  s.mode = "protect";
  CHECK(c.line(s,session,17).empty());
  s.mode = "two_way";
  s.inventory++;
  CHECK(c.line(s,session,17).empty() && c.line(s,session).empty());
}

void interrupted_writes_preserve_the_last_commit() {
  const auto dir = fs::absolute("build/1319") / ("reopen-" + std::to_string(std::random_device{}()));
  if (!fs::create_directory(dir)) std::exit(2);
  auto file = dir / "catalog.bin";
  auto lock = dir / "catalog.bin.writing";
  auto c = active();
  const auto before = c.save();
  c.users.erase(17);
  CHECK(c.reconcile(retirement(),day,7,false));
  auto after = c.save();
  auto current = [] { return true; };
  CHECK(commit_catalog(file,"",before,current));
  CHECK(!commit_catalog(file,before,after,[] { return false; }));
  std::string disk;
  CHECK(read_catalog(file,disk) && disk == before);
  CHECK(fs::create_directory(lock));
  std::ofstream(lock/"pending",std::ios::binary) << after.substr(0,20);
  CHECK(!commit_catalog(file,before,after,current));
  CHECK(read_catalog(file,disk) && disk == before);
  fs::remove(lock/"pending");
  fs::remove(lock);
  CHECK(commit_catalog(file,before,after,current));
  CHECK(!commit_catalog(file,before,"stale",current));
  Catalog reopened;
  CHECK(read_catalog(file,disk) && reopened.load(disk,pair) && reopened.save() == after);
  fs::create_hard_link(file,dir/"shared.bin");
  CHECK(!read_catalog(file,disk) && !commit_catalog(file,after,before,current));
  fs::remove(dir/"shared.bin");
  CHECK(read_catalog(file,disk) && disk == after);
  fs::remove(file);
  fs::remove(dir);
}
}

int main() {
  history_needs_exact_inventory_and_ownership();
  only_explicit_current_removal_retires_a_mesh();
  recovery_survives_reopen_and_newer_undo();
  expiry_needs_current_authority();
  reverse_requires_one_known_missing_source_owner();
  interrupted_writes_preserve_the_last_commit();
  std::cout << checks << " checks, " << failed << " failures\n";
  return failed != 0;
}

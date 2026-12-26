// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/revisionwire/a126_revisionwire_provider.h"

#include <filesystem>
#include <fstream>
#include <random>

void test_a126_revisionwire() {
  namespace disk = std::filesystem;
  namespace rw = bl::artist126::revisionwire;
  namespace id = bl::artist126::identity;
  using bl::artist126::transport::Stream;
  rw::Outstanding tickets;
  tickets.issue(41, false);
  tickets.issue(42, true);
  CHECK(tickets.current(41, false) && tickets.current(42, true));
  tickets.issue(43, false);
  CHECK(!tickets.current(41, false) && !tickets.current(42, true));
  CHECK(tickets.current(43, false));
  tickets = {};
  CHECK(!tickets.current(43, false));
  const auto root = disk::temp_directory_path() / ("blendity-revision-" + std::to_string(std::random_device{}()));
  const bool created = disk::create_directory(root);
  CHECK(created);
  if (!created) return;
  const auto project = root / "project";
  disk::create_directories(project / ".git");
  const auto head = project / ".git/HEAD";
  const auto file = project / "room";
  const auto marker = project / "room.ll125";
  disk::create_directory(marker);
  std::ofstream(file) << "scene";
  std::ofstream(head) << "ref: refs/heads/main\n";
  rw::Context context{(root / "state").u8string(), project.u8string(), file.u8string(), std::string(32, 'a'), 1};
  rw::Provider sender;
  CHECK(!sender.open(context));
  std::ofstream(marker / "identity") << context.scene;
  CHECK(sender.open(context));
  const auto scope = sender.scope();
  CHECK(id::valid_scope(scope));
  const rw::Alias mesh{17, {}, {}}, map{17, "m1", "Base_Map"};
  const auto geometry = mesh.target(scope, {17, Stream::Mesh});
  const auto pixels = map.target(scope, {99, Stream::Map});
  CHECK(pixels.object == "17" && pixels.asset == "material_m1" && geometry.component == "mesh");
  CHECK(!id::valid_target(mesh.target(scope, {99, Stream::Mesh})));
  CHECK(!id::valid_target(rw::Alias{17, {}, "Base_Map"}.target(scope, {99, Stream::Map})));
  // Two material/channel pairs with the same naive joined name stay distinct.
  const rw::Alias split{17, "m1_Base", "Map"}, path{17, "m1", "local/path"};
  CHECK(split.target(scope, {99, Stream::Map}).component != pixels.component);
  CHECK(id::valid_target(split.target(scope, {99, Stream::Map})));
  CHECK(!id::valid_target(path.target(scope, {99, Stream::Map})));
  CHECK(!id::valid_target(map.target(scope, {0, Stream::Map})));
  CHECK(!id::valid_target(map.target(scope, {17, Stream::Mesh})));
  uint64_t last = 0;
  for (int i = 0; i < 260; ++i) {
    const auto revision = sender.reserve(i % 2 ? geometry : pixels);
    CHECK(revision && *revision > last);
    last = revision.value_or(0);
  }
  const auto header = id::encode({pixels, last, id::Op::Final});
  CHECK(header.find("main") == std::string::npos && header.find("room") == std::string::npos);
  CHECK(id::decode(header) && id::decode(header)->revision == last);
  rw::Provider reopen;
  CHECK(reopen.open(context));
  CHECK(reopen.scope() == scope);
  CHECK(!sender.reserve(geometry));
  CHECK(reopen.reserve(geometry).value_or(0) > last);
  std::ofstream(head) << "ref: refs/heads/edit\n";
  CHECK(!reopen.current());
  CHECK(sender.open(context));
  CHECK(sender.scope().project == scope.project && sender.scope().branch != scope.branch);
  CHECK(!sender.reserve(geometry));
  std::ofstream(head) << "ref: refs/heads/main\n";
  CHECK(sender.open(context) && sender.scope() == scope);
  // Undo and branch return must not reissue the last preview or final.
  ++context.generation;
  CHECK(sender.open(context) && sender.scope() == scope);
  const auto preview = sender.reserve(pixels).value_or(0);
  const auto exact = sender.reserve(pixels).value_or(0);
  CHECK(preview > last && exact > preview);
  const auto decoded = id::decode(id::encode({pixels, preview, id::Op::Preview}));
  CHECK(decoded && decoded->op == id::Op::Preview && decoded->revision == preview);

  // A replacement scene invalidates the open session, even for an unused revision.
  std::ofstream(marker / "identity") << std::string(32, 'b');
  CHECK(!sender.current() && !sender.reserve(pixels));
  CHECK(!sender.open(context));
  std::ofstream(marker / "identity") << context.scene;
  std::ofstream(head) << "ref: refs/heads/edit/\n";
  CHECK(!sender.open(context));
  for (auto bad : {"/topic", "a//b", "a/.hidden", "a.lock/edit", "topic.", "a@{b", "a\tb", "-bad"}) {
    std::ofstream(head) << "ref: refs/heads/" << bad << "\n";
    CHECK(!sender.open(context));
  }
  std::ofstream(head) << std::string(40, 'a');
  CHECK(!sender.open(context));
  std::ofstream(head) << "ref: refs/heads/main\n";
  const auto state = disk::directory_iterator(root / "state")->path() / "Blendity.local.settings";
  // A project copy with an identical marker and branch must get a new scope.
  const auto copy = root / "copy";
  disk::copy(project, copy, disk::copy_options::recursive);
  auto cloned = context;
  cloned.root = copy.u8string();
  CHECK(!sender.open(cloned)); // The old file is outside this root.
  cloned.file = (copy / "room").u8string();
  CHECK(sender.open(cloned) && sender.scope().project != scope.project);
  CHECK(!sender.reserve(geometry));
  CHECK(sender.open(context) && sender.scope() == scope);
  CHECK(sender.reserve(geometry).value_or(0) > exact);
  sender = {};
  CHECK(!sender.current() && !sender.reserve(geometry));
  CHECK(sender.open(context));
  std::ofstream(state) << "damaged";
  CHECK(!sender.reserve(geometry));
  CHECK(!sender.open(context));
  disk::remove(state);
  CHECK(!sender.open(context));
  disk::remove_all(root);
}

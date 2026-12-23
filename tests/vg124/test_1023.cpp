// SPDX-License-Identifier: GPL-2.0-or-later
#include "../test_common.h"
#include "../../src/editor/vg124/inspector.h"

void run_vg124_1023_tests() {
  namespace vg = bl::vg124;
  using Op = vg::InspectorOp;
  using Status = vg::BindingStatus;
  using Target = vg::ProfileTarget;
  vg::Model m;
  vg::ProfileCatalog c;
  auto apply = [&](const std::vector<vg::GroupId> &ids, const vg::InspectorEdit &edit) {
    return vg::inspect_edit(m, c, ids, edit).empty();
  };
  const vg::InspectorEdit priority{Op::Setting, "Priority", "-3", {}};
  CHECK(!apply({}, priority));
  CHECK(!apply({10}, priority));
  CHECK(m.groups.empty() && c.profiles.empty() && !m.revision);

  m.groups.resize(2);
  m.groups[0].id = 10;
  m.groups[0].weight = 0.25f;
  m.groups[0].profile_keys = {"1"};
  m.groups[1].id = 20;
  m.groups[1].priority = 5;
  m.groups[1].layer_mask = 4;
  m.groups[1].locked = true;
  CHECK(!apply({10, 20}, priority));
  m.groups[1].locked = false;
  CHECK(!apply({10, 10}, priority));
  CHECK(!apply({10, 99}, priority));
  CHECK(!apply({10}, {Op::Setting, "Weight", "1.01", {}}));
  CHECK(!apply({10}, {Op::Setting, "Blend (m)", "nan", {}}));
  CHECK(!apply({10}, {Op::Setting, "Layer mask", "4bad", {}}));
  CHECK(!m.revision && m.groups[0].priority == 0 && m.groups[1].priority == 5);
  CHECK(apply({10, 20}, priority));
  CHECK(m.revision == 1 && m.groups[0].priority == -3 && m.groups[1].priority == -3);
  CHECK(m.groups[0].weight == 0.25f && m.groups[1].weight == 1);
  CHECK(m.groups[0].layer_mask == ~0u && m.groups[1].layer_mask == 4);

  // New presets cannot resolve a dangling link by accident.
  CHECK(apply({10, 20}, {Op::Create, {}, "trigger", {}}));
  CHECK(c.profiles.size() == 1 && m.groups[1].profile_keys.size() == 1);
  if (c.profiles.size() != 1 || m.groups[1].profile_keys.empty()) return;
  const auto key = m.groups[1].profile_keys.front();
  CHECK(key != "1" && key == std::to_string(c.profiles.front().id));
  CHECK(vg::resolve_binding(c, 10, "1", Target::Unity).status == Status::Missing);
  CHECK(vg::resolve_binding(c, 10, key, Target::Unity).status == Status::Unbound);
  CHECK(vg::resolve_binding(c, 10, key, Target::Blender).status == Status::Unsupported);
  const auto before = m.revision;
  CHECK(!apply({10}, {Op::Shared, "cooldown", "2", key}));
  CHECK(!apply({10}, {Op::Override, "cooldown", "-1", key}));
  m.groups[1].locked = true;
  CHECK(!apply({10}, {Op::Shared, "@key", "door", key, true}));
  m.groups[1].locked = false;
  CHECK(m.revision == before && c.bindings.empty() && c.profiles.front().key.empty());
  CHECK(apply({10}, {Op::Override, "cooldown", "5", key}));
  CHECK(apply({10}, {Op::Shared, "cooldown", "2", key, true}));
  CHECK(apply({10}, {Op::Shared, "@key", "door", key, true}));
  auto cooldown = [&](vg::GroupId id, double expected) {
    auto p = vg::resolve_binding(c, id, key, Target::Unity).profile;
    return p.key == "door" && p.fields["cooldown"] == vg::FieldValue(expected);
  };
  CHECK(cooldown(10, 5) && cooldown(20, 2));
  c.bindings.at(10).at(key).enabled = false;
  CHECK(apply({10}, {Op::Reset, {}, {}, key}));
  CHECK(cooldown(10, 2) && cooldown(20, 2));
  CHECK(vg::resolve_binding(c, 10, key, Target::Unity).status == Status::Disabled);
  CHECK(apply({20}, {Op::Detach, {}, {}, key}));
  CHECK(!apply({10, 20}, {Op::Override, "cooldown", "9", key}));
  CHECK(cooldown(10, 2) && m.groups[1].profile_keys.empty());
  CHECK(apply({20}, {Op::Attach, {}, {}, key}));

  m.members.resize(1);
  m.members[0].id = 42;
  m.members[0].owner = 100;
  auto revision = m.revision;
  CHECK(!apply({10}, {Op::Add, {}, "43", {}}));
  CHECK(apply({10, 20}, {Op::Add, {}, "42", {}}));
  CHECK(m.revision == revision + 1 && m.groups[0].members == std::vector<vg::MemberId>{42});
  CHECK(apply({10}, {Op::Remove, {}, "42", {}}));
  CHECK(m.groups[0].members.empty() && m.groups[1].members == std::vector<vg::MemberId>{42});
  CHECK(apply({20, 10}, {Op::Add, {}, "42", {}}));
  CHECK(m.groups[0].members.size() == 1 && m.groups[1].members.size() == 1);
  CHECK(m.members.size() == 1 && vg::valid_model(m) && vg::valid_catalog(c));
}

// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

#include "../../../src/editor/artist126/components/a126_components_review.h"

namespace components_review = bl::artist126::components;

void test_a126_components_review() {
  register_builtin_components();

  test("Mixed Add Component previews compatible, locked and incompatible objects before confirmation", [] {
    Scene scene;
    auto *mesh = create_primitive(scene, "Cube");
    auto *locked = create_primitive(scene, "Cube");
    auto *empty = scene.create("Empty");
    auto *second_mesh = create_primitive(scene, "Cube");
    const std::vector<GameObject *> targets{mesh, locked, empty, second_mesh};
    const std::vector<uint64_t> locks{locked->id};
    const auto plan = components_review::review(targets, BevelModifier::kName, scene.serial, 1,
                                                false, 0, 0, locks);
    CHECK(plan.compatible == 2);
    CHECK(plan.rows.size() == 4);
    if (!(plan.rows.size() == 4)) return;
    CHECK(plan.rows[0].id == mesh->id && plan.rows[0].reason.empty());
    CHECK(plan.rows[1].id == locked->id && plan.rows[1].reason == "Object is locked.");
    CHECK(plan.rows[2].name == empty->name && plan.rows[2].reason == "This component requires a mesh.");
    CHECK(plan.rows[3].id == second_mesh->id && plan.rows[3].reason.empty());
    CHECK(!components_review::apply_review(plan, targets, scene.serial, 1, false, false, locks));
    CHECK(!mesh->get<BevelModifier>() && !second_mesh->get<BevelModifier>());

    CHECK(components_review::apply_review(plan, targets, scene.serial, 1, false, true, locks));
    CHECK(mesh->get<BevelModifier>() && second_mesh->get<BevelModifier>());
    CHECK(!locked->get<BevelModifier>() && !empty->get<BevelModifier>());
  });

  test("Mixed Add Component requires a fresh review after selection or eligibility changes", [] {
    Scene scene;
    auto *mesh = create_primitive(scene, "Cube");
    auto *second_mesh = create_primitive(scene, "Cube");
    auto *empty = scene.create("Empty");
    const std::vector<GameObject *> targets{mesh, second_mesh, empty};
    const auto plan = components_review::review(targets, Light::kName, scene.serial, 1, false);
    CHECK(plan.compatible == 3);
    CHECK(!components_review::apply_review(plan, targets, scene.serial + 1, 1, false, true));
    CHECK(!components_review::apply_review(plan, targets, scene.serial, 2, false, true));
    CHECK(!components_review::apply_review(plan, {second_mesh, mesh, empty}, scene.serial, 1, false, true));
    CHECK(!components_review::apply_review(plan, {mesh, second_mesh}, scene.serial, 1, false, true));
    CHECK(!components_review::apply_review(plan, {mesh, second_mesh, nullptr}, scene.serial, 1, false, true));
    CHECK(!components_review::apply_review(plan, {mesh, mesh, empty}, scene.serial, 1, false, true));
    CHECK(!components_review::apply_review(plan, targets, scene.serial, 1, true, true));
    CHECK(!components_review::apply_review(plan, targets, scene.serial, 1, false, true, {mesh->id}));
    CHECK(!mesh->get<Light>() && !second_mesh->get<Light>() && !empty->get<Light>());

    empty->add<Light>()->intensity = 2.0f;
    CHECK(!components_review::apply_review(plan, targets, scene.serial, 1, false, true));
    CHECK(!mesh->get<Light>() && !second_mesh->get<Light>());
    CHECK(empty->get<Light>()->intensity == 2.0f);
    const auto revised = components_review::review(targets, Light::kName, scene.serial, 2, false);
    CHECK(revised.rows.size() == 3);
    if (!(revised.rows.size() == 3)) return;
    CHECK(revised.compatible == 2 && revised.rows[2].reason == "Object already has Light.");
  });

  test("Copy to Selected preserves authored modifier settings and rejects a stale source slot", [] {
    Scene scene;
    auto *source = create_primitive(scene, "Cube");
    auto *mesh = create_primitive(scene, "Cube");
    auto *empty = scene.create("Empty");
    const std::vector<GameObject *> targets{mesh, source, empty};
    const std::size_t index = source->components.size();
    auto *bevel = source->add<BevelModifier>();
    bevel->segments = 4;
    bevel->width = 0.125f;
    source->add<MirrorModifier>();
    const auto plan = components_review::review(targets, BevelModifier::kName, scene.serial, 1,
                                                false, source->id, index);
    CHECK(plan.compatible == 1);
    CHECK(plan.rows.size() == 2);
    if (!(plan.rows.size() == 2)) return;
    CHECK(plan.rows[0].id == mesh->id && plan.rows[1].id == empty->id);
    CHECK(!components_review::apply_review(plan, {source, mesh, empty}, scene.serial, 1, false, true));
    std::swap(source->components[index], source->components[index + 1]);
    CHECK(!components_review::apply_review(plan, targets, scene.serial, 1, false, true));
    CHECK(!mesh->get<BevelModifier>() && !empty->get<BevelModifier>());
    std::swap(source->components[index], source->components[index + 1]);

    CHECK(components_review::apply_review(plan, targets, scene.serial, 1, false, true));
    auto *copy = mesh->get<BevelModifier>();
    CHECK(copy);
    if (!copy) return;
    CHECK(copy != bevel && copy->owner == mesh && copy->segments == 4 && copy->width == 0.125f);
    CHECK(source->components.size() == index + 2 && !empty->get<BevelModifier>());
  });
}

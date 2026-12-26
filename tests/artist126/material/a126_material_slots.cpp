// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"
#include "../../../src/editor/artist126/material/a126_material_slots.h"

namespace {

using bl::artist126::material::bind_material_key;

struct SentMaterial {
  std::weak_ptr<Material> ptr;
  std::string identity;
  uint64_t hash = 0;
};

struct MaterialBindings {
  std::unordered_map<int, SentMaterial> records;
  std::unordered_map<const Material *, int> pointer_keys;
  int next_key = 1;

  int bind(const MaterialPtr &source, std::string_view identity) {
    return bind_material_key(records, pointer_keys, next_key, source, identity);
  }
};

}  // namespace

void test_a126_material_slots() {
  test("Live Link same-name materials retain both bindings when slots swap and Undo restores them", [] {
    MaterialBindings bindings;
    auto left = std::make_shared<Material>();
    auto right = std::make_shared<Material>(*left);
    std::vector<MaterialPtr> slots{left, right, left};
    std::vector<std::string> ids{"mat_left", "mat_right", "mat_left"};
    auto keys = [&] {
      std::vector<int> result;
      for (size_t slot = 0; slot < slots.size(); ++slot)
        result.push_back(bindings.bind(slots[slot], ids[slot]));
      return result;
    };
    const std::vector<int> original = keys();
    CHECK(original[0] != original[1]);
    CHECK(original[0] == original[2]);

    std::swap(slots[0], slots[1]);
    std::swap(ids[0], ids[1]);
    const std::vector<int> swapped{original[1], original[0], original[2]};
    CHECK(keys() == swapped);
    CHECK(bindings.records.at(swapped[0]).ptr.lock() == right);
    CHECK(bindings.records.at(swapped[1]).ptr.lock() == left);

    // Undo replaces the instances and restores the shared first/third material.
    auto restored_left = std::make_shared<Material>(*left);
    auto restored_right = std::make_shared<Material>(*right);
    bindings.records.at(original[0]).hash = 555;
    left.reset();
    right.reset();
    slots = {restored_left, restored_right, restored_left};
    ids = {"mat_left", "mat_right", "mat_left"};
    restored_right->name = "Renamed";
    // Visit right first; allocation order must be independent of the slot order.
    CHECK(bindings.bind(restored_right, ids[1]) == original[1]);
    CHECK(keys() == original);
    CHECK(bindings.records.at(original[0]).ptr.lock() == restored_left);
    CHECK(bindings.records.at(original[1]).ptr.lock() == restored_right);
    CHECK(bindings.records.at(original[0]).hash == 555);
  });

  test("Live Link leaves ambiguous or unidentified material keys with their original bindings", [] {
    MaterialBindings bindings;
    auto first = std::make_shared<Material>();
    auto second = std::make_shared<Material>(*first);
    const int first_key = bindings.bind(first, "duplicate");
    const int second_key = bindings.bind(second, "duplicate");
    CHECK(first_key != second_key);
    first.reset();

    auto third = std::make_shared<Material>(*second);
    const int third_key = bindings.bind(third, "duplicate");
    CHECK(third_key != first_key && third_key != second_key);
    CHECK(bindings.records.at(second_key).ptr.lock() == second);
    second.reset();
    third.reset();

    auto replacement = std::make_shared<Material>();
    const int replacement_key = bindings.bind(replacement, "duplicate");
    CHECK(replacement_key != first_key && replacement_key != second_key && replacement_key != third_key);

    auto legacy = std::make_shared<Material>();
    const int legacy_key = bindings.bind(legacy, "");
    CHECK(bindings.bind(legacy, "") == legacy_key);
    legacy.reset();
    CHECK(bindings.bind(std::make_shared<Material>(), "") != legacy_key);

    using bl::artist126::material::copied_identity;
    const auto original_id = bindings.records.at(replacement_key).identity;
    CHECK(copied_identity(original_id, true) == "duplicate");
    CHECK(copied_identity(original_id, false).empty());

    auto promoted = std::make_shared<Material>();
    const int promoted_key = bindings.bind(promoted, "");
    bindings.records.at(promoted_key).hash = 384;
    CHECK(bindings.bind(promoted, "promoted_source") == promoted_key);
    CHECK(bindings.records.at(promoted_key).identity == "promoted_source");
    auto restored = std::make_shared<Material>(*promoted);
    promoted.reset();
    CHECK(bindings.bind(restored, "promoted_source") == promoted_key);
    CHECK(bindings.records.at(promoted_key).hash == 384);

    const int before = bindings.next_key;
    auto unique = std::make_shared<Material>(*replacement);
    const int unique_key = bindings.bind(unique, "separate_source");
    CHECK(unique_key == before);
    unique.reset();
    CHECK(bindings.bind(std::make_shared<Material>(*replacement), "separate_source") == unique_key);
    // A fresh identity with the same appearance must still take its own key.
    auto fresh = std::make_shared<Material>(*replacement);
    CHECK(bindings.bind(fresh, "fresh_source") == before + 1);
    CHECK(bindings.records.at(replacement_key).ptr.lock() == replacement);
  });
}

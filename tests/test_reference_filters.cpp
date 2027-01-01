// SPDX-License-Identifier: GPL-2.0-or-later
#include "test_common.h"
#include "../src/scene/reference_filters.h"

void tests_reference_filters()
{
  using namespace reference_filters;
  const Capabilities all{true, true, true, true};
  const link_identity::Scope scope{"artist", "main", "room"};
  const link_identity::Target wall{scope, "wall1", "renderer", "mesh_panel"};
  const auto placement = reference_identity::identify("Unity", scope, wall, reference_identity::Origin::Native, {});

  test("Automatic references show only the controls advertised by the destination", [&] {
    const std::string_view keys[] = {"reference_layer", "reference_collection", "reference_prefab",
                                     "reference_visibility"};
    for (unsigned mask = 0; mask < 16; ++mask) {
      project_settings::Store settings;
      const Capabilities supported{bool(mask & 1), bool(mask & 2), bool(mask & 4), bool(mask & 8)};
      const Filters filters(settings, supported);
      std::set<std::string_view> shown;
      for (const auto &option : filters.options()) shown.insert(option.key);
      CHECK(shown.size() == filters.options().size());
      for (unsigned i = 0; i < 4; ++i) {
        const bool advertised = (mask & (1u << i)) != 0;
        CHECK((shown.count(keys[i]) != 0) == advertised);
        CHECK(reference_filters::edit(settings, supported, keys[i], i == 3 ? "visible" : "Wall") == advertised);
      }
    }
  });

  test("Automatic references require all selected fields and keep excluded placements", [&] {
    CHECK(placement.has_value());
    if (!placement) return;
    const auto id = placement->placement;
    project_settings::Store settings;
    CHECK(Filters(settings, all).evaluate(*placement, {}) == Decision::Include);
    CHECK(reference_filters::edit(settings, all, "reference_layer", "Room"));
    CHECK(reference_filters::edit(settings, all, "reference_collection", "Set A"));
    CHECK(reference_filters::edit(settings, all, "reference_prefab", "Wall"));
    CHECK(reference_filters::edit(settings, all, "reference_visibility", "visible"));
    const Filters filters(settings, all);
    Metadata row{{"Default", "Room"}, {"Floor", "Set A"}, "Wall", true};
    CHECK(filters.evaluate(*placement, row) == Decision::Include);
    CHECK(filters.evaluate({}, row) == Decision::Skip);
    auto mismatch = row;
    mismatch.layers = {"Room2"};
    CHECK(filters.evaluate(*placement, mismatch) == Decision::Filtered);
    mismatch = row;
    mismatch.collections.clear();
    CHECK(filters.evaluate(*placement, mismatch) == Decision::Filtered);
    mismatch = row;
    mismatch.prefab = "wall";
    CHECK(filters.evaluate(*placement, mismatch) == Decision::Filtered);
    row.visible = false;
    CHECK(filters.evaluate(*placement, row) == Decision::Filtered);
    CHECK(reference_filters::edit(settings, all, "reference_visibility", "hidden"));
    const Filters hidden(settings, all);
    CHECK(hidden.evaluate(*placement, row) == Decision::Include);
    row.visible.reset();
    CHECK(hidden.evaluate(*placement, row) == Decision::Filtered);
    CHECK(reference_filters::edit(settings, all, "reference_visibility", ""));
    CHECK(Filters(settings, all).evaluate(*placement, row) == Decision::Include);
    CHECK(placement->placement == id);
  });

  test("Automatic reference choices survive reopening and switching destination capabilities", [&] {
    CHECK(placement.has_value());
    if (!placement) return;
    const auto dir = fs::join(test_dir(), "reference-filters-" + std::to_string(test_run_stamp()));
    fs::make_dirs(dir);
    project_settings::Store settings;
    CHECK(settings.read(dir));
    CHECK(settings.set("reference_deletion", "review"));
    CHECK(reference_filters::edit(settings, all, "reference_layer", "Props"));
    CHECK(reference_filters::edit(settings, all, "reference_collection", "Room | A"));
    CHECK(reference_filters::edit(settings, all, "reference_prefab", "Door"));
    CHECK(reference_filters::edit(settings, all, "reference_visibility", "hidden"));
    CHECK(settings.write(dir));

    project_settings::Store reopened;
    CHECK(reopened.read(dir));
    const Capabilities collections{false, true, false, false};
    const Filters limited(reopened, collections);
    CHECK(limited.options().size() == 1);
    if (limited.options().size() != 1) return;
    CHECK(limited.options()[0].key == "reference_collection");
    CHECK(limited.options()[0].value == "Room | A");
    CHECK(limited.evaluate(*placement, {{}, {"Room | A"}, {}, {}}) == Decision::Include);
    CHECK(limited.evaluate(*placement, {}) == Decision::Filtered);
    CHECK(Filters(reopened, {}).options().empty());
    const auto before = reopened.save();
    CHECK(!reference_filters::edit(reopened, collections, "reference_layer", ""));
    CHECK(!reference_filters::edit(reopened, all, "reference_deletion", "keep"));
    CHECK(!reference_filters::edit(reopened, all, "reference_visibility", "sometimes"));
    CHECK(reopened.save() == before);
    CHECK(reference_filters::edit(reopened, collections, "reference_collection", ""));
    CHECK(reopened.write(dir));
    CHECK(!settings.write(dir));

    project_settings::Store restored;
    CHECK(restored.read(dir));
    const Filters full(restored, all);
    CHECK(full.options().size() == 4);
    CHECK(restored.get("reference_layer") == "Props");
    CHECK(!restored.has_override("reference_collection"));
    CHECK(restored.get("reference_prefab") == "Door");
    CHECK(restored.get("reference_visibility") == "hidden");
    CHECK(restored.get("reference_deletion") == "review");
    CHECK(full.evaluate(*placement, {}) == Decision::Filtered);
    CHECK(full.evaluate(*placement, {{"Props"}, {}, "Door", false}) == Decision::Include);
  });

  test("Clearing a prefab filter restores the same placement on the next inventory", [&] {
    CHECK(placement.has_value());
    if (!placement) return;
    project_settings::Store settings;
    CHECK(reference_filters::edit(settings, all, "reference_prefab", "Door"));
    const Filters current(settings, all);
    CHECK(reference_filters::edit(settings, all, "reference_prefab", ""));
    const Filters next(settings, all);
    CHECK(current.evaluate(*placement, {}) == Decision::Filtered);
    CHECK(next.evaluate(*placement, {}) == Decision::Include);
    auto missing = *placement;
    missing.mesh.clear();
    CHECK(current.evaluate(missing, {}) == Decision::Skip);
    missing = *placement;
    missing.placement.clear();
    CHECK(next.evaluate(missing, {}) == Decision::Skip);
  });
}

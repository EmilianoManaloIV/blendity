// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

void test_a126_material_slots();
void test_a126_material_surfaces();
void test_a126_material_shader();
void test_a126_material_effects();
void test_a126_material_bake();
void test_a126_material_maps();
void test_a126_material_ownership();
void test_a126_material_comparison();

void test_a126_material() {
  test_a126_material_slots();
  test_a126_material_surfaces();
  test_a126_material_shader();
  test_a126_material_effects();
  test_a126_material_bake();
  test_a126_material_maps();
  test_a126_material_ownership();
  test_a126_material_comparison();
}

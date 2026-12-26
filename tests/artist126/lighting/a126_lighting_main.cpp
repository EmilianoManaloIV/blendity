// SPDX-License-Identifier: GPL-2.0-or-later
#include "../../test_common.h"

void test_a126_lighting_policy();
void test_a126_lighting_binding();
void test_a126_lighting_data();
void test_a126_lighting_timing();
void test_a126_lighting_recovery();
void test_a126_lighting_atlas();

void test_a126_lighting() {
  test_a126_lighting_policy();
  test_a126_lighting_binding();
  test_a126_lighting_data();
  test_a126_lighting_timing();
  test_a126_lighting_recovery();
  test_a126_lighting_atlas();
}
